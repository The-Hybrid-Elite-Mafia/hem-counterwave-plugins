// HEM GraphicForge - VST3 edit controller.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "GraphicForgeController.h"

#include "GraphicForgeEditor.h"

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
#include <sstream>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::gforge {

namespace {
constexpr std::size_t kUndoDepth = 64;

RangeParameter* addRange(ParameterContainer& pc, ParamID id, const char16* title, const char16* units, double lo, double hi, double def,
                         int32 precision, int32 flags = ParameterInfo::kCanAutomate) {
    auto* p = new RangeParameter(title, id, units, lo, hi, def, 0, flags);
    p->setPrecision(precision);
    pc.addParameter(p);
    return p;
}
void addList(ParameterContainer& pc, ParamID id, const char16* title, std::initializer_list<const char16*> items, int defIndex,
             int32 flags = ParameterInfo::kCanAutomate | ParameterInfo::kIsList) {
    auto* p = new StringListParameter(title, id, nullptr, flags);
    for (const auto* s : items) p->appendString(s);
    p->setNormalized(p->toNormalized(defIndex));
    p->getInfo().defaultNormalizedValue = p->toNormalized(defIndex);
    pc.addParameter(p);
}
void addReadOnly(ParameterContainer& pc, ParamID id, const char16* title) {
    pc.addParameter(title, nullptr, 0, 0.0, ParameterInfo::kIsReadOnly | ParameterInfo::kIsHidden, id);
}
} // namespace

tresult PLUGIN_API GraphicForgeController::initialize(FUnknown* context) {
    const tresult r = EditControllerEx1::initialize(context);
    if (r != kResultOk) return r;
    static const char16* names[kBands] = {STR16("31 Hz"), STR16("63 Hz"), STR16("125 Hz"), STR16("250 Hz"), STR16("500 Hz"),
                                          STR16("1 kHz"), STR16("2 kHz"), STR16("4 kHz"), STR16("8 kHz"), STR16("16 kHz")};
    for (int b = 0; b < kBands; ++b) addRange(parameters, static_cast<ParamID>(kParamBand0 + b), names[b], STR16("dB"), -kBandRangeDb, kBandRangeDb, 0.0, 1);
    addList(parameters, kParamEqIn, STR16("EQ"), {STR16("Out"), STR16("In")}, 1);
    addList(parameters, kParamAnalog, STR16("Analog"), {STR16("Off"), STR16("On")}, 0);
    addList(parameters, kParamPolL, STR16("Polarity L"), {STR16("Normal"), STR16("Inverted")}, 0);
    addList(parameters, kParamPolR, STR16("Polarity R"), {STR16("Normal"), STR16("Inverted")}, 0);
    addRange(parameters, kParamOutput, STR16("Output"), STR16("dB"), kOutMinDb, kOutMaxDb, 0.0, 1);
    addList(parameters, kParamBypass, STR16("Master Bypass"), {STR16("Off"), STR16("On")}, 0,
            ParameterInfo::kCanAutomate | ParameterInfo::kIsBypass | ParameterInfo::kIsList);
    addRange(parameters, kParamPreset, STR16("Preset"), nullptr, 0.0, kMaxPresets - 1, 0.0, 0, ParameterInfo::kIsHidden);
    addReadOnly(parameters, kOutPeakL, STR16("Output Peak L"));
    addReadOnly(parameters, kOutPeakR, STR16("Output Peak R"));
    addReadOnly(parameters, kOutHeld, STR16("Peak Hold"));
    addReadOnly(parameters, kOutClipL, STR16("Clip L"));
    addReadOnly(parameters, kOutClipR, STR16("Clip R"));
    rescanUserPresets();
    return kResultOk;
}

tresult PLUGIN_API GraphicForgeController::setComponentState(IBStream* state) {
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

IPlugView* PLUGIN_API GraphicForgeController::createView(FIDString name) {
    if (name && std::strcmp(name, ViewType::kEditor) == 0) return new GraphicForgeEditor(this);
    return nullptr;
}

void GraphicForgeController::edit(ParamID id, double v) {
    v = std::clamp(v, 0.0, 1.0);
    beginEdit(id);
    setParamNormalized(id, v);
    performEdit(id, v);
    endEdit(id);
}

Snapshot GraphicForgeController::snapshot() const {
    Snapshot s{};
    for (int i = 0; i < kSnapshotParams; ++i) s[static_cast<std::size_t>(i)] = const_cast<GraphicForgeController*>(this)->getParamNormalized(static_cast<ParamID>(i));
    return s;
}

void GraphicForgeController::applySnapshot(const Snapshot& s) {
    for (int i = 0; i < kSnapshotParams; ++i)
        if (std::abs(getParamNormalized(static_cast<ParamID>(i)) - s[static_cast<std::size_t>(i)]) > 1e-9)
            edit(static_cast<ParamID>(i), s[static_cast<std::size_t>(i)]);
}

void GraphicForgeController::recordUndo() {
    const Snapshot s = snapshot();
    if (!undo_.empty() && undo_.back() == s) return;
    undo_.push_back(s);
    if (undo_.size() > kUndoDepth) undo_.erase(undo_.begin());
    redo_.clear();
}

bool GraphicForgeController::undo() {
    if (undo_.empty()) return false;
    redo_.push_back(snapshot());
    const Snapshot s = undo_.back();
    undo_.pop_back();
    applySnapshot(s);
    return true;
}

bool GraphicForgeController::redo() {
    if (redo_.empty()) return false;
    undo_.push_back(snapshot());
    const Snapshot s = redo_.back();
    redo_.pop_back();
    applySnapshot(s);
    return true;
}

void GraphicForgeController::toggleAB() {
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

std::string GraphicForgeController::userPresetFolder() const {
    namespace fs = std::filesystem;
#if defined(_WIN32)
    const char* base = std::getenv("APPDATA");
    fs::path p = base ? fs::path(base) : fs::path(".");
    p /= "HEM";
#else
    const char* home = std::getenv("HOME");
    fs::path p = home ? fs::path(home) / ".config" / "HEM" : fs::path(".");
#endif
    p /= "GraphicForge";
    p /= "Presets";
    return p.string();
}

void GraphicForgeController::rescanUserPresets() {
    namespace fs = std::filesystem;
    user_.clear();
    std::error_code ec;
    const fs::path dir(userPresetFolder());
    if (!fs::is_directory(dir, ec)) return;
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(dir, ec))
        if (e.is_regular_file(ec) && e.path().extension() == ".hemgf") files.push_back(e.path());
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

std::string GraphicForgeController::presetName(int i) const {
    if (i < 0) return "";
    if (i < kNumFactory) return kFactory[static_cast<std::size_t>(i)].name;
    const int u = i - kNumFactory;
    return u < static_cast<int>(user_.size()) ? user_[static_cast<std::size_t>(u)].name : "";
}

Snapshot GraphicForgeController::presetValues(int i) const {
    if (i < kNumFactory) return factorySnapshot(i);
    const int u = i - kNumFactory;
    return u < static_cast<int>(user_.size()) ? user_[static_cast<std::size_t>(u)].values : factorySnapshot(0);
}

void GraphicForgeController::loadPreset(int i) {
    const int n = presetCount();
    i = ((i % n) + n) % n;
    recordUndo();
    applySnapshot(presetValues(i));
    edit(kParamPreset, normFromPreset(i));
}

int GraphicForgeController::currentPreset() const {
    return std::clamp(static_cast<int>(presetFromNorm(const_cast<GraphicForgeController*>(this)->getParamNormalized(kParamPreset))), 0,
                      presetCount() - 1);
}

bool GraphicForgeController::presetModified() const {
    const Snapshot cur = snapshot(), p = presetValues(currentPreset());
    for (int i = 0; i < kSnapshotParams; ++i)
        if (std::abs(cur[static_cast<std::size_t>(i)] - p[static_cast<std::size_t>(i)]) > 1e-4) return true;
    return false;
}

int GraphicForgeController::saveUserPreset() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path dir(userPresetFolder());
    fs::create_directories(dir, ec);
    int n = 1;
    while (fs::exists(dir / ("User " + std::to_string(n) + ".hemgf"), ec)) ++n;
    const fs::path file = dir / ("User " + std::to_string(n) + ".hemgf");
    {
        std::ofstream out(file);
        if (!out) return -1;
        const Snapshot s = snapshot();
        out << "HEM GraphicForge preset 1\n";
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

void GraphicForgeController::sendReset(int what) {
    if (IMessage* m = allocateMessage()) {
        m->setMessageID(kMsgReset);
        m->getAttributes()->setInt("what", what);
        sendMessage(m);
        m->release();
    }
}

} // namespace hem::gforge
