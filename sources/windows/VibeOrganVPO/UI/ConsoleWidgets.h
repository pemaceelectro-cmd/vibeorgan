#pragma once

#include "UI/Canvas.h"
#include "UI/ConsoleGeometry.h"

#include <array>
#include <bitset>
#include <functional>
#include <map>
#include <string>
#include <vector>

// Canvas controls of the console tab. They run on the UI thread only and
// report user actions through callbacks; console state arrives from snapshots.
namespace vpo::ui {

inline Bounds toBounds(const Rect &r) {
    return Bounds(r.l, r.t, r.r, r.b);
}


// Static frames and captions behind the controls. It never takes pointer input.
class Backdrop final : public Control {
public:
    struct Caption {
        Rect rect;
        std::string text;
        float size;
        bool centred;
    };
    Backdrop(const Bounds &bounds, std::vector<Rect> panels, std::vector<Rect> wells,
             std::vector<Caption> captions, Rect header);
    void Draw(Canvas &g) override;

private:
    std::vector<Rect> panels_;
    std::vector<Rect> wells_;
    std::vector<Caption> captions_;
    Rect header_;
};

class TextView final : public Control {
public:
    enum class Tone { Title, Normal, Muted, Error };
    TextView(const Bounds &bounds, std::string text, float size, Tone tone, bool centred = false);
    void SetText(const std::string &text, Tone tone);
    void Draw(Canvas &g) override;

private:
    std::string text_;
    std::string fitted_;
    float size_;
    Tone tone_;
    bool centred_;
    bool fittedReady_ = false;
};

// Record: an action button with a red lamp, bright while recording.
enum class ButtonStyle { Drawstop, Coupler, Tremulant, Piston, Action, Danger, Page, Tab, Record };

// A touch-friendly button. It acts on release over the button, so moving the
// pointer away cancels the press, and a cancelled touch never acts.
class ConsoleButton final : public Control {
public:
    ConsoleButton(const Bounds &bounds, std::string label, ButtonStyle style, float fontSize,
                  std::function<void()> action);
    void SetLit(bool lit);
    void SetLabel(std::string label);
    // A secondary indication: a drawn-in stop through the crescendo, or a filled memory.
    void SetMarked(bool marked);
    void SetActive(bool active); // Inactive buttons ignore presses and are drawn dimmed.

    void Draw(Canvas &g) override;
    void OnMouseDown(float x, float y, const PointerEvent &mod) override;
    void OnMouseDrag(float x, float y, const PointerEvent &mod) override;
    void OnMouseUp(float x, float y, const PointerEvent &mod) override;
    void OnTouchCancelled(float x, float y, const PointerEvent &mod) override;
    void OnMouseOver(float x, float y, const PointerEvent &mod) override;
    void OnMouseOut() override;

private:
    void layoutText(Canvas &g);

    std::string label_;
    ButtonStyle style_;
    float fontSize_;
    std::function<void()> action_;
    bool lit_ = false;
    bool marked_ = false;
    bool active_ = true;
    bool pressed_ = false;
    bool hover_ = false;
    std::vector<std::string> lines_;
    float lineSize_ = 0;
    bool textReady_ = false;
};

// A manual or pedalboard. Each pointer holds at most one key; dragging releases
// the previous key and presses the one under the pointer, and leaving the keys,
// lifting or cancelling a touch releases it.
class KeyboardView final : public Control {
public:
    using KeyHandler = std::function<void(int note, bool down)>;
    KeyboardView(const Bounds &bounds, int low, int high, bool pedal, KeyHandler handler);

    // Keys held by the console (screen and MIDI) and keys sounding through couplers.
    void SetKeys(const std::bitset<128> &held, const std::bitset<128> &sounding);

    void Draw(Canvas &g) override;
    void OnMouseDown(float x, float y, const PointerEvent &mod) override;
    void OnMouseDrag(float x, float y, const PointerEvent &mod) override;
    void OnMouseUp(float x, float y, const PointerEvent &mod) override;
    void OnTouchCancelled(float x, float y, const PointerEvent &mod) override;

private:
    int noteAt(float x, float y) const;
    void move(PointerId pointer, int note);
    void press(int note);
    void release(int note);

    int low_, high_;
    bool pedal_;
    KeyHandler handler_;
    std::vector<organ::ui::Key> keys_;
    std::map<PointerId, int> pointers_;
    std::array<unsigned, 128> owners_{};
    std::bitset<128> held_, sounding_;
};

// An expression shoe, the crescendo pedal or an output fader: drag or tap anywhere on the
// travel. Values are normalized from 0 (bottom) to 1 (top).
class ShoeControl final : public Control {
public:
    using Handler = std::function<void(double)>;
    using Readout = std::function<std::string(double)>;
    ShoeControl(const Bounds &bounds, std::string label, float fontSize, std::size_t levels,
                Handler handler);
    // Replaces the percentage readout, for example with a level in dB, and sets the change
    // made by one wheel notch.
    void SetReadout(Readout readout, double wheelStep);
    void SetValue(double value, std::size_t level);
    void EndDrag();

    void Draw(Canvas &g) override;
    void OnMouseDown(float x, float y, const PointerEvent &mod) override;
    void OnMouseDrag(float x, float y, const PointerEvent &mod) override;
    void OnMouseUp(float x, float y, const PointerEvent &mod) override;
    void OnTouchCancelled(float x, float y, const PointerEvent &mod) override;
    void OnMouseWheel(float x, float y, const PointerEvent &mod, float d) override;

private:
    Bounds track() const;
    void setFromPointer(float y);
    void report(double value);

    std::string label_;
    float fontSize_;
    std::size_t levels_;
    Handler handler_;
    Readout readout_;
    double wheelStep_ = 0.05;
    double value_ = 0;
    double reported_ = -1;
    std::size_t level_ = 0;
    bool dragging_ = false;
    PointerId pointer_ = 0;
};
}
