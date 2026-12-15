#pragma once

#include <QColor>
#include <QPoint>
#include <QWidget>

#include <functional>
#include <map>
#include <memory>
#include <vector>

class QPainter;

namespace vpo::ui {
// Drawing surface of the console tab: a Qt widget that owns lightweight controls drawn with
// QPainter, so that a console of several hundred stops and keys stays one widget. Coordinates
// are logical pixels; the surface shrinks uniformly below the minimum console size.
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

// Same argument order as the Windows build: alpha first.
struct Color : QColor {
    Color() = default;
    Color(int alpha, int red, int green, int blue) : QColor(red, green, blue, alpha) {}
};
enum class Align { Near, Center };
struct TextStyle {
    float size;
    Color color;
    Align align;
    bool bold;
};

// 0 is the mouse; touch points use their Qt identifier plus one.
using PointerId = unsigned;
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
    // Called on a right-click or long press over the control, with the global position.
    void SetContextMenu(std::function<void(QPoint)> handler) { contextMenu_ = std::move(handler); }

protected:
    Bounds mRECT;

private:
    friend class Canvas;
    Canvas *canvas_ = nullptr;
    bool ignore_ = false;
    bool multiple_ = false;
    std::function<void(QPoint)> contextMenu_;
};

class Canvas : public QWidget {
    Q_OBJECT
public:
    // minimumWidth and minimumHeight: the size below which the whole surface scales down.
    Canvas(float minimumWidth, float minimumHeight, QWidget *parent = nullptr);
    ~Canvas() override;
    float Width() const { return width_; }
    float Height() const { return height_; }
    float Scale() const { return scale_; }
    void SetWindowTitle(const char *title);
    void AttachControl(Control *control);
    void RemoveAllControls();
    void Invalidate(Bounds bounds);
    void CancelPointers();
    void ClearHover();

    void Gradient(Bounds r, Color top, Color bottom, float radius);
    void FillRect(Color color, Bounds r);
    void FillRoundRect(Color color, Bounds r, float radius);
    void DrawRoundRect(Color color, Bounds r, float radius, float width);
    void DrawRect(Color color, Bounds r, float width);
    void FillCircle(Color color, float x, float y, float radius);
    void DrawLine(Color color, float x, float y, float endX, float endY);
    void DrawLabel(TextStyle style, const char *value, Bounds r);
    float MeasureText(TextStyle style, const char *value);

Q_SIGNALS:
    // The widget has a new size: the owner rebuilds its controls.
    void resized();

protected:
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

private:
    Control *hit(float x, float y) const;
    void pointerDown(PointerId id, QPointF position);
    void pointerMove(PointerId id, QPointF position);
    void pointerUp(PointerId id, QPointF position);
    void cancelPointer(PointerId id);

    const float minimumWidth_, minimumHeight_;
    float scale_ = 1;
    float width_ = 0, height_ = 0;
    QPainter *painter_ = nullptr; // Valid during paintEvent.
    std::vector<std::unique_ptr<Control>> controls_;
    std::map<PointerId, Control *> captured_;
    Control *hover_ = nullptr;
};
}
