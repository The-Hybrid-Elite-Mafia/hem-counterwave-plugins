// HEM StackLock - engine: capture against the song position, worker analysis / alignment / render, playback,
// linked instances (track list, REF per group, SOLO, CAPTURE ALL, GLOBAL LINK), region, export.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#include "StackLockEngine.h"

#include "RackWav.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>

namespace hem::stacklock {
namespace {
double nowSec() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}
int globalIndex(int p) {
    for (int g = 0; g < kNumGlobal; ++g)
        if (kGlobalParams[g] == p) return g;
    return -1;
}
// parameters that change what the aligned render sounds like
bool affectsRender(int p) {
    switch (p) {
    case kTimeOn: case kTimeLock: case kPitchOn: case kPitchLock: case kResolution: case kStereo: case kTimeMode: case kPitchMode:
    case kTranspose: case kFormant: case kFine: case kNoise: case kRegA: case kRegB: case kRegTime: case kRegPitch: case kRegTimeMode:
    case kRegTranspose: case kRegFormant: case kRegFine: case kRegBypass: case kSkipRef: case kRef: case kRefGroup:
        return true;
    default: return false;
    }
}
void mix(uint64_t& h, double v) {
    uint64_t b;
    std::memcpy(&b, &v, sizeof b);
    for (int i = 0; i < 8; ++i) {
        h ^= (b >> (8 * i)) & 0xFF;
        h *= 1099511628211ULL;
    }
}
} // namespace

StackLockEngine::StackLockEngine() {
    slot_ = Registry::get().claim(this);
    seenCapAll_ = Registry::get().captureAll.load();
}

StackLockEngine::~StackLockEngine() {
    stopWorker();
    owned_.clear();
    cur_.store(nullptr);
    freeChunks();
    if (slot_ >= 0) Registry::get().release(slot_, this);
}

void StackLockEngine::freeChunks() {
    if (!chunks_) return;
    for (int i = 0; i < maxChunks_; ++i)
        for (int c = 0; c < 2; ++c) delete[] chunks_[static_cast<std::size_t>(i)][static_cast<std::size_t>(c)].exchange(nullptr);
}

void StackLockEngine::startWorker() {
    if (th_.joinable()) return;
    quit_.store(false);
    th_ = std::thread([this] { work(); });
}

void StackLockEngine::stopWorker() {
    quit_.store(true);
    cancel_.store(true);
    if (th_.joinable()) th_.join();
    cancel_.store(false);
}

void StackLockEngine::prepare(double fs, int maxBlock, int /*channels*/) {
    stopWorker();
    maxBlock_ = maxBlock;
    const bool newRate = !chunks_ || fs != fs_;
    fs_ = fs;
    if (newRate) {
        // a new sample rate makes an old capture meaningless: start clean
        freeChunks();
        chunkLen_ = std::max(1024, static_cast<int>(std::lround(fs)));
        maxChunks_ = kMaxSeconds;
        chunks_ = std::make_unique<std::array<std::atomic<float*>, 2>[]>(static_cast<std::size_t>(maxChunks_));
        for (int i = 0; i < 2; ++i)
            for (int c = 0; c < 2; ++c) chunks_[static_cast<std::size_t>(i)][static_cast<std::size_t>(c)].store(new float[static_cast<std::size_t>(chunkLen_)]());
        state_.store(kCapNone);
        originSet_.store(false);
        head_.store(0);
        myCap_.reset();
        cur_.store(nullptr);
        owned_.clear();
        renderedKey_ = seenKey_ = 0;
        if (slot_ >= 0) {
            auto& S = Registry::get().slots[static_cast<std::size_t>(slot_)];
            S.capture.store(nullptr);
            S.render.store(nullptr);
        }
    }
    blendK_ = hem::dsp::coefFor(5.0, fs) * 3.0;
    gainK_ = hem::dsp::coefFor(10.0, fs);
    reset();
    startWorker();
    ++gen_;
}

void StackLockEngine::reset() {
    blend_ = 0.0;
    usingRender_ = false;
    const bool mute = on(kMute) || (Registry::get().anySolo() && !on(kSolo));
    gain_ = mute || P(kLvl) <= -60.0 + 1e-9 ? 0.0 : std::pow(10.0, P(kLvl) / 20.0);
    outPk_[0] = outPk_[1] = 0.0;
}

void StackLockEngine::push(int i, double v) {
    p_[static_cast<std::size_t>(i)] = v;
    pa_[static_cast<std::size_t>(i)].store(v);
    if (qn_ < static_cast<int>(q_.size())) q_[static_cast<std::size_t>(qn_++)] = {i, v};
    ++gen_;
}

bool StackLockEngine::outputParam(int& index, double& plain) {
    if (qr_ >= qn_) {
        qn_ = qr_ = 0;
        return false;
    }
    index = q_[static_cast<std::size_t>(qr_)].first;
    plain = q_[static_cast<std::size_t>(qr_)].second;
    ++qr_;
    return true;
}

void StackLockEngine::setParam(int i, double v) {
    if (i < 0 || i >= kNumParams) return;
    const double old = p_[static_cast<std::size_t>(i)];
    p_[static_cast<std::size_t>(i)] = v;
    pa_[static_cast<std::size_t>(i)].store(v);
    auto& R = Registry::get();
    if (slot_ >= 0) {
        auto& S = R.slots[static_cast<std::size_t>(slot_)];
        if (i == kRef && v > 0.5 && old <= 0.5) S.refStamp.store(R.stamp());
        if (i == kSolo && v > 0.5 && old <= 0.5) S.soloStamp.store(R.stamp());
    }
    if (i == kLink && v > 0.5 && old <= 0.5) linkInit_ = false;
    // GLOBAL LINK: a change made here goes to every linked track
    const int g = globalIndex(i);
    if (g >= 0 && linkInit_ && on(kLink) && R.linkVal[static_cast<std::size_t>(g)].load() != v) {
        R.linkVal[static_cast<std::size_t>(g)].store(v);
        const uint64_t s = R.stamp();
        R.linkStamp.store(s);
        seenLink_ = s;
    }
    if (affectsRender(i) && v != old) cancel_.store(true);
    ++gen_;
}

void StackLockEngine::setHostTransport(double projectSamples, bool playing) {
    pos_ = projectSamples;
    playing_ = playing;
    transportSeen_ = true;
}

void StackLockEngine::sync() {
    if (slot_ < 0) return;
    auto& R = Registry::get();
    auto& S = R.slots[static_cast<std::size_t>(slot_)];
    float v;
    if (S.reqRef.take(v)) { if ((v > 0.5f) != on(kRef)) { setParam(kRef, v); push(kRef, v); } }
    if (S.reqCap.take(v)) push(kCap, v);
    if (S.reqSolo.take(v)) { if ((v > 0.5f) != on(kSolo)) { setParam(kSolo, v); push(kSolo, v); } }
    if (S.reqMute.take(v)) push(kMute, v);
    if (S.reqLvl.take(v)) push(kLvl, v);
    S.name.store(I(kName));
    S.group.store(I(kRefGroup));
    S.ref.store(on(kRef));
    S.cap.store(on(kCap));
    S.solo.store(on(kSolo));
    S.mute.store(on(kMute));
    S.lvl.store(static_cast<float>(P(kLvl)));
    S.state.store(state_.load());
    S.rendering.store(busy_.load());
    // REF is one per group: the newest claim wins, older ones switch off
    if (on(kRef)) {
        const int best = R.refOf(I(kRefGroup));
        if (best >= 0 && best != slot_) push(kRef, 0.0);
    }
    // EXCLUSIVE solo: the newest solo wins
    if (on(kSolo) && I(kSoloMode) == kSoloExclusive) {
        const uint64_t mine = S.soloStamp.load();
        for (int i = 0; i < Registry::kSlots; ++i) {
            const auto& o = R.slots[static_cast<std::size_t>(i)];
            if (i != slot_ && o.active() && o.solo.load() && o.soloStamp.load() > mine) {
                push(kSolo, 0.0);
                break;
            }
        }
    }
    // CAPTURE ALL pressed on any track
    const uint64_t ca = R.captureAll.load();
    if (ca != seenCapAll_) {
        seenCapAll_ = ca;
        if (!on(kCap)) push(kCap, 1.0);
    }
    // GLOBAL LINK
    if (on(kLink)) {
        const uint64_t ls = R.linkStamp.load();
        if (!linkInit_) {
            linkInit_ = true;
            if (ls == 0) {
                for (int g = 0; g < kNumGlobal; ++g) R.linkVal[static_cast<std::size_t>(g)].store(P(kGlobalParams[g]));
                const uint64_t s = R.stamp();
                R.linkStamp.store(s);
                seenLink_ = s;
            } else {
                seenLink_ = ls - 1;   // adopt below
            }
        }
        const uint64_t now = R.linkStamp.load();
        if (now != seenLink_) {
            seenLink_ = now;
            for (int g = 0; g < kNumGlobal; ++g) {
                const double x = R.linkVal[static_cast<std::size_t>(g)].load();
                if (P(kGlobalParams[g]) != x) {
                    if (affectsRender(kGlobalParams[g])) cancel_.store(true);
                    push(kGlobalParams[g], x);
                }
            }
        }
    }
    // LINK TO PLAYHEAD: the region = the phrase under the playhead
    if (on(kRegLinkPlay)) {
        const int n = mkN_.load(std::memory_order_acquire);
        const double t = pos_ / fs_;
        for (int i = 0; i + 1 < n; i += 2) {
            const double a = mk_[static_cast<std::size_t>(i)].load(std::memory_order_relaxed), b = mk_[static_cast<std::size_t>(i) + 1].load(std::memory_order_relaxed);
            if (t >= a && t < b) {
                if (std::fabs(a - P(kRegA)) > 1e-3 || std::fabs(b - P(kRegB)) > 1e-3) {
                    push(kRegA, a);
                    push(kRegB, b);
                    cancel_.store(true);
                }
                break;
            }
        }
    }
}

void StackLockEngine::action(int id) {
    auto& R = Registry::get();
    switch (id) {
    case kActCaptureAll: R.captureAll.store(R.stamp()); break;
    case kActSplit: {
        // first press marks the region start at the playhead, the second its end
        const double t = std::max(0.0, pos_ / fs_);
        if (splitStage_ == 0) {
            push(kRegA, t);
            push(kRegB, t);
            splitStage_ = 1;
        } else {
            const double a = P(kRegA);
            push(kRegA, std::min(a, t));
            push(kRegB, std::max(a, t));
            splitStage_ = 0;
        }
        cancel_.store(true);
        break;
    }
    case kActExport: reqExport_.store(1); break;
    case kActClearCapture:
        if (on(kCap)) push(kCap, 0.0);
        reqClear_.store(1);
        break;
    case kActClearCache: reqCache_.store(1); break;
    default: break;
    }
    ++gen_;
}

void StackLockEngine::process(const float* const* in, float* const* out, int channels, int frames, const float* const*, int) {
    const int nch = std::clamp(channels, 1, 2);
    sync();
    auto& R = Registry::get();
    const bool bypass = on(kBypass);
    // ---------------------------------------------------------------- capture
    const bool capOn = on(kCap) && !bypass;
    int st = state_.load(std::memory_order_acquire);
    if (st == kCapRecording && (!capOn || !playing_)) {
        state_.store(kCapAnalysing, std::memory_order_release);
        st = kCapAnalysing;
        ++gen_;
    } else if (capOn && playing_ && (st == kCapNone || st == kCapReady)) {
        if (!originSet_.load()) {
            origin_.store(static_cast<int64_t>(std::llround(pos_)));
            capChans_.store(I(kStereo) == kSum || nch == 1 ? 1 : 2);
            originSet_.store(true);
        }
        if (state_.compare_exchange_strong(st, kCapRecording)) st = kCapRecording;
        ++gen_;
    }
    if (st == kCapRecording) {
        const int64_t i0 = static_cast<int64_t>(std::llround(pos_)) - origin_.load(std::memory_order_relaxed);
        const int cc = capChans_.load(std::memory_order_relaxed);
        const int64_t maxLen = static_cast<int64_t>(maxChunks_) * chunkLen_;
        int64_t head = head_.load(std::memory_order_relaxed);
        for (int n = 0; n < frames; ++n) {
            const int64_t idx = i0 + n;
            if (idx < 0) continue;
            if (idx >= maxLen) { full_.store(1, std::memory_order_relaxed); break; }
            const auto ck = static_cast<std::size_t>(idx / chunkLen_);
            const auto off = static_cast<std::size_t>(idx % chunkLen_);
            float* d0 = chunks_[ck][0].load(std::memory_order_acquire);
            float* d1 = cc == 2 ? chunks_[ck][1].load(std::memory_order_acquire) : nullptr;
            if (!d0 || (cc == 2 && !d1)) { missed_.fetch_add(1, std::memory_order_relaxed); continue; }
            const float l = in[0][n], r = in[nch > 1 ? 1 : 0][n];
            if (cc == 1) d0[off] = nch > 1 ? 0.5f * (l + r) : l;
            else {
                d0[off] = l;
                d1[off] = r;
            }
            head = std::max(head, idx + 1);
        }
        head_.store(head, std::memory_order_release);
    }
    // ---------------------------------------------------------------- playback
    Render* rd = cur_.load();
    for (;;) {
        hazard_.store(rd);
        Render* again = cur_.load();
        if (again == rd) break;
        rd = again;
    }
    const bool canUse = rd && !bypass && !on(kRef) && st != kCapRecording && playing_;
    const bool soloMute = R.anySolo() && !on(kSolo);
    const double gT = (on(kMute) || soloMute || P(kLvl) <= -60.0 + 1e-9) ? 0.0 : std::pow(10.0, P(kLvl) / 20.0);
    const int64_t p0 = static_cast<int64_t>(std::llround(pos_));
    bool used = false;
    for (int n = 0; n < frames; ++n) {
        const float xl = in[0][n], xr = in[nch > 1 ? 1 : 0][n];
        if (bypass) {
            out[0][n] = xl;
            if (nch > 1) out[1][n] = xr;
            continue;
        }
        double yl = xl, yr = xr;
        int64_t idx = -1;
        if (canUse) {
            idx = p0 + n - rd->origin;
            if (idx >= rd->len) idx = -1;
        }
        const double tgt = idx >= 0 ? 1.0 : 0.0;
        if (blend_ != tgt) {
            blend_ += (tgt - blend_) * blendK_;
            if (std::fabs(tgt - blend_) < 1e-4) blend_ = tgt;
        }
        if (blend_ > 0.0 && rd) {
            double rl = 0.0, rr = 0.0;
            const int64_t k = idx >= 0 ? idx : -1;
            if (k >= 0) {
                rl = rd->a[0][static_cast<std::size_t>(k)];
                rr = rd->chans == 2 ? rd->a[1][static_cast<std::size_t>(k)] : rl;
            }
            yl += blend_ * (rl - yl);
            yr += blend_ * (rr - yr);
            used = true;
        }
        if (gain_ != gT) {
            gain_ += (gT - gain_) * gainK_;
            if (std::fabs(gT - gain_) < 1e-6) gain_ = gT;
        }
        yl *= gain_;
        yr *= gain_;
        out[0][n] = static_cast<float>(yl);
        if (nch > 1) out[1][n] = static_cast<float>(yr);
        outPk_[0] = std::max(outPk_[0], std::fabs(yl));
        outPk_[1] = std::max(outPk_[1], std::fabs(yr));
    }
    hazard_.store(nullptr);
    usingRender_ = used;
    if (playing_) pos_ += frames;
    playSec_.store(pos_ / fs_);
    if (slot_ >= 0)
        R.slots[static_cast<std::size_t>(slot_)].meter.store(static_cast<float>(20.0 * std::log10(std::max({outPk_[0], outPk_[1], 1e-6}))));
}

void StackLockEngine::publish(hem::rack::Telemetry& t) {
    t.set(kTSlot, static_cast<float>(slot_));
    t.set(kTState, static_cast<float>(state_.load()));
    t.set(kTPlaySec, static_cast<float>(pos_ / fs_));
    t.set(kTPlaying, playing_ ? 1.0f : 0.0f);
    t.set(kTMissed, static_cast<float>(missed_.load()));
    t.set(kTProgress, progress_.load());
    t.set(kTBusy, static_cast<float>(busy_.load()));
    t.set(kTExportOk, static_cast<float>(exportOk_.load()));
    t.set(kTExportFail, static_cast<float>(exportFail_.load()));
    t.set(kTOutL, static_cast<float>(20.0 * std::log10(std::max(outPk_[0], 1e-6))));
    t.set(kTOutR, static_cast<float>(20.0 * std::log10(std::max(outPk_[1], 1e-6))));
    outPk_[0] = outPk_[1] = 0.0;
    t.set(kTRefSlot, static_cast<float>(refSlotUsed_.load()));
    int w = warn_.load();
    if (missed_.load() > 0) w |= kWarnDropouts;
    if (full_.load()) w |= kWarnFull;
    if (!transportSeen_) w |= kWarnNoTransport;
    t.set(kTWarn, static_cast<float>(w));
    t.set(kTInterval, static_cast<float>(interval_.load()));
    t.set(kTShiftMs, static_cast<float>(shiftMs_.load()));
    t.set(kTCorrCents, static_cast<float>(corrCents_.load()));
    t.set(kTUsingRender, usingRender_ ? 1.0f : 0.0f);
    const double o = static_cast<double>(origin_.load()) / fs_;
    t.set(kTCapStart, originSet_.load() ? static_cast<float>(o) : -1.0f);
    t.set(kTCapEnd, originSet_.load() ? static_cast<float>(o + static_cast<double>(head_.load()) / fs_) : -1.0f);
}

std::shared_ptr<const Render> StackLockEngine::render() const {
    if (slot_ < 0) return nullptr;
    return Registry::get().slots[static_cast<std::size_t>(slot_)].render.load();
}

std::string StackLockEngine::lastExport() const {
    auto p = exportPath_.load();
    return p ? *p : std::string();
}

// ==================================================================== worker
Settings StackLockEngine::settingsNow() const {
    const auto A = [&](int k) { return pa_[static_cast<std::size_t>(k)].load(); };
    const auto B = [&](int k) { return A(k) > 0.5; };
    const auto N = [&](int k) { return static_cast<int>(std::lround(A(k))); };
    Settings s;
    s.timeOn = B(kTimeOn);
    s.pitchOn = B(kPitchOn);
    s.skipRef = B(kSkipRef);
    s.regBypass = B(kRegBypass);
    s.timeLock = A(kTimeLock);
    s.pitchLock = A(kPitchLock);
    s.res = N(kResolution);
    s.stereo = N(kStereo);
    s.timeMode = N(kTimeMode);
    s.pitchMode = N(kPitchMode);
    s.noise = N(kNoise);
    s.transpose = A(kTranspose);
    s.formant = A(kFormant);
    s.fine = A(kFine);
    s.regA = A(kRegA);
    s.regB = A(kRegB);
    s.regTime = A(kRegTime);
    s.regPitch = A(kRegPitch);
    s.regTimeMode = N(kRegTimeMode);
    s.regTranspose = A(kRegTranspose);
    s.regFormant = A(kRegFormant);
    s.regFine = A(kRegFine);
    return s;
}

void StackLockEngine::work() {
    while (!quit_.load()) {
        const uint64_t g = gen_.load();
        bool pending = false;
        ensureChunks();
        if (reqClear_.load()) {
            if (state_.load() == kCapRecording) pending = true;
            else {
                reqClear_.store(0);
                doClear();
            }
        }
        if (state_.load() == kCapAnalysing) doAnalyse();
        if (state_.load() == kCapRecording) pending = true;
        if (reqCache_.exchange(0)) {
            // CLEAR CACHE: forget the analysis and every render, then work them out again from the captured audio
            publishRender(nullptr);
            renderedKey_ = seenKey_ = 0;
            int e = kCapReady;
            if (state_.compare_exchange_strong(e, kCapAnalysing)) doAnalyse();
        }
        // the region under the playhead first: it should follow playback without waiting for a render
        linkPlayhead();
        maybeRender();
        if (cancel_.load() && busy_.load() == 0) cancel_.store(false);
        if (seenKey_ != renderedKey_ && myCap_ && pa_[kRef].load() <= 0.5) pending = true;
        if (reqExport_.exchange(0)) doExport();
        seenGen_.store(g);
        upToDate_.store(!pending && gen_.load() == g);
        // while recording, keep the capture memory well ahead of the write position
        std::this_thread::sleep_for(std::chrono::microseconds(state_.load() == kCapRecording || pa_[kCap].load() > 0.5 ? 500 : 3000));
    }
}

void StackLockEngine::ensureChunks() {
    if (!chunks_) return;
    const bool want = pa_[kCap].load() > 0.5 || state_.load() == kCapRecording;
    if (!want) return;
    const bool two = capChans_.load() == 2 || static_cast<int>(std::lround(pa_[kStereo].load())) != kSum;
    // seconds of capture memory kept ready ahead of the write position (a fast offline pass still fits)
    constexpr int64_t kAhead = 12;
    const auto alloc = [&](int64_t c0, int64_t c1) {
        for (int64_t c = std::max<int64_t>(0, c0); c <= std::min<int64_t>(maxChunks_ - 1, c1); ++c)
            for (int ch = 0; ch < (two ? 2 : 1); ++ch) {
                auto& slot = chunks_[static_cast<std::size_t>(c)][static_cast<std::size_t>(ch)];
                if (!slot.load()) slot.store(new float[static_cast<std::size_t>(chunkLen_)](), std::memory_order_release);
            }
    };
    alloc(0, 1);
    if (originSet_.load()) {
        const int64_t at = static_cast<int64_t>(playSec_.load() * fs_) - origin_.load();
        alloc(at / chunkLen_ - 1, at / chunkLen_ + kAhead);
        const int64_t h = head_.load();
        alloc(h / chunkLen_, h / chunkLen_ + kAhead);
    }
}

void StackLockEngine::doAnalyse() {
    const int64_t len = head_.load(std::memory_order_acquire);
    const int cc = capChans_.load();
    std::array<std::vector<float>, 2> a;
    for (int c = 0; c < cc; ++c) {
        a[static_cast<std::size_t>(c)].assign(static_cast<std::size_t>(len), 0.0f);
        for (int64_t i = 0; i < len; i += chunkLen_) {
            const float* d = chunks_[static_cast<std::size_t>(i / chunkLen_)][static_cast<std::size_t>(c)].load(std::memory_order_acquire);
            if (!d) continue;
            const int64_t n = std::min<int64_t>(chunkLen_, len - i);
            std::copy(d, d + n, a[static_cast<std::size_t>(c)].begin() + i);
        }
    }
    busy_.store(1);
    auto cap = analyse(fs_, origin_.load(), cc, std::move(a), ++capVersion_);
    busy_.store(0);
    myCap_ = cap;
    if (slot_ >= 0) Registry::get().slots[static_cast<std::size_t>(slot_)].capture.store(cap);
    int e = kCapAnalysing;
    state_.compare_exchange_strong(e, kCapReady);
    renderedKey_ = 0;
}

void StackLockEngine::doClear() {
    int s = state_.load();
    if (s == kCapRecording || !state_.compare_exchange_strong(s, kCapClearing)) {
        reqClear_.store(1);
        return;
    }
    for (int i = 0; i < maxChunks_; ++i)
        for (int c = 0; c < 2; ++c) {
            auto& slot = chunks_[static_cast<std::size_t>(i)][static_cast<std::size_t>(c)];
            if (i < 2) {
                if (float* d = slot.load()) std::fill(d, d + chunkLen_, 0.0f);
            } else {
                delete[] slot.exchange(nullptr);
            }
        }
    head_.store(0);
    originSet_.store(false);
    missed_.store(0);
    full_.store(0);
    myCap_.reset();
    if (slot_ >= 0) Registry::get().slots[static_cast<std::size_t>(slot_)].capture.store(nullptr);
    publishRender(nullptr);
    renderedKey_ = seenKey_ = 0;
    shiftMs_.store(0.0);
    corrCents_.store(0.0);
    interval_.store(0);
    state_.store(kCapNone);
}

void StackLockEngine::publishRender(std::shared_ptr<Render> r) {
    Render* old = cur_.load();
    cur_.store(r.get());
    if (old && old != r.get()) {
        // the audio thread may still be inside a block with the old one
        while (hazard_.load() == old) std::this_thread::sleep_for(std::chrono::microseconds(200));
        owned_.erase(std::remove_if(owned_.begin(), owned_.end(), [&](const std::shared_ptr<Render>& x) { return x.get() == old; }), owned_.end());
    }
    if (r) owned_.push_back(r);
    if (slot_ >= 0) Registry::get().slots[static_cast<std::size_t>(slot_)].render.store(r);
}

void StackLockEngine::maybeRender() {
    auto& R = Registry::get();
    const bool isRef = pa_[kRef].load() > 0.5;
    const int group = static_cast<int>(std::lround(pa_[kRefGroup].load()));
    const int rs = isRef ? -1 : R.refOf(group, slot_);
    std::shared_ptr<const Capture> refCap = rs >= 0 ? R.slots[static_cast<std::size_t>(rs)].capture.load() : nullptr;
    int w = 0;
    if (!isRef && rs < 0) w |= kWarnNoRef;
    if (rs >= 0 && !refCap) w |= kWarnRefNoCapture;
    warn_.store(w);
    refSlotUsed_.store(rs);
    if (!myCap_ || isRef) {
        if (cur_.load()) publishRender(nullptr);
        renderedKey_ = seenKey_ = 0;
        return;
    }
    const Settings s = settingsNow();
    uint64_t key = 1469598103934665603ULL;
    for (double v : {s.timeLock, s.pitchLock, s.transpose, s.formant, s.fine, s.regA, s.regB, s.regTime, s.regPitch, s.regTranspose,
                     s.regFormant, s.regFine})
        mix(key, v);
    for (int v : {static_cast<int>(s.timeOn), static_cast<int>(s.pitchOn), static_cast<int>(s.skipRef), static_cast<int>(s.regBypass), s.res, s.stereo,
                  s.timeMode, s.pitchMode, s.noise, s.regTimeMode, rs})
        mix(key, static_cast<double>(v));
    mix(key, static_cast<double>(myCap_->version));
    mix(key, refCap ? static_cast<double>(refCap->version) + 0.5 : -1.0);
    mix(key, static_cast<double>(reinterpret_cast<uintptr_t>(refCap.get()) & 0xFFFFFFFF));
    const double now = nowSec();
    if (key != seenKey_) {
        seenKey_ = key;
        keySince_ = now;
        return;
    }
    if (key == renderedKey_ || now - keySince_ < 0.06) return;
    cancel_.store(false);
    busy_.store(1);
    progress_.store(0.0f);
    const Plan pl = plan(*myCap_, refCap.get(), s);
    auto r = hem::stacklock::render(*myCap_, pl, s.stereo, &cancel_, &progress_);
    busy_.store(0);
    if (!r) {
        seenKey_ = 0;   // look again next round
        return;
    }
    publishRender(r);
    renderedKey_ = key;
    interval_.store(pl.interval);
    shiftMs_.store(pl.meanShiftMs);
    corrCents_.store(pl.meanCorrCents);
}

void StackLockEngine::linkPlayhead() {
    // hand the phrase markers to the audio thread (the reference's when there is one: the part everybody sings to)
    std::shared_ptr<const Capture> src;
    const int rs = refSlotUsed_.load();
    if (rs >= 0) src = Registry::get().slots[static_cast<std::size_t>(rs)].capture.load();
    if (!src) src = myCap_;
    if (src == markerSrc_) return;
    markerSrc_ = src;
    mkN_.store(0, std::memory_order_release);
    const int n = src ? static_cast<int>(std::min<std::size_t>(src->markers.size(), kMaxMarkers)) & ~1 : 0;
    for (int i = 0; i < n; ++i) mk_[static_cast<std::size_t>(i)].store(src->markers[static_cast<std::size_t>(i)], std::memory_order_relaxed);
    mkN_.store(n, std::memory_order_release);
}

void StackLockEngine::doExport() {
    std::shared_ptr<const Render> r = render();
    std::shared_ptr<const Capture> c = myCap_;
    if (!r && !c) {
        exportFail_.fetch_add(1);
        return;
    }
    const char* home = std::getenv(
#ifdef _WIN32
        "USERPROFILE"
#else
        "HOME"
#endif
    );
    std::filesystem::path dir = home ? std::filesystem::path(home) / "Documents" / "HEM StackLock" : std::filesystem::temp_directory_path() / "HEM StackLock";
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    const int nm = std::clamp(static_cast<int>(std::lround(pa_[kName].load())), 0, kNumNames - 1);
    const double start = static_cast<double>(r ? r->origin : c->origin) / fs_;
    char buf[160];
    std::snprintf(buf, sizeof buf, "%s - %s - starts %.3f s.wav", trackNames()[static_cast<std::size_t>(nm)].c_str(), r ? "aligned" : "capture", start);
    const auto& A = r ? r->a : c->a;
    const int ch = r ? r->chans : c->chans;
    const std::string path = (dir / buf).string();
    std::string err;
    if (hem::rack::writeWav24(path, A[0], ch == 2 ? A[1] : A[0], fs_, err)) {
        exportPath_.store(std::make_shared<const std::string>(path));
        exportOk_.fetch_add(1);
    } else {
        exportFail_.fetch_add(1);
    }
}

} // namespace hem::stacklock
