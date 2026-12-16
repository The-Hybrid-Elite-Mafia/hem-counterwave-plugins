// HEM ConsoleCore - VST3 edit controller.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ConsoleCoreController.h"

#include "ConsoleCoreEditor.h"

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

namespace hem::ccore {

namespace {
constexpr std::size_t kUndoDepth = 64;

// A parameter whose host text is the faceplate's readout text (dB / Hz / % / ms / ratio).
class LawParameter : public Parameter {
public:
    LawParameter(const char16* title, ParamID id, double def, int32 flags = ParameterInfo::kCanAutomate)
        : Parameter(title, id, nullptr, def, 0, flags) {}
    void toString(ParamValue normValue, String128 string) const override {
        const std::string t = readoutText(getInfo().id, normValue);
        UString(string, 128).fromAscii(t.c_str());
    }
    bool fromString(const TChar* string, ParamValue& normValue) const override {
        (void)string;
        (void)normValue;
        return false;
    }
};

void addLaw(ParameterContainer& pc, ParamID id, const char* title, double def) {
    String128 t;
    UString(t, 128).fromAscii(title);
    pc.addParameter(new LawParameter(t, id, def));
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

tresult PLUGIN_API ConsoleCoreController::initialize(FUnknown* context) {
    const tresult r = EditControllerEx1::initialize(context);
    if (r != kResultOk) return r;
    const auto d = defaultParams();
    addLaw(parameters, kParamLineGain, "Line Gain", d[kParamLineGain]);
    addLaw(parameters, kParamDrive, "Pre Drive", d[kParamDrive]);
    addLaw(parameters, kParamThd, "Analog THD", d[kParamThd]);
    addList(parameters, kParamPad, "Pad -20 dB", {"Off", "On"}, d[kParamPad]);
    addList(parameters, kParamPolarity, "Polarity", {"Normal", "Inverted"}, d[kParamPolarity]);
    addLaw(parameters, kParamHp, "HP Freq", d[kParamHp]);
    addLaw(parameters, kParamLp, "LP Freq", d[kParamLp]);
    addList(parameters, kParamFilterSplit, "Filter Split", {"Off", "On"}, d[kParamFilterSplit]);
    addLaw(parameters, kParamCompThresh, "Comp Threshold", d[kParamCompThresh]);
    addLaw(parameters, kParamCompRatio, "Comp Ratio", d[kParamCompRatio]);
    addList(parameters, kParamCompFast, "Comp Fast Attack", {"Off", "On"}, d[kParamCompFast]);
    addLaw(parameters, kParamCompRelease, "Comp Release", d[kParamCompRelease]);
    addList(parameters, kParamGateMode, "Gate Mode", {"Gate", "Expand"}, d[kParamGateMode]);
    addLaw(parameters, kParamGateThresh, "Gate Threshold", d[kParamGateThresh]);
    addLaw(parameters, kParamGateRange, "Gate Range", d[kParamGateRange]);
    addList(parameters, kParamGateFast, "Gate Fast Attack", {"Off", "On"}, d[kParamGateFast]);
    addLaw(parameters, kParamGateRelease, "Gate Release", d[kParamGateRelease]);
    addList(parameters, kParamDynEnable, "Dynamics Enable", {"Off", "On"}, d[kParamDynEnable]);
    addList(parameters, kParamExtSc, "External Side-chain", {"Int", "Ext"}, d[kParamExtSc]);
    addLaw(parameters, kParamLfFreq, "LF Freq", d[kParamLfFreq]);
    addLaw(parameters, kParamLfGain, "LF Gain", d[kParamLfGain]);
    addList(parameters, kParamLfBell, "LF Type", {"Shelf", "Bell"}, d[kParamLfBell]);
    addLaw(parameters, kParamHmfFreq, "HMF Freq", d[kParamHmfFreq]);
    addLaw(parameters, kParamHmfGain, "HMF Gain", d[kParamHmfGain]);
    addLaw(parameters, kParamHmfQ, "HMF Q", d[kParamHmfQ]);
    addLaw(parameters, kParamLmfFreq, "LMF Freq", d[kParamLmfFreq]);
    addLaw(parameters, kParamLmfGain, "LMF Gain", d[kParamLmfGain]);
    addLaw(parameters, kParamLmfQ, "LMF Q", d[kParamLmfQ]);
    addLaw(parameters, kParamHfFreq, "HF Freq", d[kParamHfFreq]);
    addLaw(parameters, kParamHfGain, "HF Gain", d[kParamHfGain]);
    addList(parameters, kParamHfBell, "HF Type", {"Shelf", "Bell"}, d[kParamHfBell]);
    addList(parameters, kParamEqChar, "EQ Character", {"A", "B"}, d[kParamEqChar]);
    addList(parameters, kParamEqSolo, "EQ Solo", {"Off", "On"}, d[kParamEqSolo]);
    addList(parameters, kParamEqEnable, "EQ Enable", {"Off", "On"}, d[kParamEqEnable]);
    addList(parameters, kParamEqToSc, "EQ to Side-chain", {"Off", "On"}, d[kParamEqToSc]);
    addLaw(parameters, kParamOutput, "Output", d[kParamOutput]);
    addLaw(parameters, kParamWidth, "Width", d[kParamWidth]);
    addList(parameters, kParamReverse, "Reverse L/R", {"Off", "On"}, d[kParamReverse]);
    addList(parameters, kParamMaxWidth, "Max Width", {"Off", "On"}, d[kParamMaxWidth]);
    addLaw(parameters, kParamProtectLows, "Protect Lows", d[kParamProtectLows]);
    addList(parameters, kParamVuSource, "VU Source", {"In", "Out"}, d[kParamVuSource]);
    addList(parameters, kParamFamily, "Family Mode", {"Classic", "Extended"}, d[kParamFamily]);
    {
        String128 t;
        UString(t, 128).fromAscii("Signal Order");
        auto* p = new StringListParameter(t, kParamOrder, nullptr, ParameterInfo::kCanAutomate | ParameterInfo::kIsList);
        static const char* const names[kNumBlocks] = {"Filter", "Dyn", "EQ", "Out"};
        for (int i = 0; i < kNumOrders; ++i) {
            const auto o = orderFromIndex(i);
            char b[64];
            std::snprintf(b, sizeof b, "%s > %s > %s > %s", names[o[0]], names[o[1]], names[o[2]], names[o[3]]);
            String128 it;
            UString(it, 128).fromAscii(b);
            p->appendString(it);
        }
        p->setNormalized(d[kParamOrder]);
        p->getInfo().defaultNormalizedValue = d[kParamOrder];
        parameters.addParameter(p);
    }
    addList(parameters, kParamRouting, "Side-chain Tap", {"Pre", "Ins", "Post"}, d[kParamRouting]);
    addList(parameters, kParamBypass, "Master Bypass", {"Off", "On"}, d[kParamBypass], ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass | ParameterInfo::kIsList);
    addList(parameters, kParamClipReset, "Clip Reset", {"A", "B"}, d[kParamClipReset], ParameterInfo::kIsList | ParameterInfo::kIsHidden);
    auto* preset = new RangeParameter(STR16("Preset"), kParamPreset, nullptr, 0.0, kMaxPresets - 1, 0.0, 0, ParameterInfo::kIsHidden);
    preset->setPrecision(0);
    parameters.addParameter(preset);
    addReadOnly(parameters, kOutCompGr, STR16("Comp GR"));
    addReadOnly(parameters, kOutGateGr, STR16("Gate GR"));
    addReadOnly(parameters, kOutPeakL, STR16("Output Peak L"));
    addReadOnly(parameters, kOutPeakR, STR16("Output Peak R"));
    addReadOnly(parameters, kOutVu, STR16("VU"));
    addReadOnly(parameters, kOutClip, STR16("Clip"));
    rescanUserPresets();
    return kResultOk;
}

tresult PLUGIN_API ConsoleCoreController::setComponentState(IBStream* state) {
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

IPlugView* PLUGIN_API ConsoleCoreController::createView(FIDString name) {
    if (name && std::strcmp(name, ViewType::kEditor) == 0) return new ConsoleCoreEditor(this);
    return nullptr;
}

void ConsoleCoreController::edit(ParamID id, double v) {
    v = std::clamp(v, 0.0, 1.0);
    beginEdit(id);
    setParamNormalized(id, v);
    performEdit(id, v);
    endEdit(id);
}

Snapshot ConsoleCoreController::snapshot() const {
    Snapshot s{};
    for (int i = 0; i < kSnapshotParams; ++i) s[static_cast<std::size_t>(i)] = const_cast<ConsoleCoreController*>(this)->getParamNormalized(static_cast<ParamID>(i));
    return s;
}

void ConsoleCoreController::applySnapshot(const Snapshot& s) {
    for (int i = 0; i < kSnapshotParams; ++i)
        if (std::abs(getParamNormalized(static_cast<ParamID>(i)) - s[static_cast<std::size_t>(i)]) > 1e-9)
            edit(static_cast<ParamID>(i), s[static_cast<std::size_t>(i)]);
}

void ConsoleCoreController::recordUndo() {
    const Snapshot s = snapshot();
    if (!undo_.empty() && undo_.back() == s) return;
    undo_.push_back(s);
    if (undo_.size() > kUndoDepth) undo_.erase(undo_.begin());
    redo_.clear();
}

bool ConsoleCoreController::undo() {
    if (undo_.empty()) return false;
    redo_.push_back(snapshot());
    const Snapshot s = undo_.back();
    undo_.pop_back();
    applySnapshot(s);
    return true;
}

bool ConsoleCoreController::redo() {
    if (redo_.empty()) return false;
    undo_.push_back(snapshot());
    const Snapshot s = redo_.back();
    redo_.pop_back();
    applySnapshot(s);
    return true;
}

void ConsoleCoreController::toggleAB() {
    ab_[static_cast<std::size_t>(abSlot_)] = snapshot();
    abValid_[static_cast<std::size_t>(abSlot_)] = true;
    abSlot_ ^= 1;
    if (abValid_[static_cast<std::size_t>(abSlot_)]) {
        recordUndo();
        applySnapshot(ab_[static_cast<std::size_t>(abSlot_)]);
    } else {
        ab_[static_cast<std::size_t>(abSlot_)] = snapshot(); // first switch: B starts as a copy of A
        abValid_[static_cast<std::size_t>(abSlot_)] = true;
    }
}

std::string ConsoleCoreController::userPresetFolder() const {
    namespace fs = std::filesystem;
#if defined(_WIN32)
    const char* base = std::getenv("APPDATA");
    fs::path p = base ? fs::path(base) : fs::path(".");
    p /= "HEM";
#else
    const char* home = std::getenv("HOME");
    fs::path p = home ? fs::path(home) / ".config" / "HEM" : fs::path(".");
#endif
    p /= "ConsoleCore";
    p /= "Presets";
    return p.string();
}

void ConsoleCoreController::rescanUserPresets() {
    namespace fs = std::filesystem;
    user_.clear();
    std::error_code ec;
    const fs::path dir(userPresetFolder());
    if (!fs::is_directory(dir, ec)) return;
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(dir, ec))
        if (e.is_regular_file(ec) && e.path().extension() == ".hemcc") files.push_back(e.path());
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

std::string ConsoleCoreController::presetName(int i) const {
    if (i < 0) return "";
    if (i < kNumFactory) return kFactory[static_cast<std::size_t>(i)].name;
    const int u = i - kNumFactory;
    return u < static_cast<int>(user_.size()) ? user_[static_cast<std::size_t>(u)].name : "";
}

Snapshot ConsoleCoreController::presetValues(int i) const {
    if (i < kNumFactory) return factorySnapshot(i);
    const int u = i - kNumFactory;
    return u < static_cast<int>(user_.size()) ? user_[static_cast<std::size_t>(u)].values : factorySnapshot(0);
}

void ConsoleCoreController::loadPreset(int i) {
    const int n = presetCount();
    i = ((i % n) + n) % n;
    recordUndo();
    applySnapshot(presetValues(i));
    edit(kParamPreset, normFromPreset(i));
}

int ConsoleCoreController::currentPreset() const {
    return std::clamp(static_cast<int>(presetFromNorm(const_cast<ConsoleCoreController*>(this)->getParamNormalized(kParamPreset))), 0, presetCount() - 1);
}

bool ConsoleCoreController::presetModified() const {
    const Snapshot cur = snapshot(), p = presetValues(currentPreset());
    for (int i = 0; i < kSnapshotParams; ++i) {
        if (i == kParamVuSource) continue; // what the VU shows is not part of the sound
        if (std::abs(cur[static_cast<std::size_t>(i)] - p[static_cast<std::size_t>(i)]) > 1e-4) return true;
    }
    return false;
}

int ConsoleCoreController::saveUserPreset() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path dir(userPresetFolder());
    fs::create_directories(dir, ec);
    int n = 1;
    while (fs::exists(dir / ("User " + std::to_string(n) + ".hemcc"), ec)) ++n;
    const fs::path file = dir / ("User " + std::to_string(n) + ".hemcc");
    {
        std::ofstream out(file);
        if (!out) return -1;
        const Snapshot s = snapshot();
        out << "HEM ConsoleCore preset 1\n";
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

} // namespace hem::ccore
