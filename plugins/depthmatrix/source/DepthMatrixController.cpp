// HEM DepthMatrix - VST3 edit controller.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "DepthMatrixController.h"

#include "DepthMatrixEditor.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ustring.h"
#include "public.sdk/source/vst/vstparameters.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::dmatrix {

namespace {
constexpr std::size_t kUndoDepth = 64;

// A parameter whose host text matches the faceplate (ms / s / dB / Hz / %), with the plugin's own value laws.
class LawParameter : public Parameter {
public:
    using ToText = std::string (*)(double);
    LawParameter(const char16* title, ParamID id, const char16* units, double def, ToText toText, int32 flags = ParameterInfo::kCanAutomate)
        : Parameter(title, id, units, def, 0, flags), toText_(toText) {}
    void toString(ParamValue normValue, String128 string) const override {
        const std::string t = toText_(normValue);
        UString(string, 128).fromAscii(t.c_str());
    }
    bool fromString(const TChar* string, ParamValue& normValue) const override {
        (void)string;
        (void)normValue;
        return false;
    }
private:
    ToText toText_;
};

std::string fmt(const char* f, double v) {
    char b[48];
    std::snprintf(b, sizeof b, f, v);
    return b;
}
std::string msText(double n) {
    const double ms = timeMsFromNorm(n);
    return ms < 1000.0 ? fmt("%.0f ms", ms) : fmt("%.2f s", ms / 1000.0);
}
std::string pctText(double n) { return fmt("%.0f %%", cl01(n) * 100.0); }
std::string offText(double n) { return fmt("%+.0f ms", linMap(n, -50.0, 50.0)); }
std::string rateText(double n) { return fmt("%.2f Hz", modRateFromNorm(n)); }
std::string preText(double n) { return fmt("%.0f ms", linMap(n, 0.0, kMaxPredelayMs)); }
std::string rtText(double n) { return fmt(rtFromNorm(n) < 10.0 ? "%.1f s" : "%.0f s", rtFromNorm(n)); }
std::string sizeText(double n) { return fmt("%.0f %%", linMap(n, kSizeMin, kSizeMax) * 100.0); }
std::string sendText(double n) { return n <= 0.0005 ? std::string("Off") : fmt("%+.1f dB", sendDbFromNorm(n)); }
std::string faderText(double n) { return n <= 0.0 ? std::string("-inf dB") : fmt("%+.1f dB", faderDbFromNorm(n)); }
std::string hpText(double n) { return fmt("%.0f Hz", hpFromNorm(n)); }
std::string lpText(double n) { return fmt("%.1f kHz", lpFromNorm(n) / 1000.0); }
std::string gainText(double n) { return fmt("%+.1f dB", gainDbFromNorm(n)); }

void addLaw(ParameterContainer& pc, ParamID id, const char* title, double def, LawParameter::ToText fn, int32 flags = ParameterInfo::kCanAutomate) {
    String128 t;
    UString(t, 128).fromAscii(title);
    pc.addParameter(new LawParameter(t, id, nullptr, def, fn, flags));
}
void addList(ParameterContainer& pc, ParamID id, const char* title, std::initializer_list<const char*> items, double defNorm,
             int32 flags = ParameterInfo::kCanAutomate | ParameterInfo::kIsList) {
    String128 t;
    UString(t, 128).fromAscii(title);
    auto* p = new StringListParameter(t, id, nullptr, flags);
    for (const char* s : items) {
        String128 it;
        UString(it, 128).fromAscii(s);
        p->appendString(it);
    }
    p->setNormalized(defNorm);
    p->getInfo().defaultNormalizedValue = defNorm;
    pc.addParameter(p);
}
void addReadOnly(ParameterContainer& pc, ParamID id, const char16* title) {
    pc.addParameter(title, nullptr, 0, 0.0, ParameterInfo::kIsReadOnly | ParameterInfo::kIsHidden, id);
}
} // namespace

const char* const kDelayNames[kDelays] = {"Dual Echo", "Trigger Echo", "Slapback", "Ensemble"};
const char* const kReverbNames[kReverbs] = {"Plate", "Room", "Hall", "Huge"};
const char* const kStripNames[kStrips] = {"Dual Echo", "Trigger Echo", "Slapback", "Ensemble", "Plate", "Room", "Hall", "Huge"};

tresult PLUGIN_API DepthMatrixController::initialize(FUnknown* context) {
    const tresult r = EditControllerEx1::initialize(context);
    if (r != kResultOk) return r;
    const auto d = defaultParams();
    char t[64];
    for (int k = 0; k < kDelays; ++k) {
        const char* n = kDelayNames[k];
        std::snprintf(t, sizeof t, "%s Time 1", n);
        addLaw(parameters, delayId(k, kDTime1), t, d[delayId(k, kDTime1)], msText);
        std::snprintf(t, sizeof t, "%s Time 2", n);
        addLaw(parameters, delayId(k, kDTime2), t, d[delayId(k, kDTime2)], msText);
        std::snprintf(t, sizeof t, "%s Sync", n);
        addList(parameters, delayId(k, kDSync), t, {"Off", "On"}, d[delayId(k, kDSync)]);
        std::snprintf(t, sizeof t, "%s Note 1", n);
        addList(parameters, delayId(k, kDDiv1), t, {"1/64", "1/32T", "1/32", "1/16T", "1/32D", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4",
                                                    "1/2T", "1/4D", "1/2", "1/1T", "1/2D", "1/1", "2/1"}, d[delayId(k, kDDiv1)]);
        std::snprintf(t, sizeof t, "%s Note 2", n);
        addList(parameters, delayId(k, kDDiv2), t, {"1/64", "1/32T", "1/32", "1/16T", "1/32D", "1/16", "1/8T", "1/16D", "1/8", "1/4T", "1/8D", "1/4",
                                                    "1/2T", "1/4D", "1/2", "1/1T", "1/2D", "1/1", "2/1"}, d[delayId(k, kDDiv2)]);
        std::snprintf(t, sizeof t, "%s Feedback", n);
        addLaw(parameters, delayId(k, kDFeedback), t, d[delayId(k, kDFeedback)], pctText);
        std::snprintf(t, sizeof t, "%s Offset", n);
        addLaw(parameters, delayId(k, kDOffset), t, d[delayId(k, kDOffset)], offText);
        std::snprintf(t, sizeof t, "%s Mod Depth", n);
        addLaw(parameters, delayId(k, kDModDepth), t, d[delayId(k, kDModDepth)], pctText);
        std::snprintf(t, sizeof t, "%s Mod Rate", n);
        addLaw(parameters, delayId(k, kDModRate), t, d[delayId(k, kDModRate)], rateText);
    }
    addList(parameters, kParamTrigEnable, "Trigger Enable", {"Off", "On"}, d[kParamTrigEnable]);
    addList(parameters, kParamTrigAuto, "Trigger Mode", {"Manual", "Auto"}, d[kParamTrigAuto]);
    addList(parameters, kParamTrigManual, "Trigger Manual (held)", {"Up", "Held"}, d[kParamTrigManual]);
    addList(parameters, kParamVso, "Slapback VSO", {"7.5 IPS", "15 IPS", "30 IPS"}, d[kParamVso]);
    addLaw(parameters, kParamEnsWidth, "Ensemble Width", d[kParamEnsWidth], pctText);
    for (int k = 0; k < kReverbs; ++k) {
        const char* n = kReverbNames[k];
        std::snprintf(t, sizeof t, "%s Predelay", n);
        addLaw(parameters, reverbId(k, kRPredelay), t, d[reverbId(k, kRPredelay)], preText);
        std::snprintf(t, sizeof t, "%s RT", n);
        addLaw(parameters, reverbId(k, kRRt), t, d[reverbId(k, kRRt)], rtText);
        std::snprintf(t, sizeof t, "%s RT Low", n);
        addLaw(parameters, reverbId(k, kRRtLow), t, d[reverbId(k, kRRtLow)], rtText);
        std::snprintf(t, sizeof t, "%s RT High", n);
        addLaw(parameters, reverbId(k, kRRtHigh), t, d[reverbId(k, kRRtHigh)], rtText);
        std::snprintf(t, sizeof t, "%s Size", n);
        addLaw(parameters, reverbId(k, kRSize), t, d[reverbId(k, kRSize)], sizeText);
    }
    static const char* const sendNames[kSends] = {"Plate", "Room", "Hall", "Huge", "Output"};
    for (int k = 0; k < kDelays; ++k)
        for (int c = 0; c < kSends; ++c) {
            std::snprintf(t, sizeof t, "%s > %s", kDelayNames[k], sendNames[c]);
            addLaw(parameters, matrixId(k, c), t, d[matrixId(k, c)], sendText);
        }
    for (int s = 0; s < kStrips; ++s) {
        const char* n = kStripNames[s];
        std::snprintf(t, sizeof t, "%d %s Fader", s + 1, n);
        addLaw(parameters, stripId(s, kSFader), t, d[stripId(s, kSFader)], faderText);
        std::snprintf(t, sizeof t, "%d %s HP", s + 1, n);
        addLaw(parameters, stripId(s, kSHp), t, d[stripId(s, kSHp)], hpText);
        std::snprintf(t, sizeof t, "%d %s LP", s + 1, n);
        addLaw(parameters, stripId(s, kSLp), t, d[stripId(s, kSLp)], lpText);
        std::snprintf(t, sizeof t, "%d %s EN", s + 1, n);
        addList(parameters, stripId(s, kSEn), t, {"Off", "On"}, d[stripId(s, kSEn)]);
        std::snprintf(t, sizeof t, "%d %s Solo", s + 1, n);
        addList(parameters, stripId(s, kSSolo), t, {"Off", "On"}, d[stripId(s, kSSolo)]);
        std::snprintf(t, sizeof t, "%d %s Mute", s + 1, n);
        addList(parameters, stripId(s, kSMute), t, {"Off", "On"}, d[stripId(s, kSMute)]);
    }
    addLaw(parameters, kParamInput, "Input", d[kParamInput], gainText);
    addLaw(parameters, kParamOutput, "Output", d[kParamOutput], gainText);
    addLaw(parameters, kParamWet, "Wet / Dry", d[kParamWet], pctText);
    addList(parameters, kParamLockMix, "Lock Mix", {"Off", "On"}, d[kParamLockMix]);
    addList(parameters, kParamBypass, "Master Bypass", {"Off", "On"}, d[kParamBypass], ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass | ParameterInfo::kIsList);
    addList(parameters, kParamDelayTab, "Delay Editor Page", {"Dual Echo", "Trigger Echo", "Slapback", "Ensemble"}, d[kParamDelayTab],
            ParameterInfo::kIsList | ParameterInfo::kIsHidden);
    addList(parameters, kParamReverbTab, "Reverb Editor Page", {"Plate", "Room", "Hall", "Huge"}, d[kParamReverbTab],
            ParameterInfo::kIsList | ParameterInfo::kIsHidden);
    auto* preset = new RangeParameter(STR16("Preset"), kParamPreset, nullptr, 0.0, kMaxPresets - 1, 0.0, 0, ParameterInfo::kIsHidden);
    preset->setPrecision(0);
    parameters.addParameter(preset);
    addReadOnly(parameters, kOutInPeakL, STR16("Input Peak L"));
    addReadOnly(parameters, kOutInPeakR, STR16("Input Peak R"));
    addReadOnly(parameters, kOutOutPeakL, STR16("Output Peak L"));
    addReadOnly(parameters, kOutOutPeakR, STR16("Output Peak R"));
    addReadOnly(parameters, kOutTrigger, STR16("Trigger Open"));
    rescanUserPresets();
    return kResultOk;
}

tresult PLUGIN_API DepthMatrixController::setComponentState(IBStream* state) {
    if (!state) return kResultFalse;
    IBStreamer s(state, kLittleEndian);
    uint32 version = 0;
    int32 count = 0;
    if (!s.readInt32u(version) || !s.readInt32(count)) return kResultFalse;
    for (int32 i = 0; i < count; ++i) {
        double v = 0.0;
        if (!s.readDouble(v)) return kResultFalse;
        if (i < kNumParams) EditControllerEx1::setParamNormalized(static_cast<ParamID>(i), v);
    }
    return kResultOk;
}

IPlugView* PLUGIN_API DepthMatrixController::createView(FIDString name) {
    if (name && std::strcmp(name, ViewType::kEditor) == 0) return new DepthMatrixEditor(this);
    return nullptr;
}

void DepthMatrixController::edit(ParamID id, double v) {
    v = std::clamp(v, 0.0, 1.0);
    beginEdit(id);
    setParamNormalized(id, v);
    performEdit(id, v);
    endEdit(id);
}

Snapshot DepthMatrixController::snapshot() const {
    Snapshot s{};
    for (int i = 0; i < kSnapshotParams; ++i) s[static_cast<std::size_t>(i)] = const_cast<DepthMatrixController*>(this)->getParamNormalized(static_cast<ParamID>(i));
    return s;
}

bool DepthMatrixController::mixLocked() const { return const_cast<DepthMatrixController*>(this)->getParamNormalized(kParamLockMix) > 0.5; }

void DepthMatrixController::applySnapshot(const Snapshot& s, bool keepMix) {
    for (int i = 0; i < kSnapshotParams; ++i) {
        if (keepMix && i == kParamWet) continue;
        if (std::abs(getParamNormalized(static_cast<ParamID>(i)) - s[static_cast<std::size_t>(i)]) > 1e-9)
            edit(static_cast<ParamID>(i), s[static_cast<std::size_t>(i)]);
    }
}

void DepthMatrixController::recordUndo() {
    const Snapshot s = snapshot();
    if (!undo_.empty() && undo_.back() == s) return;
    undo_.push_back(s);
    if (undo_.size() > kUndoDepth) undo_.erase(undo_.begin());
    redo_.clear();
}

bool DepthMatrixController::undo() {
    if (undo_.empty()) return false;
    redo_.push_back(snapshot());
    const Snapshot s = undo_.back();
    undo_.pop_back();
    applySnapshot(s);
    return true;
}

bool DepthMatrixController::redo() {
    if (redo_.empty()) return false;
    undo_.push_back(snapshot());
    const Snapshot s = redo_.back();
    redo_.pop_back();
    applySnapshot(s);
    return true;
}

void DepthMatrixController::toggleAB() {
    ab_[static_cast<std::size_t>(abSlot_)] = snapshot();
    abValid_[static_cast<std::size_t>(abSlot_)] = true;
    abSlot_ ^= 1;
    if (abValid_[static_cast<std::size_t>(abSlot_)]) {
        recordUndo();
        applySnapshot(ab_[static_cast<std::size_t>(abSlot_)], mixLocked());
    } else {
        ab_[static_cast<std::size_t>(abSlot_)] = snapshot(); // first switch: B starts as a copy of A
        abValid_[static_cast<std::size_t>(abSlot_)] = true;
    }
}

std::string DepthMatrixController::userPresetFolder() const {
    namespace fs = std::filesystem;
#if defined(_WIN32)
    const char* base = std::getenv("APPDATA");
    fs::path p = base ? fs::path(base) : fs::path(".");
    p /= "HEM";
#else
    const char* home = std::getenv("HOME");
    fs::path p = home ? fs::path(home) / ".config" / "HEM" : fs::path(".");
#endif
    p /= "DepthMatrix";
    p /= "Presets";
    return p.string();
}

void DepthMatrixController::rescanUserPresets() {
    namespace fs = std::filesystem;
    user_.clear();
    std::error_code ec;
    const fs::path dir(userPresetFolder());
    if (!fs::is_directory(dir, ec)) return;
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(dir, ec))
        if (e.is_regular_file(ec) && e.path().extension() == ".hemdm") files.push_back(e.path());
    std::sort(files.begin(), files.end(), [](const fs::path& a, const fs::path& b) {
        const auto na = std::atoi(a.stem().string().c_str() + std::min<std::size_t>(5, a.stem().string().size()));
        const auto nb = std::atoi(b.stem().string().c_str() + std::min<std::size_t>(5, b.stem().string().size()));
        return na != nb ? na < nb : a < b;
    });
    for (const auto& f : files) {
        std::ifstream in(f);
        std::string line;
        UserPreset up;
        up.name = f.stem().string();
        up.values = factorySnapshot(0);
        int found = 0;
        while (std::getline(in, line)) {
            int idx = -1;
            double v = 0.0;
            if (std::sscanf(line.c_str(), "p%d=%lf", &idx, &v) == 2 && idx >= 0 && idx < kSnapshotParams) {
                up.values[static_cast<std::size_t>(idx)] = std::clamp(v, 0.0, 1.0);
                ++found;
            }
        }
        if (found > 0 && kNumFactory + static_cast<int>(user_.size()) < kMaxPresets) user_.push_back(up);
    }
}

std::string DepthMatrixController::presetName(int i) const {
    if (i < 0) return "";
    if (i < kNumFactory) return kFactoryNames[static_cast<std::size_t>(i)];
    const int u = i - kNumFactory;
    return u < static_cast<int>(user_.size()) ? user_[static_cast<std::size_t>(u)].name : "";
}

Snapshot DepthMatrixController::presetValues(int i) const {
    if (i < kNumFactory) return factorySnapshot(i);
    const int u = i - kNumFactory;
    return u < static_cast<int>(user_.size()) ? user_[static_cast<std::size_t>(u)].values : factorySnapshot(0);
}

void DepthMatrixController::loadPreset(int i) {
    const int n = presetCount();
    i = ((i % n) + n) % n;
    recordUndo();
    applySnapshot(presetValues(i), mixLocked());
    edit(kParamPreset, normFromPreset(i));
}

int DepthMatrixController::currentPreset() const {
    return std::clamp(static_cast<int>(presetFromNorm(const_cast<DepthMatrixController*>(this)->getParamNormalized(kParamPreset))), 0, presetCount() - 1);
}

bool DepthMatrixController::presetModified() const {
    const Snapshot cur = snapshot(), p = presetValues(currentPreset());
    const bool locked = mixLocked();
    for (int i = 0; i < kSnapshotParams; ++i) {
        if (locked && i == kParamWet) continue;
        if (std::abs(cur[static_cast<std::size_t>(i)] - p[static_cast<std::size_t>(i)]) > 1e-4) return true;
    }
    return false;
}

int DepthMatrixController::saveUserPreset() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path dir(userPresetFolder());
    fs::create_directories(dir, ec);
    int n = 1;
    while (fs::exists(dir / ("User " + std::to_string(n) + ".hemdm"), ec)) ++n;
    const fs::path file = dir / ("User " + std::to_string(n) + ".hemdm");
    {
        std::ofstream out(file);
        if (!out) return -1;
        const Snapshot s = snapshot();
        out << "HEM DepthMatrix preset 1\n";
        char line[96];
        for (int i = 0; i < kSnapshotParams; ++i) {
            std::snprintf(line, sizeof line, "p%d=%.9f\n", i, s[static_cast<std::size_t>(i)]);
            out << line;
        }
        if (!out) return -1;
    }
    rescanUserPresets();
    for (int i = kNumFactory; i < presetCount(); ++i)
        if (presetName(i) == file.stem().string()) {
            edit(kParamPreset, normFromPreset(i));
            return i;
        }
    return -1;
}

} // namespace hem::dmatrix
