#include "UI/ConsoleWidgets.h"


#include <algorithm>
#include <cmath>
#include <cstdio>

namespace vpo::ui {
namespace {
namespace theme {
Color gray(int level, int alpha = 255) {
    return Color(alpha, level, level, level);
}

const auto surface = gray(30);
const auto text = gray(240);
const auto muted = gray(181);
const auto selected = gray(221);
const auto darkText = gray(20);
const auto disabledText = gray(130);
}
using theme::gray;

TextStyle text(float size, Color color, Align align = Align::Center, bool bold = false) {
    return {size, color, align, bold};
}

void fillGradient(Canvas &g, const Bounds &r, Color top, Color bottom, float radius) {
    g.Gradient(r, top, bottom, radius);
}

// Removes the last UTF-8 character.
void popCharacter(std::string &value) {
    if (value.empty())
        return;
    std::size_t end = value.size() - 1;
    while (end && (static_cast<unsigned char>(value[end]) & 0xC0) == 0x80)
        --end;
    value.resize(end);
}

float measure(Canvas &g, const TextStyle &style, const std::string &value) {
    return value.empty() ? 0.f : g.MeasureText(style, value.c_str());
}

// Measured with the loaded font; never splits a UTF-8 sequence.
std::string fit(Canvas &g, const TextStyle &style, std::string value, float available) {
    if (measure(g, style, value) <= available)
        return value;
    const std::string ellipsis = "\xe2\x80\xa6";
    while (!value.empty() && measure(g, style, value + ellipsis) > available)
        popCharacter(value);
    while (!value.empty() && value.back() == ' ')
        value.pop_back();
    return value + ellipsis;
}

// Splits a label into at most two lines at the space closest to the middle.
std::vector<std::string> wrap(Canvas &g, const TextStyle &style, const std::string &value,
                              float available) {
    if (measure(g, style, value) <= available)
        return {value};
    std::size_t best = std::string::npos;
    for (std::size_t i = value.find(' '); i != std::string::npos; i = value.find(' ', i + 1))
        if (best == std::string::npos ||
            std::abs(static_cast<long>(i) - static_cast<long>(value.size() / 2)) <
                std::abs(static_cast<long>(best) - static_cast<long>(value.size() / 2)))
            best = i;
    if (best == std::string::npos)
        return {fit(g, style, value, available)};
    return {fit(g, style, value.substr(0, best), available),
            fit(g, style, value.substr(best + 1), available)};
}
}

Backdrop::Backdrop(const Bounds &bounds, std::vector<Rect> panels, std::vector<Rect> wells,
                   std::vector<Caption> captions, Rect header)
    : Control(bounds), panels_(std::move(panels)), wells_(std::move(wells)),
      captions_(std::move(captions)), header_(header) {
    SetIgnoreMouse(true);
}

void Backdrop::Draw(Canvas &g) {
    fillGradient(g, mRECT, gray(22), gray(12), 0);
    if (!empty(header_)) {
        const auto r = toBounds(header_);
        fillGradient(g, r, gray(40), gray(28), 6.f);
        g.DrawRoundRect(gray(70), r, 6.f, 1.f);
    }
    for (const auto &panel : panels_) {
        const auto r = toBounds(panel);
        g.FillRoundRect(theme::surface, r, 6.f);
        g.DrawRoundRect(gray(58), r, 6.f, 1.f);
    }
    for (const auto &well : wells_) {
        const auto r = toBounds(well);
        g.FillRoundRect(gray(8), r, 4.f);
        g.DrawRoundRect(gray(46), r, 4.f, 1.f);
    }
    for (const auto &caption : captions_)
        g.DrawLabel(text(caption.size, theme::muted, caption.centred ? Align::Center : Align::Near),
                   caption.text.c_str(), toBounds(caption.rect));
}

TextView::TextView(const Bounds &bounds, std::string value, float size, Tone tone, bool centred)
    : Control(bounds), text_(std::move(value)), size_(size), tone_(tone), centred_(centred) {
    SetIgnoreMouse(true);
}

void TextView::SetText(const std::string &value, Tone tone) {
    if (value == text_ && tone == tone_)
        return;
    text_ = value;
    tone_ = tone;
    fittedReady_ = false;
    Invalidate();
}

void TextView::Draw(Canvas &g) {
    const Color color = tone_ == Tone::Muted   ? theme::muted
                         : tone_ == Tone::Error ? gray(255)
                                                : theme::text;
    const auto style =
        text(size_, color, centred_ ? Align::Center : Align::Near, tone_ != Tone::Muted &&
                                                                        tone_ != Tone::Normal);
    if (!fittedReady_) {
        fitted_ = fit(g, style, text_, mRECT.W());
        fittedReady_ = true;
    }
    if (tone_ == Tone::Error)
        g.FillRoundRect(gray(70), mRECT.GetPadded(2.f), 3.f);
    g.DrawLabel(style, fitted_.c_str(), mRECT);
}

ConsoleButton::ConsoleButton(const Bounds &bounds, std::string label, ButtonStyle style,
                             float fontSize, std::function<void()> action)
    : Control(bounds), label_(std::move(label)), style_(style), fontSize_(fontSize),
      action_(std::move(action)) {
}

void ConsoleButton::SetLit(bool lit) {
    if (lit != lit_) {
        lit_ = lit;
        Invalidate();
    }
}

void ConsoleButton::SetLabel(std::string label) {
    if (label != label_) {
        label_ = std::move(label);
        textReady_ = false;
        Invalidate();
    }
}

void ConsoleButton::SetMarked(bool marked) {
    if (marked != marked_) {
        marked_ = marked;
        Invalidate();
    }
}

void ConsoleButton::SetActive(bool active) {
    if (active != active_) {
        active_ = active;
        pressed_ = pressed_ && active;
        Invalidate();
    }
}

void ConsoleButton::layoutText(Canvas &g) {
    const float padding = style_ == ButtonStyle::Drawstop ? 14.f
                          : style_ == ButtonStyle::Record ? 6.f + mRECT.H() * .35f
                                                          : 6.f;
    const float available = std::max(8.f, mRECT.W() - 2 * padding);
    const bool multiline = style_ == ButtonStyle::Drawstop || style_ == ButtonStyle::Coupler ||
                           style_ == ButtonStyle::Tremulant;
    lineSize_ = fontSize_;
    lines_ = {label_};
    if (measure(g, text(lineSize_, theme::text), label_) <= available)
        return;
    if (multiline && mRECT.H() >= 2.3f * 11.f) {
        // Two lines at a slightly smaller size before truncating.
        lineSize_ = std::max(11.f, std::min(fontSize_ - 1.f, mRECT.H() / 2.6f));
        lines_ = wrap(g, text(lineSize_, theme::text), label_, available);
    } else {
        lineSize_ = std::max(11.f, fontSize_ - 1.f);
        lines_ = {fit(g, text(lineSize_, theme::text), label_, available)};
    }
}

void ConsoleButton::Draw(Canvas &g) {
    if (!textReady_) {
        layoutText(g);
        textReady_ = true;
    }
    const Bounds r = mRECT.GetPadded(-0.5f);
    const bool down = pressed_ && active_;
    Color label = theme::text;
    float radius = 5.f;
    switch (style_) {
    case ButtonStyle::Drawstop: {
        // A drawn stop shows a bright face with a lamp; an off stop stays dark.
        radius = std::min(r.H() * .5f, 9.f);
        if (lit_)
            fillGradient(g, r, down ? gray(196) : gray(238), down ? gray(170) : gray(204), radius);
        else
            fillGradient(g, r, down ? gray(70) : (hover_ ? gray(66) : gray(56)),
                         down ? gray(52) : gray(38), radius);
        g.DrawRoundRect(lit_ ? gray(255) : (marked_ ? gray(200) : gray(84)), r, radius,
                        marked_ && !lit_ ? 1.5f : 1.f);
        const float lamp = std::min(6.f, r.H() * .22f);
        const float cx = r.L + 7.f, cy = r.MH();
        g.FillCircle(lit_ ? gray(40) : (marked_ ? gray(210) : gray(24)), cx, cy, lamp * .5f);
        label = lit_ ? theme::darkText : (marked_ ? gray(250) : gray(214));
        break;
    }
    case ButtonStyle::Coupler:
    case ButtonStyle::Tremulant:
        radius = 3.f;
        if (lit_)
            fillGradient(g, r, down ? gray(170) : gray(214), down ? gray(150) : gray(186), radius);
        else
            fillGradient(g, r, down ? gray(64) : (hover_ ? gray(54) : gray(44)),
                         down ? gray(48) : gray(32), radius);
        g.DrawRoundRect(lit_ ? gray(240) : (marked_ ? gray(200) : gray(78)), r, radius,
                        marked_ && !lit_ ? 1.5f : 1.f);
        // Tablets carry a top rule to tell them apart from stops.
        g.FillRect(lit_ ? gray(110) : gray(96), Bounds(r.L + 4, r.T + 2, r.R - 4, r.T + 3.5f));
        label = lit_ ? theme::darkText : (marked_ ? gray(250) : gray(200));
        break;
    case ButtonStyle::Piston: {
        radius = std::min(r.H(), r.W()) * .5f;
        if (lit_)
            fillGradient(g, r, gray(245), gray(205), radius);
        else
            fillGradient(g, r, down ? gray(96) : (hover_ ? gray(84) : gray(72)),
                         down ? gray(64) : gray(44), radius);
        g.DrawRoundRect(lit_ ? gray(255) : gray(110), r, radius, 1.f);
        if (marked_)
            g.FillCircle(lit_ ? gray(60) : gray(220), r.R - radius * .45f, r.T + radius * .45f,
                         std::max(2.f, radius * .14f));
        label = lit_ ? theme::darkText : theme::text;
        break;
    }
    case ButtonStyle::Tab:
        g.FillRoundRect(gray(52), r, 4.f);
        g.FillRect(theme::selected, Bounds(r.L + 6, r.B - 3, r.R - 6, r.B - 1));
        break;
    case ButtonStyle::Danger:
        fillGradient(g, r, down ? gray(150) : (hover_ ? gray(92) : gray(78)),
                     down ? gray(120) : gray(56), radius);
        g.DrawRoundRect(gray(230), r, radius, 1.5f);
        break;
    case ButtonStyle::Action:
    case ButtonStyle::Page:
    case ButtonStyle::Record:
        if (lit_)
            fillGradient(g, r, gray(236), gray(200), radius);
        else
            fillGradient(g, r, down ? gray(90) : (hover_ && active_ ? gray(70) : gray(58)),
                         down ? gray(66) : gray(40), radius);
        g.DrawRoundRect(lit_ ? gray(255) : gray(96), r, radius, 1.f);
        label = lit_ ? theme::darkText : theme::text;
        break;
    }
    if (!active_)
        label = theme::disabledText;

    const bool bold = style_ == ButtonStyle::Danger || style_ == ButtonStyle::Piston ||
                      style_ == ButtonStyle::Tab || style_ == ButtonStyle::Record;
    Bounds area = r;
    if (style_ == ButtonStyle::Drawstop)
        area = Bounds(r.L + 12.f, r.T, r.R - 4.f, r.B);
    if (style_ == ButtonStyle::Record) {
        const float lamp = std::min(r.H() * .36f, 12.f);
        const float cx = r.L + 6.f + lamp * .5f, cy = r.MH();
        g.FillCircle(lit_ ? Color(255, 214, 30, 30) : Color(255, 170, 48, 48), cx, cy,
                     lamp * .5f);
        area = Bounds(cx + lamp * .5f, r.T, r.R, r.B);
    }
    if (lines_.size() == 1) {
        g.DrawLabel(text(lineSize_, label, Align::Center, bold), lines_[0].c_str(), area);
    } else {
        const float lineHeight = lineSize_ * 1.12f;
        const float top = area.MH() - lineHeight;
        for (std::size_t i = 0; i < lines_.size(); ++i)
            g.DrawLabel(text(lineSize_, label, Align::Center, bold), lines_[i].c_str(),
                       Bounds(area.L, top + i * lineHeight, area.R, top + (i + 1) * lineHeight));
    }
    if (!active_)
        g.FillRoundRect(gray(0, 70), r, radius);
}

void ConsoleButton::OnMouseDown(float, float, const PointerEvent &) {
    if (!active_)
        return;
    pressed_ = true;
    Invalidate();
}

void ConsoleButton::OnMouseDrag(float x, float y, const PointerEvent &) {
    const bool over = active_ && mRECT.Contains(x, y);
    if (over != pressed_) {
        pressed_ = over;
        Invalidate();
    }
}

void ConsoleButton::OnMouseUp(float x, float y, const PointerEvent &) {
    const bool act = pressed_ && active_ && mRECT.Contains(x, y);
    pressed_ = false;
    Invalidate();
    if (act && action_) {
        const auto action = action_;
        action();
    }
}

void ConsoleButton::OnTouchCancelled(float, float, const PointerEvent &) {
    pressed_ = false;
    Invalidate();
}

void ConsoleButton::OnMouseOver(float, float, const PointerEvent &) {
    if (!hover_) {
        hover_ = true;
        Invalidate();
    }
}

void ConsoleButton::OnMouseOut() {
    if (hover_) {
        hover_ = false;
        Invalidate();
    }
}

KeyboardView::KeyboardView(const Bounds &bounds, int low, int high, bool pedal, KeyHandler handler)
    : Control(bounds), low_(low), high_(high), pedal_(pedal), handler_(std::move(handler)) {
    AllowMultiplePointers();
    keys_ = organ::ui::keyboard({mRECT.L, mRECT.T, mRECT.R, mRECT.B}, 0, low_, high_, pedal_);
}

void KeyboardView::SetKeys(const std::bitset<128> &held, const std::bitset<128> &sounding) {
    if (held != held_ || sounding != sounding_) {
        held_ = held;
        sounding_ = sounding;
        Invalidate();
    }
}

int KeyboardView::noteAt(float x, float y) const {
    const auto *key = organ::ui::hit(keys_, x, y);
    return key ? key->note : -1;
}

void KeyboardView::press(int note) {
    if (owners_[note]++ == 0 && handler_)
        handler_(note, true);
    Invalidate();
}

void KeyboardView::release(int note) {
    if (owners_[note] && --owners_[note] == 0 && handler_)
        handler_(note, false);
    Invalidate();
}

void KeyboardView::move(PointerId pointer, int note) {
    const auto found = pointers_.find(pointer);
    const int previous = found == pointers_.end() ? -1 : found->second;
    if (note == previous)
        return;
    // Press before releasing so that a legato slide never leaves a gap.
    if (note >= 0)
        press(note);
    if (previous >= 0)
        release(previous);
    if (note >= 0)
        pointers_[pointer] = note;
    else if (found != pointers_.end())
        pointers_.erase(found);
}

void KeyboardView::OnMouseDown(float x, float y, const PointerEvent &mod) {
    move(mod.id, noteAt(x, y));
}

void KeyboardView::OnMouseDrag(float x, float y, const PointerEvent &mod) {
    // Capture continues outside the control: leaving the keys releases the note.
    move(mod.id, noteAt(x, y));
}

void KeyboardView::OnMouseUp(float, float, const PointerEvent &mod) {
    move(mod.id, -1);
}

void KeyboardView::OnTouchCancelled(float, float, const PointerEvent &mod) {
    move(mod.id, -1);
}

void KeyboardView::Draw(Canvas &g) {
    g.FillRect(gray(6), mRECT);
    for (const auto &key : keys_) {
        const Bounds r(key.rect.l, key.rect.t, key.rect.r, key.rect.b);
        const bool down = held_[key.note] || owners_[key.note];
        const bool coupled = !down && sounding_[key.note];
        if (!key.black) {
            const Bounds face = r.GetPadded(-0.5f);
            const float lip = std::min(5.f, r.H() * .09f);
            if (pedal_) {
                fillGradient(g, face, down ? gray(150) : gray(214), down ? gray(120) : gray(176),
                             2.f);
                g.DrawRoundRect(gray(60), face, 2.f, 1.f);
            } else {
                fillGradient(g, face, down ? gray(176) : gray(246), down ? gray(158) : gray(222), 1.5f);
                // The front edge is visible while the key is up.
                if (!down)
                    g.FillRect(gray(196), Bounds(face.L + 1, face.B - lip, face.R - 1, face.B));
                g.DrawRect(gray(70), face, 1.f);
            }
            if (coupled)
                g.FillRect(gray(128), Bounds(face.L + 2, face.B - lip - 4, face.R - 2, face.B - lip - 1));
            if (down)
                g.FillRect(gray(60), Bounds(face.L + 1, face.T, face.R - 1, face.T + 2));
        } else {
            const Bounds body = r.GetPadded(-0.5f);
            fillGradient(g, body, down ? gray(120) : gray(64), down ? gray(84) : gray(12), 1.5f);
            if (!down) {
                // Highlight on the top of an ebony sharp.
                const float top = body.B - std::min(6.f, body.H() * .14f);
                g.FillRect(gray(78), Bounds(body.L + 1.5f, top, body.R - 1.5f, top + 1.5f));
            }
            g.DrawRect(gray(0), body, 1.f);
            if (coupled)
                g.FillRect(gray(170), Bounds(body.L + 2, body.B - 7, body.R - 2, body.B - 4));
        }
    }
    // Shadow under the key cheek.
    g.FillRect(gray(0, 110), Bounds(mRECT.L, mRECT.T, mRECT.R, mRECT.T + 2.f));
}

ShoeControl::ShoeControl(const Bounds &bounds, std::string label, float fontSize,
                         std::size_t levels, Handler handler)
    : Control(bounds), label_(std::move(label)), fontSize_(fontSize), levels_(levels),
      handler_(std::move(handler)) {}

Bounds ShoeControl::track() const {
    const float captions = std::min(fontSize_ * 1.5f, mRECT.H() * .2f);
    return Bounds(mRECT.L + 6.f, mRECT.T + captions + 2.f, mRECT.R - 6.f, mRECT.B - captions - 2.f);
}

void ShoeControl::SetReadout(Readout readout, double wheelStep) {
    readout_ = std::move(readout);
    wheelStep_ = wheelStep;
    Invalidate();
}

void ShoeControl::SetValue(double value, std::size_t level) {
    if (dragging_)
        return; // The pointer owns the value until it is released.
    if (value != value_ || level != level_) {
        value_ = value;
        level_ = level;
        reported_ = value;
        Invalidate();
    }
}

void ShoeControl::report(double value) {
    value = std::clamp(value, 0.0, 1.0);
    if (value == value_)
        return;
    value_ = value;
    if (levels_)
        level_ = static_cast<std::size_t>(std::floor(value * levels_ + 1e-9));
    Invalidate();
    if (std::abs(value - reported_) >= 0.004 || value == 0.0 || value == 1.0) {
        reported_ = value;
        if (handler_)
            handler_(value);
    }
}

void ShoeControl::setFromPointer(float y) {
    const auto t = track();
    report((t.B - y) / std::max(1.f, t.H()));
}

void ShoeControl::EndDrag() {
    dragging_ = false;
    if (reported_ != value_ && handler_) {
        reported_ = value_;
        handler_(value_);
    }
}

void ShoeControl::OnMouseDown(float, float y, const PointerEvent &mod) {
    dragging_ = true;
    pointer_ = mod.id;
    setFromPointer(y);
}

void ShoeControl::OnMouseDrag(float, float y, const PointerEvent &mod) {
    if (dragging_ && mod.id == pointer_)
        setFromPointer(y);
}

void ShoeControl::OnMouseUp(float, float, const PointerEvent &mod) {
    if (mod.id == pointer_)
        EndDrag();
}

void ShoeControl::OnTouchCancelled(float, float, const PointerEvent &mod) {
    if (mod.id == pointer_)
        EndDrag();
}

void ShoeControl::OnMouseWheel(float, float, const PointerEvent &, float d) {
    if (dragging_)
        return;
    report(value_ + d * (levels_ ? 1.0 / levels_ : wheelStep_));
    EndDrag();
}

void ShoeControl::Draw(Canvas &g) {
    const float captions = std::min(fontSize_ * 1.5f, mRECT.H() * .2f);
    const float size = std::max(11.f, std::min(fontSize_ - 1.f, captions * .8f));
    g.FillRoundRect(theme::surface, mRECT, 5.f);
    g.DrawRoundRect(gray(58), mRECT, 5.f, 1.f);
    g.DrawLabel(text(size, theme::muted), fit(g, text(size, theme::muted), label_, mRECT.W() - 4).c_str(),
               Bounds(mRECT.L, mRECT.T + 1, mRECT.R, mRECT.T + captions + 1));
    char readout[24];
    if (readout_)
        std::snprintf(readout, sizeof(readout), "%s", readout_(value_).c_str());
    else if (levels_)
        std::snprintf(readout, sizeof(readout), "%zu/%zu", level_, levels_);
    else
        std::snprintf(readout, sizeof(readout), "%d%%", static_cast<int>(std::lround(value_ * 100)));
    const auto readoutStyle = text(size, theme::text, Align::Center, true);
    g.DrawLabel(readoutStyle, fit(g, readoutStyle, readout, mRECT.W() - 2).c_str(),
               Bounds(mRECT.L, mRECT.B - captions - 1, mRECT.R, mRECT.B - 1));

    const auto t = track();
    g.FillRoundRect(gray(8), t, 4.f);
    if (levels_)
        for (std::size_t i = 1; i < levels_; ++i) {
            const float y = t.B - t.H() * i / levels_;
            g.DrawLine(gray(40), t.L + 3, y, t.R - 3, y);
        }
    const float position = t.B - static_cast<float>(value_) * t.H();
    g.FillRoundRect(gray(70), Bounds(t.L + 2, std::min(position, t.B - 2), t.R - 2, t.B - 2), 3.f);
    // The shoe itself: a ridged plate at the current position.
    const float half = std::clamp(t.H() * .06f, 6.f, 11.f);
    const Bounds shoe(t.L - 3, std::max(t.T, position - half), t.R + 3, std::min(t.B, position + half));
    fillGradient(g, shoe, dragging_ ? gray(255) : gray(232), dragging_ ? gray(200) : gray(170), 3.f);
    g.DrawRoundRect(gray(20), shoe, 3.f, 1.f);
    for (int i = -1; i <= 1; ++i)
        g.DrawLine(gray(120), shoe.L + 5, shoe.MH() + i * 3.f, shoe.R - 5, shoe.MH() + i * 3.f);
}
}
