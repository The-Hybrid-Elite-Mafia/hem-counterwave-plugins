// HEM ChannelMatrix - VST3 edit controller.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "ChannelMatrixController.h"

#include "ChannelMatrixEditor.h"
#include "ChannelMatrixText.h"

#include "base/source/fstreamer.h"
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/base/ustring.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "public.sdk/source/vst/vstparameters.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::cmatrix {

namespace {
constexpr std::size_t kUndoDepth = 64;

// every ChannelMatrix controller open in this program (UI thread; the mutex only guards open / close)
std::mutex& channelsMutex() {
    static std::mutex m;
    return m;
}
std::vector<ChannelMatrixController*>& channels() {
    static std::vector<ChannelMatrixController*> v;
    return v;
}
ChannelMatrixController* findChannel(int number) {
    std::lock_guard<std::mutex> lock(channelsMutex());
    for (auto* c : channels())
        if (c->channelNumber() == number) return c;
    return nullptr;
}

class LawParameter : public Parameter {
public:
    LawParameter(const char16* title, ParamID id, double def, int32 flags, int32 steps)
        : Parameter(title, id, nullptr, def, steps, flags) {}
    void toString(ParamValue normValue, String128 string) const override {
        UString(string, 128).fromAscii(readoutText(getInfo().id, normValue).c_str());
    }
    bool fromString(const TChar*, ParamValue&) const override { return false; }
};

void addParam(ParameterContainer& pc, ParamID id, double def, int32 flags = ParameterInfo::kCanAutomate) {
    const ParamText pt = paramText(id);
    String128 t;
    UString(t, 128).fromAscii(pt.title);
    if (pt.items.empty()) {
        pc.addParameter(new LawParameter(t, id, def, flags, id == kParamOrder ? kNumOrders - 1 : 0));
        return;
    }
    auto* p = new StringListParameter(t, id, nullptr, flags | ParameterInfo::kIsList);
    for (const char* s : pt.items) {
        String128 it;
        UString(it, 128).fromAscii(s);
        p->appendString(it);
    }
    p->setNormalized(def);
    p->getInfo().defaultNormalizedValue = def;
    pc.addParameter(p);
}
void addReadOnly(ParameterContainer& pc, ParamID id, const char16* title) {
    pc.addParameter(title, nullptr, 0, 0.0, ParameterInfo::kIsReadOnly | ParameterInfo::kIsHidden, id);
}
std::string attrString(IAttributeList* a, const char* key) {
    const void* data = nullptr;
    uint32 size = 0;
    if (a && a->getBinary(key, data, size) == kResultOk && data) return std::string(static_cast<const char*>(data), size);
    return {};
}
std::vector<std::string> extraPluginFolders() {
    // optional: one extra VST3 folder per line in <user folder>/HEM/ChannelMatrix/folders.txt
    namespace fs = std::filesystem;
    std::vector<std::string> out;
    std::ifstream in(fs::path(pluginCachePath()).parent_path() / "folders.txt");
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (!line.empty() && line[0] != '#') out.push_back(line);
    }
    return out;
}
} // namespace

ChannelMatrixController::ChannelMatrixController() = default;
ChannelMatrixController::~ChannelMatrixController() = default;

tresult PLUGIN_API ChannelMatrixController::initialize(FUnknown* context) {
    const tresult r = EditControllerEx1::initialize(context);
    if (r != kResultOk) return r;
    const auto d = defaultParams();
    for (int i = 0; i < kNumParams; ++i) {
        const auto id = static_cast<ParamID>(i);
        int32 flags = ParameterInfo::kCanAutomate;
        if (id == kParamBypass) flags |= ParameterInfo::kIsBypass;
        if (id == kParamPreset) flags = ParameterInfo::kIsHidden;
        if (id >= kParamFocus && id <= kParamFocusAll) flags = 0; // editor state: saved with the project, not automated
        addParam(parameters, id, d[static_cast<std::size_t>(i)], flags);
    }
    addReadOnly(parameters, kOutInPeakL, STR16("Input Peak L"));
    addReadOnly(parameters, kOutInPeakR, STR16("Input Peak R"));
    addReadOnly(parameters, kOutOutPeakL, STR16("Output Peak L"));
    addReadOnly(parameters, kOutOutPeakR, STR16("Output Peak R"));
    addReadOnly(parameters, kOutB1Gr, STR16("Band 1 GR"));
    addReadOnly(parameters, kOutB2Gr, STR16("Band 2 GR"));
    addReadOnly(parameters, kOutCompGr, STR16("Comp GR"));
    addReadOnly(parameters, kOutGateGr, STR16("Gate GR"));
    addReadOnly(parameters, kOutVu, STR16("VU"));
    addReadOnly(parameters, kOutListening, STR16("Listening"));
    rescanUserPresets();
    plugins_ = loadPluginCache();
    {
        std::lock_guard<std::mutex> lock(channelsMutex());
        int n = 1;
        for (;;) {
            bool used = false;
            for (auto* c : channels()) used = used || c->channel_ == n;
            if (!used) break;
            ++n;
        }
        channel_ = n;
        channels().push_back(this);
    }
    return kResultOk;
}

tresult PLUGIN_API ChannelMatrixController::terminate() {
    insertWindow_.close();
    {
        std::lock_guard<std::mutex> lock(channelsMutex());
        auto& v = channels();
        v.erase(std::remove(v.begin(), v.end(), this), v.end());
    }
    return EditControllerEx1::terminate();
}

tresult PLUGIN_API ChannelMatrixController::connect(IConnectionPoint* other) {
    const tresult r = EditControllerEx1::connect(other);
    if (r == kResultOk) sendSimple(kMsgHello); // the processor answers with what is in the INSERT slot
    return r;
}

void ChannelMatrixController::sendSimple(const char* id) {
    if (auto* m = allocateMessage()) {
        m->setMessageID(id);
        sendMessage(m);
        m->release();
    }
}

tresult PLUGIN_API ChannelMatrixController::notify(IMessage* message) {
    if (!message || !message->getMessageID()) return kInvalidArgument;
    const char* id = message->getMessageID();
    if (std::strcmp(id, kMsgInsert) == 0) {
        auto* a = message->getAttributes();
        int64 newId = 0, latency = 0;
        if (a) {
            a->getInt("id", newId);
            a->getInt("latency", latency);
        }
        if (newId != insertId_) insertWindow_.close();
        const bool latencyChanged = static_cast<int>(latency) != insertLatency_;
        insertId_ = newId;
        insertName_ = attrString(a, "name");
        insertPath_ = attrString(a, "path");
        insertError_ = attrString(a, "error");
        insertLatency_ = static_cast<int>(latency);
        if (latencyChanged && componentHandler) componentHandler->restartComponent(kLatencyChanged);
        if (onInsertChanged) onInsertChanged();
        return kResultOk;
    }
    if (std::strcmp(id, kMsgDirty) == 0) {
        if (componentHandler) {
            FUnknownPtr<IComponentHandler2> h2(componentHandler);
            if (h2) h2->setDirty(true);
        }
        return kResultOk;
    }
    return EditControllerEx1::notify(message);
}

tresult PLUGIN_API ChannelMatrixController::setComponentState(IBStream* state) {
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
    return kResultOk; // the INSERT blob that follows belongs to the processor; it announces the insert itself
}

IPlugView* PLUGIN_API ChannelMatrixController::createView(FIDString name) {
    if (name && std::strcmp(name, ViewType::kEditor) == 0) return new ChannelMatrixEditor(this);
    return nullptr;
}

// ------------------------------------------------------------------------------------------------ editing
void ChannelMatrixController::edit(ParamID id, double v) {
    v = std::clamp(v, 0.0, 1.0);
    beginEdit(id);
    setParamNormalized(id, v);
    performEdit(id, v);
    endEdit(id);
    linkOut(id, v);
}

void ChannelMatrixController::perform(ParamID id, double v) {
    v = std::clamp(v, 0.0, 1.0);
    setParamNormalized(id, v);
    performEdit(id, v);
    linkOut(id, v);
}

Snapshot ChannelMatrixController::snapshot() const {
    Snapshot s{};
    for (int i = 0; i < kSnapshotParams; ++i) s[static_cast<std::size_t>(i)] = value(static_cast<ParamID>(i));
    return s;
}

void ChannelMatrixController::applySnapshot(const Snapshot& s) {
    for (int i = 0; i < kSnapshotParams; ++i)
        if (std::abs(value(static_cast<ParamID>(i)) - s[static_cast<std::size_t>(i)]) > 1e-9) edit(static_cast<ParamID>(i), s[static_cast<std::size_t>(i)]);
}

void ChannelMatrixController::recordUndo() {
    const Snapshot s = snapshot();
    if (!undo_.empty() && undo_.back() == s) return;
    undo_.push_back(s);
    if (undo_.size() > kUndoDepth) undo_.erase(undo_.begin());
    redo_.clear();
}

bool ChannelMatrixController::undo() {
    if (undo_.empty()) return false;
    redo_.push_back(snapshot());
    const Snapshot s = undo_.back();
    undo_.pop_back();
    applySnapshot(s);
    return true;
}

bool ChannelMatrixController::redo() {
    if (redo_.empty()) return false;
    undo_.push_back(snapshot());
    const Snapshot s = redo_.back();
    redo_.pop_back();
    applySnapshot(s);
    return true;
}

void ChannelMatrixController::toggleAB() {
    ab_[static_cast<std::size_t>(abSlot_)] = snapshot();
    abValid_[static_cast<std::size_t>(abSlot_)] = true;
    abSlot_ ^= 1;
    if (abValid_[static_cast<std::size_t>(abSlot_)]) {
        recordUndo();
        applySnapshot(ab_[static_cast<std::size_t>(abSlot_)]);
    } else {
        ab_[static_cast<std::size_t>(abSlot_)] = snapshot();
        abValid_[static_cast<std::size_t>(abSlot_)] = true;
    }
}

// ------------------------------------------------------------------------------------------------ presets
std::string ChannelMatrixController::userPresetFolder() const {
    namespace fs = std::filesystem;
#if defined(_WIN32)
    const char* base = std::getenv("APPDATA");
    fs::path p = base ? fs::path(base) : fs::path(".");
    p /= "HEM";
#else
    const char* home = std::getenv("HOME");
    fs::path p = home ? fs::path(home) / ".config" / "HEM" : fs::path(".");
#endif
    p /= "ChannelMatrix";
    p /= "Presets";
    return p.string();
}

void ChannelMatrixController::rescanUserPresets() {
    namespace fs = std::filesystem;
    user_.clear();
    std::error_code ec;
    const fs::path dir(userPresetFolder());
    if (!fs::is_directory(dir, ec)) return;
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(dir, ec))
        if (e.is_regular_file(ec) && e.path().extension() == ".hemcm") files.push_back(e.path());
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

std::string ChannelMatrixController::presetName(int i) const {
    if (i < 0) return "";
    if (i < kNumFactory) return kFactory[static_cast<std::size_t>(i)].name;
    const int u = i - kNumFactory;
    return u < static_cast<int>(user_.size()) ? user_[static_cast<std::size_t>(u)].name : "";
}

Snapshot ChannelMatrixController::presetValues(int i) const {
    if (i < kNumFactory) return factorySnapshot(i);
    const int u = i - kNumFactory;
    return u < static_cast<int>(user_.size()) ? user_[static_cast<std::size_t>(u)].values : factorySnapshot(0);
}

void ChannelMatrixController::loadPreset(int i) {
    const int n = presetCount();
    i = ((i % n) + n) % n;
    recordUndo();
    applySnapshot(presetValues(i));
    edit(kParamPreset, normFromPreset(i));
}

int ChannelMatrixController::currentPreset() const {
    return std::clamp(static_cast<int>(presetFromNorm(value(kParamPreset))), 0, presetCount() - 1);
}

bool ChannelMatrixController::presetModified() const {
    const Snapshot cur = snapshot(), p = presetValues(currentPreset());
    for (int i = 0; i < kSnapshotParams; ++i) {
        if (i == kParamVuSource || i == kParamVuCal) continue; // what the VU shows is not part of the sound
        if (std::abs(cur[static_cast<std::size_t>(i)] - p[static_cast<std::size_t>(i)]) > 1e-4) return true;
    }
    return false;
}

int ChannelMatrixController::saveUserPreset() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path dir(userPresetFolder());
    fs::create_directories(dir, ec);
    int n = 1;
    while (fs::exists(dir / ("User " + std::to_string(n) + ".hemcm"), ec)) ++n;
    const fs::path file = dir / ("User " + std::to_string(n) + ".hemcm");
    {
        std::ofstream out(file);
        if (!out) return -1;
        const Snapshot s = snapshot();
        out << "HEM ChannelMatrix preset 1\n";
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

// ------------------------------------------------------------------------------------------------ CHANNEL LINK / COPY
std::vector<int> ChannelMatrixController::openChannels() {
    std::lock_guard<std::mutex> lock(channelsMutex());
    std::vector<int> v;
    for (auto* c : channels()) v.push_back(c->channel_);
    std::sort(v.begin(), v.end());
    return v;
}

bool ChannelMatrixController::linkedParam(ParamID id) const {
    if (id >= static_cast<ParamID>(kSnapshotParams)) return false;
    if (on(value(kParamExcludeSc)) && isSideChainParam(id)) return false;
    const int mod = moduleOfParam(id);
    const bool focusAll = on(value(kParamFocusAll));
    if (!focusAll && mod != listIndex(value(kParamFocus), kNumModules)) return false; // CURRENT: only the EXPANDed module
    if (on(value(kParamScopeAll))) return true;
    switch (mod) {
    case kModEq: return on(value(kParamScopeEq));
    case kModDual: return on(value(kParamScopeDyn));
    case kModComp: return on(value(kParamScopeComp));
    case kModGate: return on(value(kParamScopeGate));
    case kModInsert: return on(value(kParamScopeInsert));
    default: return false; // PRE and MASTER ride along only with ALL
    }
}

int ChannelMatrixController::linkedPartners() const {
    if (!on(value(kParamLinkMode))) return 0;
    const int group = listIndex(value(kParamGroup), kNumGroups);
    std::lock_guard<std::mutex> lock(channelsMutex());
    int n = 0;
    for (auto* c : channels())
        if (c != this && on(c->value(kParamLinkMode)) && listIndex(c->value(kParamGroup), kNumGroups) == group) ++n;
    return n;
}

void ChannelMatrixController::linkOut(ParamID id, double v) {
    if (linking_ || !on(value(kParamLinkMode)) || !linkedParam(id)) return;
    const int group = listIndex(value(kParamGroup), kNumGroups);
    std::vector<ChannelMatrixController*> targets;
    {
        std::lock_guard<std::mutex> lock(channelsMutex());
        for (auto* c : channels())
            if (c != this && on(c->value(kParamLinkMode)) && listIndex(c->value(kParamGroup), kNumGroups) == group) targets.push_back(c);
    }
    for (auto* c : targets) {
        if (std::abs(c->value(id) - v) <= 1e-12) continue;
        c->linking_ = true; // the partner does not send it back round the group
        c->edit(id, v);
        c->linking_ = false;
    }
}

bool ChannelMatrixController::copyChannel(int fromChannel, int toChannel) const {
    if (fromChannel == 0) fromChannel = channel_;
    if (toChannel == 0) toChannel = channel_;
    if (fromChannel == toChannel) return false;
    ChannelMatrixController* from = findChannel(fromChannel);
    ChannelMatrixController* to = findChannel(toChannel);
    if (!from || !to) return false;
    to->recordUndo();
    const Snapshot s = from->snapshot();
    const bool was = to->linking_;
    to->linking_ = true; // a copy is a one-off: it does not ripple through the target's link group
    for (int i = 0; i < kSnapshotParams; ++i) {
        const auto id = static_cast<ParamID>(i);
        if (!linkedParam(id)) continue; // this channel's LINK SCOPE / FOCUS / EXCLUDE SIDECHAIN choose what is copied
        if (std::abs(to->value(id) - s[static_cast<std::size_t>(i)]) > 1e-12) to->edit(id, s[static_cast<std::size_t>(i)]);
    }
    to->linking_ = was;
    return true;
}

// ------------------------------------------------------------------------------------------------ INSERT
void ChannelMatrixController::rescanPlugins() {
    plugins_ = scanPlugins(extraPluginFolders(), scanReport_);
    savePluginCache(plugins_);
}

void ChannelMatrixController::requestInsert(const PluginEntry& e) {
    insertWindow_.close();
    auto* m = allocateMessage();
    if (!m) return;
    m->setMessageID(kMsgLoad);
    if (auto* a = m->getAttributes()) {
        a->setBinary("path", e.path.data(), static_cast<uint32>(e.path.size()));
        a->setBinary("uid", e.uid.data(), static_cast<uint32>(e.uid.size()));
        a->setBinary("name", e.name.data(), static_cast<uint32>(e.name.size()));
    }
    sendMessage(m);
    m->release();
    if (componentHandler) {
        FUnknownPtr<IComponentHandler2> h2(componentHandler);
        if (h2) h2->setDirty(true);
    }
}

void ChannelMatrixController::requestUnloadInsert() {
    insertWindow_.close();
    sendSimple(kMsgUnload);
    if (componentHandler) {
        FUnknownPtr<IComponentHandler2> h2(componentHandler);
        if (h2) h2->setDirty(true);
    }
}

bool ChannelMatrixController::openInsertEditor(void* ownerWindow) {
    auto h = findInsert(insertId_);
    if (!h) return false;
    if (insertWindow_.isOpen()) insertWindow_.close();
    const std::string title = "HEM ChannelMatrix CH " + std::to_string(channel_) + " INSERT - " + insertName_;
    return insertWindow_.open(*h, ownerWindow, title);
}

void ChannelMatrixController::closeInsertEditor() { insertWindow_.close(); }

void ChannelMatrixController::idle() {
    if (insertId_ == 0) return;
    if (auto h = findInsert(insertId_)) h->drainToController();
}

} // namespace hem::cmatrix
