#include "UI/Canvas.h"
#include "UI/ConsoleGeometry.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace vpo::ui {
namespace {
using namespace Gdiplus;

RectF rect(Bounds r) {
    return {r.L, r.T, r.W(), r.H()};
}

void outline(GraphicsPath &path, Bounds r, float radius) {
    const float d = std::min({radius * 2, r.W(), r.H()});
    if (d <= 0) {
        path.AddRectangle(rect(r));
        return;
    }
    path.AddArc(r.L, r.T, d, d, 180.f, 90.f);
    path.AddArc(r.R - d, r.T, d, d, 270.f, 90.f);
    path.AddArc(r.R - d, r.B - d, d, d, 0.f, 90.f);
    path.AddArc(r.L, r.B - d, d, d, 90.f, 90.f);
    path.CloseFigure();
}

std::wstring wide(const char *text) {
    const int size = MultiByteToWideChar(CP_UTF8, 0, text, -1, nullptr, 0);
    if (size <= 1)
        return {};
    std::wstring result(size, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text, -1, result.data(), size);
    result.pop_back();
    return result;
}
}

void Control::Invalidate() {
    if (canvas_)
        canvas_->Invalidate(mRECT);
}

void Canvas::Resize(float scale) {
    RECT client{};
    GetClientRect(window_, &client);
    // Keep the entire minimum layout visible, even on a small high-DPI work area.
    scale_ = std::max(.01f, std::min({scale, client.right / minimumWidth,
                                     client.bottom / (minimumHeight + navigationHeight)}));
    width_ = client.right / scale_;
    height_ = client.bottom / scale_;
}

void Canvas::SetWindowTitle(const char *title) {
    SetWindowTextW(window_, wide(title).c_str());
}

void Canvas::AttachControl(Control *control) {
    controls_.emplace_back(control);
    control->canvas_ = this;
}

void Canvas::RemoveAllControls() {
    CancelPointers();
    ClearHover();
    controls_.clear();
    InvalidateRect(window_, nullptr, FALSE);
}

void Canvas::Invalidate(Bounds r) {
    RECT dirty{static_cast<LONG>(std::floor(r.L * scale_)) - 2,
               static_cast<LONG>(std::floor(r.T * scale_)) - 2,
               static_cast<LONG>(std::ceil(r.R * scale_)) + 2,
               static_cast<LONG>(std::ceil(r.B * scale_)) + 2};
    InvalidateRect(window_, &dirty, FALSE);
}

void Canvas::Paint(HDC target, RECT dirty) {
    const int width = dirty.right - dirty.left, height = dirty.bottom - dirty.top;
    if (width <= 0 || height <= 0)
        return;
    const auto dc = CreateCompatibleDC(target);
    const auto bitmap = CreateCompatibleBitmap(target, width, height);
    const auto previous = dc && bitmap ? SelectObject(dc, bitmap) : nullptr;
    {
        Graphics graphics(previous ? dc : target);
        graphics_ = &graphics;
        graphics.SetSmoothingMode(SmoothingModeAntiAlias);
        graphics.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        if (previous)
            graphics.TranslateTransform(-static_cast<float>(dirty.left), -static_cast<float>(dirty.top));
        graphics.ScaleTransform(scale_, scale_);
        for (const auto &control : controls_) {
            const auto &r = control->mRECT;
            if (r.R * scale_ + 2 >= dirty.left && r.L * scale_ - 2 <= dirty.right &&
                r.B * scale_ + 2 >= dirty.top && r.T * scale_ - 2 <= dirty.bottom)
                control->Draw(*this);
        }
        graphics_ = nullptr;
    }
    if (previous) {
        BitBlt(target, dirty.left, dirty.top, width, height, dc, 0, 0, SRCCOPY);
        SelectObject(dc, previous);
    }
    if (bitmap)
        DeleteObject(bitmap);
    if (dc)
        DeleteDC(dc);
}

Control *Canvas::hit(float x, float y) const {
    for (auto it = controls_.rbegin(); it != controls_.rend(); ++it)
        if (!(*it)->ignore_ && (*it)->mRECT.Contains(x, y))
            return it->get();
    return nullptr;
}

void Canvas::PointerDown(PointerId id, POINT p) {
    CancelPointer(id);
    const float x = p.x / scale_, y = p.y / scale_;
    auto *control = hit(x, y);
    if (!control)
        return;
    if (!control->multiple_)
        for (const auto &entry : captured_)
            if (entry.second == control)
                return;
    captured_[id] = control;
    control->OnMouseDown(x, y, {id});
}

void Canvas::PointerMove(PointerId id, POINT p) {
    const float x = p.x / scale_, y = p.y / scale_;
    const auto found = captured_.find(id);
    if (found != captured_.end()) {
        found->second->OnMouseDrag(x, y, {id});
    } else if (id == 0) {
        auto *control = hit(x, y);
        if (control != hover_) {
            ClearHover();
            hover_ = control;
            if (hover_)
                hover_->OnMouseOver(x, y, {id});
        }
    }
}

void Canvas::PointerUp(PointerId id, POINT p) {
    const auto found = captured_.find(id);
    if (found == captured_.end())
        return;
    auto *control = found->second;
    captured_.erase(found);
    control->OnMouseUp(p.x / scale_, p.y / scale_, {id});
}

void Canvas::CancelPointer(PointerId id) {
    const auto found = captured_.find(id);
    if (found == captured_.end())
        return;
    auto *control = found->second;
    captured_.erase(found);
    control->OnTouchCancelled(0, 0, {id});
}

void Canvas::CancelPointers() {
    while (!captured_.empty())
        CancelPointer(captured_.begin()->first);
}

void Canvas::ClearHover() {
    if (hover_)
        hover_->OnMouseOut();
    hover_ = nullptr;
}

void Canvas::Wheel(POINT p, float delta) {
    const float x = p.x / scale_, y = p.y / scale_;
    if (auto *control = hit(x, y))
        control->OnMouseWheel(x, y, {0}, delta);
}

void Canvas::ContextMenu(POINT p, POINT screen) {
    auto *control = hit(p.x / scale_, p.y / scale_);
    if (!control || !control->contextMenu_)
        return;
    CancelPointers();
    ClearHover();
    // The menu runs a modal loop in which the display timer may rebuild the controls.
    const auto handler = control->contextMenu_;
    handler(screen);
}

void Canvas::Gradient(Bounds r, Color top, Color bottom, float radius) {
    if (r.W() <= 0 || r.H() <= 0)
        return;
    LinearGradientBrush brush(rect(r), top, bottom, LinearGradientModeVertical);
    GraphicsPath path;
    outline(path, r, radius);
    graphics_->FillPath(&brush, &path);
}

void Canvas::FillRect(Color color, Bounds r) {
    SolidBrush brush(color);
    graphics_->FillRectangle(&brush, rect(r));
}

void Canvas::FillRoundRect(Color color, Bounds r, float radius) {
    if (r.W() <= 0 || r.H() <= 0)
        return;
    SolidBrush brush(color);
    GraphicsPath path;
    outline(path, r, radius);
    graphics_->FillPath(&brush, &path);
}

void Canvas::DrawRoundRect(Color color, Bounds r, float radius, float width) {
    Pen pen(color, width);
    GraphicsPath path;
    outline(path, r, radius);
    graphics_->DrawPath(&pen, &path);
}

void Canvas::DrawRect(Color color, Bounds r, float width) {
    Pen pen(color, width);
    graphics_->DrawRectangle(&pen, rect(r));
}

void Canvas::FillCircle(Color color, float x, float y, float radius) {
    SolidBrush brush(color);
    graphics_->FillEllipse(&brush, x - radius, y - radius, radius * 2, radius * 2);
}

void Canvas::DrawLine(Color color, float x, float y, float endX, float endY) {
    Pen pen(color);
    graphics_->DrawLine(&pen, x, y, endX, endY);
}

void Canvas::DrawLabel(TextStyle style, const char *value, Bounds r) {
    const auto label = wide(value);
    Font font(L"Segoe UI", style.size, style.bold ? FontStyleBold : FontStyleRegular, UnitPixel);
    SolidBrush brush(style.color);
    StringFormat format(StringFormat::GenericTypographic());
    format.SetFormatFlags(StringFormatFlagsNoWrap);
    format.SetAlignment(style.align == Align::Center ? StringAlignmentCenter : StringAlignmentNear);
    format.SetLineAlignment(StringAlignmentCenter);
    graphics_->DrawString(label.c_str(), static_cast<int>(label.size()), &font, rect(r), &format,
                          &brush);
}

float Canvas::MeasureText(TextStyle style, const char *value) {
    const auto label = wide(value);
    Font font(L"Segoe UI", style.size, style.bold ? FontStyleBold : FontStyleRegular, UnitPixel);
    RectF measured;
    graphics_->MeasureString(label.c_str(), static_cast<int>(label.size()), &font, PointF{},
                             StringFormat::GenericTypographic(), &measured);
    return measured.Width;
}
}
