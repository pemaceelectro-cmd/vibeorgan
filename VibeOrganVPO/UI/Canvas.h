#pragma once

#include <windows.h>
#include <objidl.h>
#include <gdiplus.h>

#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace vpo::ui {
struct Bounds {
    float L = 0, T = 0, R = 0, B = 0;
    Bounds() = default;
    Bounds(float l, float t, float r, float b) : L(l), T(t), R(r), B(b) {}
    float W() const { return R - L; }
    float H() const { return B - T; }
    float MH() const { return (T + B) * .5f; }
    Bounds GetPadded(float p) const { return {L - p, T - p, R + p, B + p}; }
    bool Contains(float x, float y) const { return x >= L && x < R && y >= T && y < B; }
};

using Color = Gdiplus::Color;
enum class Align { Near, Center };
struct TextStyle {
    float size;
    Color color;
    Align align;
    bool bold;
};

using PointerId = UINT32;
struct PointerEvent {
    PointerId id;
};

class Canvas;

class Control {
public:
    explicit Control(Bounds bounds) : mRECT(bounds) {}
    virtual ~Control() = default;
    virtual void Draw(Canvas &g) = 0;
    virtual void OnMouseDown(float, float, const PointerEvent &) {}
    virtual void OnMouseDrag(float, float, const PointerEvent &) {}
    virtual void OnMouseUp(float, float, const PointerEvent &) {}
    virtual void OnTouchCancelled(float, float, const PointerEvent &) {}
    virtual void OnMouseOver(float, float, const PointerEvent &) {}
    virtual void OnMouseOut() {}
    virtual void OnMouseWheel(float, float, const PointerEvent &, float) {}
    void SetIgnoreMouse(bool ignore) { ignore_ = ignore; }
    void Invalidate();
    void AllowMultiplePointers() { multiple_ = true; }
    // Called on a right-click over the control with the click position in screen coordinates.
    void SetContextMenu(std::function<void(POINT)> handler) { contextMenu_ = std::move(handler); }

protected:
    Bounds mRECT;

private:
    friend class Canvas;
    Canvas *canvas_ = nullptr;
    bool ignore_ = false;
    bool multiple_ = false;
    std::function<void(POINT)> contextMenu_;
};

class Canvas {
public:
    explicit Canvas(HWND window) : window_(window) {}
    HWND GetWindow() const { return window_; }
    float Width() const { return width_; }
    float Height() const { return height_ - navigationHeight; }
    float Scale() const { return scale_; }
    static constexpr float navigationHeight = 38;
    void Resize(float scale);
    void SetWindowTitle(const char *title);
    void AttachControl(Control *control);
    void RemoveAllControls();
    void Paint(HDC target, RECT dirty);
    void Invalidate(Bounds bounds);
    void PointerDown(PointerId id, POINT position);
    void PointerMove(PointerId id, POINT position);
    void PointerUp(PointerId id, POINT position);
    void CancelPointer(PointerId id);
    void CancelPointers();
    void ClearHover();
    void Wheel(POINT position, float delta);
    void ContextMenu(POINT position, POINT screen);

    void Gradient(Bounds r, Color top, Color bottom, float radius);
    void FillRect(Color color, Bounds r);
    void FillRoundRect(Color color, Bounds r, float radius);
    void DrawRoundRect(Color color, Bounds r, float radius, float width);
    void DrawRect(Color color, Bounds r, float width);
    void FillCircle(Color color, float x, float y, float radius);
    void DrawLine(Color color, float x, float y, float endX, float endY);
    void DrawLabel(TextStyle style, const char *value, Bounds r);
    float MeasureText(TextStyle style, const char *value);

private:
    Control *hit(float x, float y) const;
    HWND window_;
    float scale_ = 1;
    float width_ = 0, height_ = 0;
    Gdiplus::Graphics *graphics_ = nullptr; // Valid during Paint.
    std::vector<std::unique_ptr<Control>> controls_;
    std::map<PointerId, Control *> captured_;
    Control *hover_ = nullptr;
};
}
