// HEM Elite Rack - faceplate toolkit (VSTGUI). Every rack plugin is drawn on the same blank crown frame
// (art/rack: Steve's template with the glass taken out) with these live 3D controls on top.
// All coordinates are frame pixels (the frame is 1676 wide); the editor zooms the whole plate to fit.
// Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#pragma once

#include "RackPlugin.h"

#include "vstgui/lib/cbitmap.h"
#include "vstgui/lib/ccolor.h"
#include "vstgui/lib/cdrawcontext.h"
#include "vstgui/lib/cfont.h"
#include "vstgui/lib/cview.h"
#include "vstgui/lib/cviewcontainer.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace hem::rack {

inline constexpr double kFrameW = 1676.0;
inline constexpr double kFrameH = 939.0;     // the template's own height; taller plates stretch the side bars
inline constexpr double kPlateX0 = 100.0, kPlateX1 = 1578.0, kPlateY0 = 100.0;
inline double plateY1(double frameH) { return frameH - 105.0; }

namespace col {
inline const VSTGUI::CColor obsidian{11, 13, 16, 255};
inline const VSTGUI::CColor gunmetal{22, 26, 32, 255};
inline const VSTGUI::CColor titanium{42, 48, 60, 255};
inline const VSTGUI::CColor cyan{0, 240, 255, 255};
inline const VSTGUI::CColor amber{255, 140, 0, 255};
inline const VSTGUI::CColor gold{255, 196, 64, 255};
inline const VSTGUI::CColor label{200, 206, 214, 255};
inline const VSTGUI::CColor dim{120, 128, 140, 255};
inline const VSTGUI::CColor red{255, 56, 48, 255};
inline const VSTGUI::CColor green{60, 230, 120, 255};
inline VSTGUI::CColor alpha(const VSTGUI::CColor& c, int a) { return VSTGUI::CColor(c.red, c.green, c.blue, static_cast<uint8_t>(a)); }
} // namespace col

VSTGUI::SharedPointer<VSTGUI::CFontDesc> rackFont(double size, bool bold = true);
void glowText(VSTGUI::CDrawContext* ctx, const VSTGUI::CRect& r, const std::string& text, double size, const VSTGUI::CColor& c,
              VSTGUI::CHoriTxtAlign align = VSTGUI::kCenterText, bool bold = true);
void plainText(VSTGUI::CDrawContext* ctx, const VSTGUI::CRect& r, const std::string& text, double size, const VSTGUI::CColor& c,
               VSTGUI::CHoriTxtAlign align = VSTGUI::kCenterText, bool bold = true);
void recess(VSTGUI::CDrawContext* ctx, const VSTGUI::CRect& r, double radius, bool lit = false, const VSTGUI::CColor& litCol = col::cyan);

// Skin art: Steve's HEM Elite Rack component library, cut into parts by tools/rack/cut_library.py and shipped in each
// bundle's Resources. Every view falls back to its vector drawing when a part is missing.
class UiContext;
namespace skin {
inline bool ok(const VSTGUI::CBitmap* b) { return b && b->getWidth() > 2 && b->getHeight() > 2; }
// the whole bitmap scaled into dst
void draw(VSTGUI::CDrawContext* c, VSTGUI::CBitmap* b, const VSTGUI::CRect& dst, float alpha = 1.0f);
// a part of the bitmap (src, in bitmap pixels) scaled into dst
void drawPart(VSTGUI::CDrawContext* c, VSTGUI::CBitmap* b, const VSTGUI::CRect& src, const VSTGUI::CRect& dst, float alpha = 1.0f);
// nine-slice: corners keep their shape (scaled by cornerScale), edges and centre stretch; inset in bitmap pixels
void drawNine(VSTGUI::CDrawContext* c, VSTGUI::CBitmap* b, const VSTGUI::CRect& dst, double inset, double cornerScale, float alpha = 1.0f);
// the whole bitmap scaled into dst and rotated by deg (clockwise) around dst's centre
void drawRotated(VSTGUI::CDrawContext* c, VSTGUI::CBitmap* b, const VSTGUI::CRect& dst, double deg);
// a round status LED (rendered lens in the nearest of red / amber / green / cyan), r = the bezel's box
void led(VSTGUI::CDrawContext* c, UiContext& u, const VSTGUI::CRect& r, const VSTGUI::CColor& on, bool lit);
} // namespace skin

// What the faceplate needs from its host (the real editor, or the offscreen screenshot tool).
class UiContext {
public:
    virtual ~UiContext() = default;
    virtual const PluginInfo& info() const = 0;
    virtual double norm(int p) const = 0;
    virtual float tele(int slot) const = 0;
    virtual void beginEdit(int p) = 0;
    virtual void performEdit(int p, double norm) = 0;
    virtual void endEdit(int p) = 0;
    virtual void action(int id) = 0;
    double plain(int p) const { return info().params[static_cast<std::size_t>(p)].toPlain(norm(p)); }
    std::string text(int p) const { return info().params[static_cast<std::size_t>(p)].format(plain(p)); }
    void set(int p, double n) { beginEdit(p); performEdit(p, n); endEdit(p); }
    void setPlain(int p, double v) { set(p, info().params[static_cast<std::size_t>(p)].toNorm(v)); }
    // Factory presets. The "Custom" entry (if a plugin lists one) brings back what the user had before trying presets.
    void applyPreset(int i);
    void userEdited() { if (!applying_) lastPreset = -1; }
    // a plugin's reaction to the user moving a control on the faceplate (not presets / undo / A-B / reset): e.g. a
    // linked control that follows. Called after the edit with the control's previous plain value.
    std::function<void(UiContext&, int p, double oldPlain)> onUserEdit;
    void afterEdit(int p, double oldPlain) {
        if (!onUserEdit || applying_ || restoring_ || inHook_) return;
        inHook_ = true;
        onUserEdit(*this, p, oldPlain);
        inHook_ = false;
    }
    int lastPreset = -1;

    // ---- studio bar (the bottom bar of the Elite Rack plates)
    // every control back to its default
    void resetAll();
    // A/B compare: two complete settings; the first press copies A into B
    void abToggle();
    int abSide = 0;
    // user preset files: "HEMPRESET 1", the plugin name, then one "index<TAB>value<TAB>name" line per control
    std::string presetText() const;
    bool applyPresetText(const std::string& text);
    // file dialogs / audition / export: the real editor implements these, the screenshot tool leaves them empty
    virtual void savePresetFile() {}
    virtual void loadPresetFile() {}
    virtual void loadAudio() {}
    virtual void transport(int /*cmd: 0 pause, 1 play, 2 rewind*/) {}
    virtual void exportAudio(bool /*withDeltaStem*/) {}
    virtual std::string audioName() const { return {}; }
    virtual std::string statusText() const { return {}; } // export progress / errors
    // UNDO / REDO: every edit gesture (knob drag, button, preset, reset, A/B, preset file) is one step
    void recordUndo();
    void undo();
    void redo();
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    // SIZE: cycles the editor through 55 / 70 / 85 / 100 % (the real editor resizes its window)
    virtual void cycleSize() {}
    virtual double sizeNow() const { return 0.70; }
    // HELP page on/off
    bool helpShown = false;
    // skin parts by name ("knob_cyan_body" -> knob_cyan_body.png in the bundle); nullptr if the part is missing
    VSTGUI::CBitmap* skinPart(const std::string& name);
private:
    std::vector<double> current() const;
    void restore(const std::vector<double>& v);
    std::vector<std::vector<double>> undo_, redo_;
    bool restoring_ = false;
    std::map<std::string, VSTGUI::SharedPointer<VSTGUI::CBitmap>> skins_;
    std::vector<double> snapshot_;
    std::vector<double> ab_[2];
    bool applying_ = false;
    bool inHook_ = false;
};

// Base for every live view: tick() is called ~30 times a second and returns true when the view must redraw.
class RackView : public VSTGUI::CView {
public:
    RackView(const VSTGUI::CRect& r, UiContext& ctx) : CView(r), ctx_(ctx) {}
    virtual bool tick() { return false; }
protected:
    UiContext& ctx_;
};

struct KnobStyle {
    VSTGUI::CColor arc = col::amber;
    bool bipolar = false;       // arc grows from 12 o'clock
    double origin = -1.0;       // arc grows from this knob position 0..1 (e.g. 0 dB on a -12..+24 dial); -1 = unused
    bool ticks = true;
    int tickCount = 11;
};

class Knob : public RackView {
public:
    Knob(const VSTGUI::CRect& r, UiContext& ctx, int param, VSTGUI::CBitmap* body, KnobStyle st);
    void draw(VSTGUI::CDrawContext* c) override;
    bool tick() override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& e) override;
    void onMouseMoveEvent(VSTGUI::MouseMoveEvent& e) override;
    void onMouseUpEvent(VSTGUI::MouseUpEvent& e) override;
    void onMouseCancelEvent(VSTGUI::MouseCancelEvent& e) override;
    void onMouseWheelEvent(VSTGUI::MouseWheelEvent& e) override;
private:
    int p_;
    VSTGUI::SharedPointer<VSTGUI::CBitmap> body_;
    KnobStyle st_;
    double shown_ = -1.0;
    bool drag_ = false;
    double y0_ = 0.0, v0_ = 0.0;
};

class ValueBox : public RackView {
public:
    ValueBox(const VSTGUI::CRect& r, UiContext& ctx, int param, double fontSize, VSTGUI::CColor c = col::cyan);
    void draw(VSTGUI::CDrawContext* c) override;
    bool tick() override;
    void onMouseWheelEvent(VSTGUI::MouseWheelEvent& e) override;
    // drag up / down like a knob, double-click = default
    void onMouseDownEvent(VSTGUI::MouseDownEvent& e) override;
    void onMouseMoveEvent(VSTGUI::MouseMoveEvent& e) override;
    void onMouseUpEvent(VSTGUI::MouseUpEvent& e) override;
    void onMouseCancelEvent(VSTGUI::MouseCancelEvent& e) override;
private:
    int p_;
    double size_;
    VSTGUI::CColor col_;
    std::string shown_;
    bool drag_ = false;
    double y0_ = 0.0, v0_ = 0.0;
};

// round section power switch (the plates' power symbol beside a section title): a toggle parameter
class PowerButton : public RackView {
public:
    PowerButton(const VSTGUI::CRect& r, UiContext& ctx, int param, VSTGUI::CColor litCol = col::amber) : RackView(r, ctx), p_(param), lit_(litCol) {}
    void draw(VSTGUI::CDrawContext* c) override;
    bool tick() override { return (ctx_.plain(p_) >= 0.5 ? 1 : 0) != shown_; }
    void onMouseDownEvent(VSTGUI::MouseDownEvent& e) override;
private:
    int p_;
    VSTGUI::CColor lit_;
    int shown_ = -1;
};

class Button : public RackView {
public:
    enum class Mode { Select, Toggle, Action, Hold, Local }; // Local: only runs onPress (faceplate-side actions)
    Button(const VSTGUI::CRect& r, UiContext& ctx, Mode m, int paramOrAction, double target, std::string text, double fontSize,
           VSTGUI::CColor litCol = col::cyan);
    void draw(VSTGUI::CDrawContext* c) override;
    bool tick() override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& e) override;
    void onMouseUpEvent(VSTGUI::MouseUpEvent& e) override;
    void onMouseCancelEvent(VSTGUI::MouseCancelEvent& e) override;
    bool lit() const;
    std::function<bool()> litWhen;   // optional: overrides lit() (action buttons that show a state)
    std::function<void()> onPress;   // optional: extra action
private:
    Mode m_;
    int id_;
    double target_;
    std::string text_;
    double size_;
    VSTGUI::CColor litCol_;
    bool pressed_ = false;
    int shown_ = -1;
};

struct MeterStyle {
    double dbMin = -48.0, dbMax = 6.0;
    bool reduction = false;    // gain-reduction: amber bar grows downward from the top (value = dB of reduction, >= 0)
    bool horizontal = false;
    int segments = 0;          // 0 = continuous bar
    int holdSlot = -1;         // telemetry slot of a peak hold (dB), drawn as a line
};

class Meter : public RackView {
public:
    Meter(const VSTGUI::CRect& r, UiContext& ctx, int slot, MeterStyle st);
    void draw(VSTGUI::CDrawContext* c) override;
    bool tick() override;
private:
    int slot_;
    MeterStyle st_;
    float shown_ = -999.0f, shownHold_ = -999.0f;
};

// Analog needle meter (cream face, black scale, red zone, amber-lit): VU / dB meters on the plates.
struct NeedleStyle {
    double dbMin = -60.0, dbMax = 6.0, redFrom = 0.0;
    std::vector<double> marks{-60, -50, -40, -30, -20, -15, -10, -5, 0, 3, 6};
    std::string title = "dB";
    bool reduction = false;   // gain-reduction needle: rests at the right (0) and swings left
};
class NeedleMeter : public RackView {
public:
    NeedleMeter(const VSTGUI::CRect& r, UiContext& ctx, int slot, NeedleStyle st);
    void draw(VSTGUI::CDrawContext* c) override;
    bool tick() override;
private:
    double frac(double db) const;
    int slot_;
    NeedleStyle st_;
    double shown_ = 0.0, drawn_ = -1.0;
};

// Text worked out from telemetry / params on every tick (LED readouts).
class Readout : public RackView {
public:
    Readout(const VSTGUI::CRect& r, UiContext& ctx, std::function<std::string(UiContext&)> fn, double size, VSTGUI::CColor c, bool box);
    void draw(VSTGUI::CDrawContext* c) override;
    bool tick() override;
private:
    std::function<std::string(UiContext&)> fn_;
    double size_;
    VSTGUI::CColor col_;
    bool box_;
    std::string shown_;
};

// Static art drawn by a lambda (panels, labels, scales).
class Painter : public VSTGUI::CView {
public:
    Painter(const VSTGUI::CRect& r, std::function<void(VSTGUI::CDrawContext*, const VSTGUI::CRect&)> fn) : CView(r), fn_(std::move(fn)) {
        setMouseEnabled(false);
    }
    void draw(VSTGUI::CDrawContext* c) override { fn_(c, getViewSize()); setDirty(false); }
private:
    std::function<void(VSTGUI::CDrawContext*, const VSTGUI::CRect&)> fn_;
};

// Fader / slider: a metal cap on a recessed track. Bound to a parameter (drag, wheel, double-click = default) and/or
// showing a telemetry value (motor fader: the cap follows `slot`, scaled from teleMin..teleMax). The glow runs from
// `zeroFrac` (0 = bottom/left) to the cap.
struct FaderStyle {
    bool horizontal = false;
    VSTGUI::CColor glow = col::cyan;
    double zeroFrac = 0.0;
    int slot = -1;
    double teleMin = 0.0, teleMax = 1.0;
};
class Fader : public RackView {
public:
    Fader(const VSTGUI::CRect& r, UiContext& ctx, int param, FaderStyle st);
    void draw(VSTGUI::CDrawContext* c) override;
    bool tick() override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& e) override;
    void onMouseMoveEvent(VSTGUI::MouseMoveEvent& e) override;
    void onMouseUpEvent(VSTGUI::MouseUpEvent& e) override;
    void onMouseCancelEvent(VSTGUI::MouseCancelEvent& e) override;
    void onMouseWheelEvent(VSTGUI::MouseWheelEvent& e) override;
    // where value 0 and value 1 put the cap centre (x for horizontal, y for vertical), so plate scales line up
    static void travel(const VSTGUI::CRect& r, bool horizontal, double& at0, double& at1);
private:
    double frac() const;
    double fracAt(const VSTGUI::CPoint& p) const;
    int p_;
    FaderStyle st_;
    double shown_ = -1.0;
    bool drag_ = false;
};

// Live drawing (curves, scopes): draw lambda + change test.
class LiveView : public RackView {
public:
    using DrawFn = std::function<void(VSTGUI::CDrawContext*, const VSTGUI::CRect&, UiContext&)>;
    using KeyFn = std::function<double(UiContext&)>;   // changes whenever the picture would
    LiveView(const VSTGUI::CRect& r, UiContext& ctx, DrawFn drawFn, KeyFn keyFn) : RackView(r, ctx), draw_(std::move(drawFn)), key_(std::move(keyFn)) {
        setMouseEnabled(false);
    }
    void draw(VSTGUI::CDrawContext* c) override { draw_(c, getViewSize(), ctx_); setDirty(false); }
    bool tick() override {
        const double k = key_(ctx_);
        if (k == key) return false;
        key = k;
        return true;
    }
    double key = -1e300;
private:
    DrawFn draw_;
    KeyFn key_;
};

class PresetList : public RackView {
public:
    PresetList(const VSTGUI::CRect& r, UiContext& ctx, double rowH, double fontSize);
    void draw(VSTGUI::CDrawContext* c) override;
    bool tick() override;
    void onMouseDownEvent(VSTGUI::MouseDownEvent& e) override;
    void onMouseWheelEvent(VSTGUI::MouseWheelEvent& e) override;
private:
    double rowH_, size_;
    int first_ = 0, shownFirst_ = -1, shownSel_ = -2;
};

// The plate itself: frame bitmap (stretched to height) + all the views.
class Plate : public VSTGUI::CViewContainer {
public:
    // frame: the crown frame (any resolution; 2x art = 3352 wide), its opening transparent when `glass` is given;
    // glass: the smoked-glass background drawn in the opening first (cover-fit, never stretched)
    Plate(double height, VSTGUI::CBitmap* frame, VSTGUI::CBitmap* glass = nullptr);
    void drawBackgroundRect(VSTGUI::CDrawContext* c, const VSTGUI::CRect& upd) override;
    void tickAll();
    // pages: a view shown only while list parameter `param` sits on `value` (e.g. the SELECTED BAND's knobs)
    void addPaged(VSTGUI::CView* v, int param, int value) { paged_.push_back({v, param, value}); }
    UiContext* ctx = nullptr;
private:
    struct Paged { VSTGUI::CView* v; int param, value; };
    std::vector<Paged> paged_;
    VSTGUI::SharedPointer<VSTGUI::CBitmap> frame_, glass_;
};

class UiBuilder {
public:
    UiBuilder(UiContext& ctx, VSTGUI::CBitmap* frame, VSTGUI::CBitmap* knob);
    UiContext& ctx;
    // must be called first: plate height in frame pixels (>= 939)
    void height(double h);
    double height() const { return h_; }
    double y1() const { return plateY1(h_); }
    Plate* plate() { return plate_; }

    void title(const std::string& name, const std::string& tagline, const std::string& features = "");
    void panel(const VSTGUI::CRect& r, const std::string& title, VSTGUI::CColor accent = col::cyan, double titleSize = 17.0);
    void label(const VSTGUI::CRect& r, const std::string& text, double size, VSTGUI::CColor c = col::label,
               VSTGUI::CHoriTxtAlign align = VSTGUI::kCenterText, bool glow = false);
    void paint(const VSTGUI::CRect& r, std::function<void(VSTGUI::CDrawContext*, const VSTGUI::CRect&)> fn);

    // knob centred at (cx, cy) with diameter d; label above, optional min/max captions and value box below
    Knob* knob(int p, double cx, double cy, double d, const std::string& label, KnobStyle st = {}, bool valueBox = true,
               const std::string& minText = "", const std::string& maxText = "");
    ValueBox* valueBox(int p, const VSTGUI::CRect& r, double size = 16.0, VSTGUI::CColor c = col::cyan);
    // one button per list item, in a grid of `cols` columns
    void selector(int p, const VSTGUI::CRect& r, int cols, double gap = 6.0, double fontSize = 14.0, VSTGUI::CColor litCol = col::cyan,
                  const std::vector<std::string>& texts = {});
    PowerButton* power(int p, double cx, double cy, double d = 26.0, VSTGUI::CColor litCol = col::amber);
    Button* toggle(int p, const VSTGUI::CRect& r, const std::string& text, double fontSize = 14.0, VSTGUI::CColor litCol = col::cyan);
    Button* select(int p, double target, const VSTGUI::CRect& r, const std::string& text, double fontSize = 14.0, VSTGUI::CColor litCol = col::cyan);
    Button* action(int id, const VSTGUI::CRect& r, const std::string& text, double fontSize = 14.0, VSTGUI::CColor litCol = col::amber);
    Meter* meter(int slot, const VSTGUI::CRect& r, MeterStyle st = {});
    NeedleMeter* needle(int slot, const VSTGUI::CRect& r, NeedleStyle st = {});
    Fader* fader(int p, const VSTGUI::CRect& r, FaderStyle st = {});
    // dB scale numbers beside a meter
    void meterScale(const VSTGUI::CRect& meterRect, MeterStyle st, const std::vector<double>& marks, bool rightSide, double size = 13.0);
    Readout* readout(const VSTGUI::CRect& r, std::function<std::string(UiContext&)> fn, double size = 16.0, VSTGUI::CColor c = col::cyan,
                     bool box = true);
    LiveView* live(const VSTGUI::CRect& r, LiveView::DrawFn draw, LiveView::KeyFn key);
    // names of a list parameter around a stepped knob (sweep in degrees, 0 = 12 o'clock)
    void stepLabels(int p, double cx, double cy, double radius, double size = 13.0, double sweep0 = -135.0, double sweep1 = 135.0);
    // value box with + / - buttons (list parameters: steps through the items)
    void stepper(int p, const VSTGUI::CRect& r, double size = 18.0);
    PresetList* presets(const VSTGUI::CRect& r, double rowH = 22.0, double fontSize = 14.0);
    // one-line preset picker: [ name  v ] with < > (click the name for the full list)
    void presetBar(const VSTGUI::CRect& r, double fontSize = 15.0);
    // the Elite Rack bottom bar: PRESET picker, SAVE, LOAD, A/B, LOAD AUDIO, play, pause, file status, RESET THIS SUITE,
    // MASTER / STEM EXPORT. Laid out across r.
    void studioBar(const VSTGUI::CRect& r);
    // UNDO, REDO, SIZE, HELP buttons (the navy plates' top bar) laid out across r, and the HELP page itself
    void toolBar(const VSTGUI::CRect& r);
    void helpPage();
    void add(VSTGUI::CView* v);
    // everything added between beginPage and endPage shows only while list parameter `param` is on `value`
    void beginPage(int param, int value) { pageParam_ = param; pageValue_ = value; }
    void endPage() { pageParam_ = -1; }
private:
    int pageParam_ = -1, pageValue_ = 0;
    double h_ = kFrameH;
    Plate* plate_ = nullptr;
    VSTGUI::SharedPointer<VSTGUI::CBitmap> frame_, knob_;
};

} // namespace hem::rack
