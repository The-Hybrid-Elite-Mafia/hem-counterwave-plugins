// HEM ChannelMatrix - the INSERT slot: finds VST3 effects on this computer and runs one inside the strip.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "InsertHost.h"

#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/moduleinfo/moduleinfoparser.h"
#include "public.sdk/source/vst/utility/stringconvert.h"
#include "pluginterfaces/base/funknownimpl.h"
#include "pluginterfaces/vst/ivstpluginterfacesupport.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <sstream>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace hem::cmatrix {

namespace fs = std::filesystem;

namespace {
bool isInstrument(const std::vector<std::string>& subs) {
    for (const auto& s : subs)
        if (s.find("Instrument") != std::string::npos || s.find("Synth") != std::string::npos) return true;
    return false;
}
bool isSelf(const std::string& path) { return path.find("HEM_ChannelMatrix") != std::string::npos; }
std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// the host application object the hosted plug-in sees
class HemHostApp final : public HostApplication {
public:
    tresult PLUGIN_API getName(String128 name) override {
        return Steinberg::Vst::StringConvert::convert("HEM ChannelMatrix", name) ? kResultTrue : kInternalError;
    }
};
FUnknown* hostContext() {
    static IPtr<HemHostApp> app = owned(new HemHostApp());
    return app.get();
}
} // namespace

// ------------------------------------------------------------------------------------------------ scanning
std::vector<PluginEntry> scanPlugins(const std::vector<std::string>& extraFolders, std::string& report) {
    using VST3::Hosting::Module;
    std::vector<std::string> paths = Module::getModulePaths();
    for (const auto& folder : extraFolders) {
        std::error_code ec;
        if (folder.empty() || !fs::is_directory(folder, ec)) continue;
        for (auto it = fs::recursive_directory_iterator(folder, fs::directory_options::skip_permission_denied, ec); it != fs::recursive_directory_iterator();
             it.increment(ec)) {
            if (ec) break;
            if (lower(it->path().extension().string()) == ".vst3") {
                paths.push_back(it->path().string());
                if (it->is_directory(ec)) it.disable_recursion_pending();
            }
        }
    }
    std::set<std::string> seen;
    std::vector<PluginEntry> out;
    for (const auto& path : paths) {
        if (!seen.insert(path).second || isSelf(path)) continue;
        bool done = false;
        if (auto mi = Module::getModuleInfoPath(path)) { // read the bundle's description without loading the plug-in
            std::ifstream f(*mi, std::ios::binary);
            std::stringstream data;
            data << f.rdbuf();
            const std::string json = data.str();
            if (auto info = ModuleInfoLib::parseJson(json, nullptr)) {
                for (const auto& c : info->classes)
                    if (c.category == kVstAudioEffectClass && !isInstrument(c.subCategories))
                        out.push_back({path, c.cid, c.name, c.vendor.empty() ? info->factoryInfo.vendor : c.vendor});
                done = true;
            }
        }
        if (done) continue;
        std::string err;
        auto mod = Module::create(path, err);
        if (!mod) {
            report += fs::path(path).filename().string() + ": " + (err.empty() ? "could not be loaded" : err) + "\n";
            continue;
        }
        for (const auto& c : mod->getFactory().classInfos())
            if (c.category() == kVstAudioEffectClass && !isInstrument(c.subCategories()))
                out.push_back({path, c.ID().toString(), c.name(), c.vendor()});
    }
    std::sort(out.begin(), out.end(), [](const PluginEntry& a, const PluginEntry& b) { return lower(a.name) < lower(b.name); });
    return out;
}

std::string pluginCachePath() {
#ifdef _WIN32
    const char* base = std::getenv("APPDATA");
    fs::path p = base ? fs::path(base) : fs::temp_directory_path();
    return (p / "HEM" / "ChannelMatrix" / "plugins.txt").string();
#else
    const char* home = std::getenv("HOME");
    fs::path p = home ? fs::path(home) / ".config" : fs::temp_directory_path();
    return (p / "HEM" / "ChannelMatrix" / "plugins.txt").string();
#endif
}

bool savePluginCache(const std::vector<PluginEntry>& list) {
    std::error_code ec;
    const fs::path p = pluginCachePath();
    fs::create_directories(p.parent_path(), ec);
    std::ofstream f(p, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    for (const auto& e : list) f << e.uid << '\t' << e.name << '\t' << e.vendor << '\t' << e.path << '\n';
    return static_cast<bool>(f);
}

std::vector<PluginEntry> loadPluginCache() {
    std::vector<PluginEntry> out;
    std::ifstream f(pluginCachePath(), std::ios::binary);
    std::string line;
    while (std::getline(f, line)) {
        std::stringstream ss(line);
        PluginEntry e;
        if (std::getline(ss, e.uid, '\t') && std::getline(ss, e.name, '\t') && std::getline(ss, e.vendor, '\t') && std::getline(ss, e.path))
            out.push_back(e);
    }
    return out;
}

// ------------------------------------------------------------------------------------------------ host handler
struct HostedInsert::Handler final : public IComponentHandler {
    HostedInsert* owner;
    explicit Handler(HostedInsert* o) : owner(o) {}
    tresult PLUGIN_API queryInterface(const TUID queried, void** obj) override {
        if (FUnknownPrivate::iidEqual(queried, IComponentHandler::iid) || FUnknownPrivate::iidEqual(queried, FUnknown::iid)) {
            *obj = static_cast<IComponentHandler*>(this);
            return kResultOk;
        }
        *obj = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return 1; } // owned by the HostedInsert
    uint32 PLUGIN_API release() override { return 1; }
    tresult PLUGIN_API beginEdit(ParamID) override { return kResultOk; }
    tresult PLUGIN_API performEdit(ParamID id, ParamValue v) override {
        owner->handleEdit(id, v);
        return kResultOk;
    }
    tresult PLUGIN_API endEdit(ParamID) override { return kResultOk; }
    tresult PLUGIN_API restartComponent(int32 flags) override {
        owner->handleRestart(flags);
        return kResultOk;
    }
};

void HostedInsert::handleEdit(ParamID id, double v) {
    toAudio_.push({id, v});
    if (onEdited) onEdited();
}

void HostedInsert::handleRestart(int32 flags) {
    if (flags & (kLatencyChanged | kIoChanged)) {
        const bool was = active_;
        if (was) {
            processor_->setProcessing(false);
            component_->setActive(false);
        }
        if (was) {
            component_->setActive(true);
            processor_->setProcessing(true);
        }
        latency_.store(static_cast<int>(std::min<uint32>(processor_->getLatencySamples(), kMaxInsertLatency - 1)));
        if (onLatencyChanged) onLatencyChanged();
    }
    if (flags & kReloadComponent) { // the plug-in's state changed underneath: give the controller the processor's view
        MemoryStream st;
        if (component_->getState(&st) == kResultOk) {
            st.seek(0, IBStream::kIBSeekSet, nullptr);
            controller_->setComponentState(&st);
        }
    }
}

// ------------------------------------------------------------------------------------------------ load / unload
std::unique_ptr<HostedInsert> HostedInsert::load(const PluginEntry& entry, double sampleRate, std::string& err) {
    using VST3::Hosting::Module;
    std::unique_ptr<HostedInsert> h(new HostedInsert());
    h->entry_ = entry;
    h->module_ = Module::create(entry.path, err);
    if (!h->module_) {
        if (err.empty()) err = "could not load " + entry.path;
        return nullptr;
    }
    const auto& factory = h->module_->getFactory();
    factory.setHostContext(hostContext());
    const auto want = VST3::UID::fromString(entry.uid);
    VST3::Hosting::ClassInfo found;
    bool have = false;
    for (const auto& c : factory.classInfos()) {
        if (c.category() != kVstAudioEffectClass) continue;
        const bool match = want ? (c.ID() == *want) : (lower(c.ID().toString()) == lower(entry.uid));
        if (match || (!want && entry.uid.empty() && c.name() == entry.name)) {
            found = c;
            have = true;
            break;
        }
    }
    if (!have) {
        err = entry.name + ": the effect is no longer in " + entry.path;
        return nullptr;
    }
    h->entry_.name = found.name();
    h->component_ = factory.createInstance<IComponent>(found.ID());
    if (!h->component_ || h->component_->initialize(hostContext()) != kResultOk) {
        err = entry.name + ": the plug-in would not start";
        h->component_ = nullptr;
        return nullptr;
    }
    h->processor_ = U::cast<IAudioProcessor>(h->component_);
    if (!h->processor_ || h->processor_->canProcessSampleSize(kSample32) != kResultTrue) {
        err = entry.name + ": no 32-bit audio processing";
        return nullptr;
    }
    // controller: the component itself, or a separate class
    h->controller_ = U::cast<IEditController>(h->component_);
    if (!h->controller_) {
        TUID cid;
        if (h->component_->getControllerClassId(cid) == kResultTrue) {
            h->controller_ = factory.createInstance<IEditController>(VST3::UID(cid));
            if (h->controller_ && h->controller_->initialize(hostContext()) == kResultOk) h->separateController_ = true;
            else h->controller_ = nullptr;
        }
    }
    h->handler_ = std::make_unique<Handler>(h.get());
    if (h->controller_) {
        h->controller_->setComponentHandler(h->handler_.get());
        if (h->separateController_) {
            h->cpComponent_ = U::cast<IConnectionPoint>(h->component_);
            h->cpController_ = U::cast<IConnectionPoint>(h->controller_);
            if (h->cpComponent_ && h->cpController_) {
                h->cpComponent_->connect(h->cpController_);
                h->cpController_->connect(h->cpComponent_);
            }
        }
        MemoryStream st; // the controller starts from the processor's state
        if (h->component_->getState(&st) == kResultOk) {
            st.seek(0, IBStream::kIBSeekSet, nullptr);
            h->controller_->setComponentState(&st);
        }
    }
    if (!h->setup(sampleRate)) {
        err = entry.name + ": no stereo or mono audio input and output";
        return nullptr;
    }
    return h;
}

bool HostedInsert::setup(double sampleRate) {
    fs_ = sampleRate;
    numIn_ = std::min<int>(component_->getBusCount(kAudio, kInput), 8);
    numOut_ = std::min<int>(component_->getBusCount(kAudio, kOutput), 8);
    if (numIn_ < 1 || numOut_ < 1) return false;
    // ask for stereo main in / out (and a stereo side-chain); fall back to what the plug-in prefers
    scBus_ = -1;
    for (int b = 1; b < numIn_; ++b) {
        BusInfo bi{};
        if (component_->getBusInfo(kAudio, kInput, b, bi) == kResultOk && bi.busType == kAux) {
            scBus_ = b;
            break;
        }
    }
    std::array<SpeakerArrangement, 8> ins{}, outs{};
    for (int b = 0; b < numIn_; ++b) processor_->getBusArrangement(kInput, b, ins[static_cast<std::size_t>(b)]);
    for (int b = 0; b < numOut_; ++b) processor_->getBusArrangement(kOutput, b, outs[static_cast<std::size_t>(b)]);
    auto tryIns = ins, tryOuts = outs;
    tryIns[0] = SpeakerArr::kStereo;
    tryOuts[0] = SpeakerArr::kStereo;
    if (scBus_ > 0) tryIns[static_cast<std::size_t>(scBus_)] = SpeakerArr::kStereo;
    if (processor_->setBusArrangements(tryIns.data(), numIn_, tryOuts.data(), numOut_) != kResultTrue) {
        tryIns[0] = tryOuts[0] = SpeakerArr::kMono;
        if (processor_->setBusArrangements(tryIns.data(), numIn_, tryOuts.data(), numOut_) != kResultTrue)
            processor_->setBusArrangements(ins.data(), numIn_, outs.data(), numOut_);
    }
    for (int b = 0; b < numIn_; ++b) {
        SpeakerArrangement a = 0;
        processor_->getBusArrangement(kInput, b, a);
        inBusCh_[static_cast<std::size_t>(b)] = std::min(SpeakerArr::getChannelCount(a), kMaxCh);
    }
    for (int b = 0; b < numOut_; ++b) {
        SpeakerArrangement a = 0;
        processor_->getBusArrangement(kOutput, b, a);
        outBusCh_[static_cast<std::size_t>(b)] = std::min(SpeakerArr::getChannelCount(a), kMaxCh);
    }
    inCh_ = inBusCh_[0];
    outCh_ = outBusCh_[0];
    scCh_ = scBus_ > 0 ? inBusCh_[static_cast<std::size_t>(scBus_)] : 0;
    if (inCh_ < 1 || outCh_ < 1) return false;
    component_->activateBus(kAudio, kInput, 0, true);
    component_->activateBus(kAudio, kOutput, 0, true);
    if (scBus_ > 0) component_->activateBus(kAudio, kInput, scBus_, true);
    // buffers: one block per channel per bus (inputs then outputs)
    scratch_.assign(static_cast<std::size_t>(16 * kMaxCh * kBlock), 0.0f);
    for (int b = 0; b < 8; ++b)
        for (int c = 0; c < kMaxCh; ++c) {
            inPtr_[static_cast<std::size_t>(b)][static_cast<std::size_t>(c)] = scratch_.data() + static_cast<std::size_t>((b * kMaxCh + c) * kBlock);
            outPtr_[static_cast<std::size_t>(b)][static_cast<std::size_t>(c)] = scratch_.data() + static_cast<std::size_t>(((8 + b) * kMaxCh + c) * kBlock);
        }
    ProcessSetup ps{kRealtime, kSample32, kBlock, sampleRate};
    if (processor_->setupProcessing(ps) != kResultOk) return false;
    if (component_->setActive(true) != kResultOk) return false;
    processor_->setProcessing(true);
    active_ = true;
    latency_.store(static_cast<int>(std::min<uint32>(processor_->getLatencySamples(), kMaxInsertLatency - 1)));
    return true;
}

bool HostedInsert::setSampleRate(double sampleRate) {
    if (sampleRate == fs_ && active_) return true;
    if (active_) {
        processor_->setProcessing(false);
        component_->setActive(false);
        active_ = false;
    }
    ProcessSetup ps{kRealtime, kSample32, kBlock, sampleRate};
    if (processor_->setupProcessing(ps) != kResultOk) return false;
    fs_ = sampleRate;
    if (component_->setActive(true) != kResultOk) return false;
    processor_->setProcessing(true);
    active_ = true;
    latency_.store(static_cast<int>(std::min<uint32>(processor_->getLatencySamples(), kMaxInsertLatency - 1)));
    return true;
}

void HostedInsert::shutdown() {
    if (active_) {
        processor_->setProcessing(false);
        component_->setActive(false);
        active_ = false;
    }
    if (cpComponent_ && cpController_) {
        cpComponent_->disconnect(cpController_);
        cpController_->disconnect(cpComponent_);
    }
    cpComponent_ = cpController_ = nullptr;
    if (controller_) {
        controller_->setComponentHandler(nullptr);
        if (separateController_) controller_->terminate();
    }
    controller_ = nullptr;
    processor_ = nullptr;
    if (component_) component_->terminate();
    component_ = nullptr;
    module_ = nullptr; // unloads the library once nothing refers to it
}

HostedInsert::~HostedInsert() { shutdown(); }

// ------------------------------------------------------------------------------------------------ audio
void HostedInsert::process(double* const* io, int frames, const double* const* sc) noexcept {
    if (!active_ || frames <= 0) return;
    const int n = std::min(frames, kBlock);
    // main input: L / R (a mono plug-in gets the mid)
    for (int c = 0; c < inCh_; ++c) {
        float* d = inPtr_[0][static_cast<std::size_t>(c)];
        for (int i = 0; i < n; ++i)
            d[i] = static_cast<float>(inCh_ == 1 ? 0.5 * (io[0][i] + io[1][i]) : (c < 2 ? io[c][i] : 0.0));
    }
    for (int b = 1; b < numIn_; ++b) {
        const int ch = inBusCh_[static_cast<std::size_t>(b)];
        for (int c = 0; c < ch; ++c) {
            float* d = inPtr_[static_cast<std::size_t>(b)][static_cast<std::size_t>(c)];
            if (b == scBus_ && sc)
                for (int i = 0; i < n; ++i) d[i] = static_cast<float>(ch == 1 ? 0.5 * (sc[0][i] + sc[1][i]) : (c < 2 ? sc[c][i] : 0.0));
            else std::memset(d, 0, static_cast<std::size_t>(n) * sizeof(float));
        }
    }
    for (int b = 0; b < numIn_; ++b) {
        auto& bb = inBufs_[static_cast<std::size_t>(b)];
        bb.numChannels = inBusCh_[static_cast<std::size_t>(b)];
        bb.silenceFlags = 0;
        bb.channelBuffers32 = inPtr_[static_cast<std::size_t>(b)].data();
    }
    for (int b = 0; b < numOut_; ++b) {
        auto& bb = outBufs_[static_cast<std::size_t>(b)];
        bb.numChannels = outBusCh_[static_cast<std::size_t>(b)];
        bb.silenceFlags = 0;
        bb.channelBuffers32 = outPtr_[static_cast<std::size_t>(b)].data();
    }
    inChanges_.clearQueue();
    outChanges_.clearQueue();
    ParamMove m{};
    int moves = 0;
    while (moves < 60 && toAudio_.pop(m)) {
        int32 idx = 0;
        if (auto* q = inChanges_.addParameterData(m.id, idx)) {
            int32 pi = 0;
            q->addPoint(0, m.value, pi);
        }
        ++moves;
    }
    ProcessData d{};
    d.processMode = kRealtime;
    d.symbolicSampleSize = kSample32;
    d.numSamples = n;
    d.numInputs = numIn_;
    d.numOutputs = numOut_;
    d.inputs = inBufs_.data();
    d.outputs = outBufs_.data();
    d.inputParameterChanges = &inChanges_;
    d.outputParameterChanges = &outChanges_;
    d.processContext = ctx_;
    if (processor_->process(d) != kResultOk) return; // leave io as it was
    for (int32 i = 0; i < outChanges_.getParameterCount(); ++i) {
        IParamValueQueue* q = outChanges_.getParameterData(i);
        int32 off = 0;
        ParamValue v = 0.0;
        if (q && q->getPointCount() > 0 && q->getPoint(q->getPointCount() - 1, off, v) == kResultTrue) toUi_.push({q->getParameterId(), v});
    }
    for (int i = 0; i < n; ++i) {
        const double l = outPtr_[0][0][i], r = outCh_ > 1 ? outPtr_[0][1][i] : l;
        io[0][i] = l;
        io[1][i] = r;
    }
}

void HostedInsert::drainToController() {
    ParamMove m{};
    while (toUi_.pop(m))
        if (controller_) controller_->setParamNormalized(m.id, m.value);
}

// ------------------------------------------------------------------------------------------------ state
bool HostedInsert::getState(std::vector<char>& component, std::vector<char>& controller) {
    component.clear();
    controller.clear();
    MemoryStream a;
    if (component_->getState(&a) == kResultOk) component.assign(a.getData(), a.getData() + a.getSize());
    if (controller_ && separateController_) {
        MemoryStream b;
        if (controller_->getState(&b) == kResultOk) controller.assign(b.getData(), b.getData() + b.getSize());
    }
    return true;
}

bool HostedInsert::setState(const std::vector<char>& component, const std::vector<char>& controller) {
    bool ok = true;
    if (!component.empty()) {
        MemoryStream a;
        int32 w = 0;
        a.write(const_cast<char*>(component.data()), static_cast<int32>(component.size()), &w);
        a.seek(0, IBStream::kIBSeekSet, nullptr);
        ok = component_->setState(&a) == kResultOk;
        if (controller_) {
            a.seek(0, IBStream::kIBSeekSet, nullptr);
            controller_->setComponentState(&a);
        }
    }
    if (!controller.empty() && controller_ && separateController_) {
        MemoryStream b;
        int32 w = 0;
        b.write(const_cast<char*>(controller.data()), static_cast<int32>(controller.size()), &w);
        b.seek(0, IBStream::kIBSeekSet, nullptr);
        controller_->setState(&b);
    }
    latency_.store(static_cast<int>(std::min<uint32>(processor_->getLatencySamples(), kMaxInsertLatency - 1)));
    return ok;
}

// ------------------------------------------------------------------------------------------------ editor window
#ifdef _WIN32
struct InsertEditorWindow::Impl final : public IPlugFrame {
    HWND hwnd = nullptr;
    IPtr<IPlugView> view;
    bool resizing = false;
    tresult PLUGIN_API queryInterface(const TUID queried, void** obj) override {
        if (FUnknownPrivate::iidEqual(queried, IPlugFrame::iid) || FUnknownPrivate::iidEqual(queried, FUnknown::iid)) {
            *obj = static_cast<IPlugFrame*>(this);
            return kResultOk;
        }
        *obj = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override { return 1; }
    uint32 PLUGIN_API release() override { return 1; }
    static constexpr DWORD kStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    void fit(const ViewRect& r) {
        RECT wr{0, 0, r.getWidth(), r.getHeight()};
        DWORD style = kStyle;
        if (view && view->canResize() == kResultTrue) style |= WS_THICKFRAME | WS_MAXIMIZEBOX;
        SetWindowLongPtrW(hwnd, GWL_STYLE, static_cast<LONG_PTR>(style | WS_VISIBLE));
        AdjustWindowRectEx(&wr, style, FALSE, 0);
        SetWindowPos(hwnd, nullptr, 0, 0, wr.right - wr.left, wr.bottom - wr.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
    tresult PLUGIN_API resizeView(IPlugView* v, ViewRect* r) override {
        if (!r || !hwnd || v != view.get()) return kInvalidArgument;
        resizing = true;
        fit(*r);
        RECT cr{};
        GetClientRect(hwnd, &cr);
        ViewRect nr(0, 0, cr.right, cr.bottom);
        view->onSize(&nr);
        resizing = false;
        return kResultTrue;
    }
    void destroyView() {
        if (view) {
            view->setFrame(nullptr);
            view->removed();
            view = nullptr;
        }
    }
    static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
        auto* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(h, GWLP_USERDATA));
        switch (msg) {
        case WM_SIZE:
            if (self && self->view && !self->resizing) {
                ViewRect r(0, 0, LOWORD(lp), HIWORD(lp));
                ViewRect c = r;
                if (self->view->checkSizeConstraint(&c) == kResultTrue) self->view->onSize(&c);
            }
            return 0;
        case WM_CLOSE:
            if (self) {
                self->destroyView();
                self->hwnd = nullptr;
            }
            DestroyWindow(h);
            return 0;
        default: break;
        }
        return DefWindowProcW(h, msg, wp, lp);
    }
};

InsertEditorWindow::InsertEditorWindow() = default;
InsertEditorWindow::~InsertEditorWindow() { close(); }

bool InsertEditorWindow::open(HostedInsert& insert, void* ownerWindow, const std::string& title) {
    close();
    auto* ctl = insert.controller();
    if (!ctl) return false;
    IPtr<IPlugView> view = owned(ctl->createView(ViewType::kEditor));
    if (!view || view->isPlatformTypeSupported(kPlatformTypeHWND) != kResultTrue) return false;
    static bool registered = false;
    static const wchar_t* kClass = L"HEM_ChannelMatrix_InsertEditor";
    if (!registered) {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = &Impl::proc;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
        wc.lpszClassName = kClass;
        RegisterClassExW(&wc);
        registered = true;
    }
    impl_ = std::make_unique<Impl>();
    HWND owner = ownerWindow ? GetAncestor(static_cast<HWND>(ownerWindow), GA_ROOT) : nullptr;
    std::wstring wtitle = L"Insert";
    {
        const int len = MultiByteToWideChar(CP_UTF8, 0, title.c_str(), -1, nullptr, 0);
        if (len > 0) {
            wtitle.resize(static_cast<std::size_t>(len - 1));
            MultiByteToWideChar(CP_UTF8, 0, title.c_str(), -1, wtitle.data(), len);
        }
    }
    ViewRect r(0, 0, 600, 400);
    view->getSize(&r);
    RECT wr{0, 0, r.getWidth(), r.getHeight()};
    AdjustWindowRectEx(&wr, Impl::kStyle, FALSE, 0);
    impl_->hwnd = CreateWindowExW(0, kClass, wtitle.c_str(), Impl::kStyle, CW_USEDEFAULT, CW_USEDEFAULT, wr.right - wr.left, wr.bottom - wr.top, owner, nullptr,
                                  GetModuleHandleW(nullptr), nullptr);
    if (!impl_->hwnd) {
        impl_.reset();
        return false;
    }
    SetWindowLongPtrW(impl_->hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(impl_.get()));
    impl_->view = view;
    view->setFrame(impl_.get());
    if (view->attached(impl_->hwnd, kPlatformTypeHWND) != kResultOk) {
        impl_->view = nullptr;
        DestroyWindow(impl_->hwnd);
        impl_.reset();
        return false;
    }
    impl_->fit(r);
    ShowWindow(impl_->hwnd, SW_SHOW);
    return true;
}

void InsertEditorWindow::close() {
    if (!impl_) return;
    impl_->destroyView();
    if (impl_->hwnd) {
        SetWindowLongPtrW(impl_->hwnd, GWLP_USERDATA, 0);
        DestroyWindow(impl_->hwnd);
        impl_->hwnd = nullptr;
    }
    impl_.reset();
}

bool InsertEditorWindow::isOpen() const noexcept { return impl_ && impl_->hwnd; }
#else
struct InsertEditorWindow::Impl {};
InsertEditorWindow::InsertEditorWindow() = default;
InsertEditorWindow::~InsertEditorWindow() = default;
bool InsertEditorWindow::open(HostedInsert&, void*, const std::string&) { return false; }
void InsertEditorWindow::close() { impl_.reset(); }
bool InsertEditorWindow::isOpen() const noexcept { return false; }
#endif

} // namespace hem::cmatrix
