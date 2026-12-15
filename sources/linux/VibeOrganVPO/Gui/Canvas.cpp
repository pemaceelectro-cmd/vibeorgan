#include "Canvas.h"

#include <QFont>
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTouchEvent>
#include <QWheelEvent>
#include <QContextMenuEvent>
#include <QPaintEvent>

#include <algorithm>
#include <cmath>

namespace vpo::ui {
namespace {
QRectF toQRect(Bounds r) {
    return {r.L, r.T, r.W(), r.H()};
}

QPainterPath outline(Bounds r, float radius) {
    QPainterPath path;
    const float d = std::min({radius, r.W() * .5f, r.H() * .5f});
    if (d <= 0)
        path.addRect(toQRect(r));
    else
        path.addRoundedRect(toQRect(r), d, d);
    return path;
}

QFont fontFor(const TextStyle &style) {
    QFont result;
    result.setPixelSize(std::max(1, static_cast<int>(std::lround(style.size))));
    result.setBold(style.bold);
    return result;
}
}

void Control::Invalidate() {
    if (canvas_)
        canvas_->Invalidate(mRECT);
}

Canvas::Canvas(float minimumWidth, float minimumHeight, QWidget *parent)
    : QWidget(parent), minimumWidth_(minimumWidth), minimumHeight_(minimumHeight) {
    setAttribute(Qt::WA_AcceptTouchEvents);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
    setFocusPolicy(Qt::ClickFocus);
}

Canvas::~Canvas() {
    // Controls may report released keys to their owner while they go.
    CancelPointers();
}

void Canvas::resizeEvent(QResizeEvent *) {
    // Keep the entire minimum layout visible, even in a small window.
    scale_ = std::max(.01f, std::min({1.f, width() / minimumWidth_, height() / minimumHeight_}));
    width_ = width() / scale_;
    height_ = height() / scale_;
    Q_EMIT resized();
}

void Canvas::SetWindowTitle(const char *title) {
    window()->setWindowTitle(QString::fromUtf8(title));
}

void Canvas::AttachControl(Control *control) {
    controls_.emplace_back(control);
    control->canvas_ = this;
    update();
}

void Canvas::RemoveAllControls() {
    CancelPointers();
    ClearHover();
    controls_.clear();
    update();
}

void Canvas::Invalidate(Bounds r) {
    update(QRect(static_cast<int>(std::floor(r.L * scale_)) - 2,
                 static_cast<int>(std::floor(r.T * scale_)) - 2,
                 static_cast<int>(std::ceil(r.W() * scale_)) + 5,
                 static_cast<int>(std::ceil(r.H() * scale_)) + 5));
}

void Canvas::paintEvent(QPaintEvent *event) {
    QPainter painter(this);
    painter_ = &painter;
    painter.fillRect(event->rect(), QColor(12, 12, 12));
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);
    painter.scale(scale_, scale_);
    const QRectF dirty = QRectF(event->rect()).adjusted(-2, -2, 2, 2);
    for (const auto &control : controls_) {
        const auto &r = control->mRECT;
        if (QRectF(r.L * scale_, r.T * scale_, r.W() * scale_, r.H() * scale_).intersects(dirty))
            control->Draw(*this);
    }
    painter_ = nullptr;
}

Control *Canvas::hit(float x, float y) const {
    for (auto it = controls_.rbegin(); it != controls_.rend(); ++it)
        if (!(*it)->ignore_ && (*it)->mRECT.Contains(x, y))
            return it->get();
    return nullptr;
}

void Canvas::pointerDown(PointerId id, QPointF p) {
    cancelPointer(id);
    const float x = p.x() / scale_, y = p.y() / scale_;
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

void Canvas::pointerMove(PointerId id, QPointF p) {
    const float x = p.x() / scale_, y = p.y() / scale_;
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

void Canvas::pointerUp(PointerId id, QPointF p) {
    const auto found = captured_.find(id);
    if (found == captured_.end())
        return;
    auto *control = found->second;
    captured_.erase(found);
    control->OnMouseUp(p.x() / scale_, p.y() / scale_, {id});
}

void Canvas::cancelPointer(PointerId id) {
    const auto found = captured_.find(id);
    if (found == captured_.end())
        return;
    auto *control = found->second;
    captured_.erase(found);
    control->OnTouchCancelled(0, 0, {id});
}

void Canvas::CancelPointers() {
    while (!captured_.empty())
        cancelPointer(captured_.begin()->first);
}

void Canvas::ClearHover() {
    if (hover_)
        hover_->OnMouseOut();
    hover_ = nullptr;
}

bool Canvas::event(QEvent *event) {
    switch (event->type()) {
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd: {
        auto *touch = static_cast<QTouchEvent *>(event);
        for (const auto &point : touch->points()) {
            const PointerId id = static_cast<PointerId>(point.id()) + 1;
            switch (point.state()) {
            case QEventPoint::Pressed:
                pointerDown(id, point.position());
                break;
            case QEventPoint::Updated:
                pointerMove(id, point.position());
                break;
            case QEventPoint::Released:
                pointerUp(id, point.position());
                break;
            default:
                break;
            }
        }
        event->accept();
        return true;
    }
    case QEvent::TouchCancel:
        for (auto it = captured_.begin(); it != captured_.end();) {
            const auto id = (it++)->first;
            if (id != 0)
                cancelPointer(id);
        }
        event->accept();
        return true;
    case QEvent::WindowDeactivate:
        CancelPointers();
        break;
    default:
        break;
    }
    return QWidget::event(event);
}

void Canvas::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton &&
        event->source() == Qt::MouseEventNotSynthesized)
        pointerDown(0, event->position());
}

void Canvas::mouseMoveEvent(QMouseEvent *event) {
    if (event->source() == Qt::MouseEventNotSynthesized)
        pointerMove(0, event->position());
}

void Canvas::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton &&
        event->source() == Qt::MouseEventNotSynthesized)
        pointerUp(0, event->position());
}

void Canvas::leaveEvent(QEvent *) {
    ClearHover();
}

void Canvas::focusOutEvent(QFocusEvent *) {
    // A menu or dialog took the input: never leave a key held.
    CancelPointers();
}

void Canvas::wheelEvent(QWheelEvent *event) {
    const float x = event->position().x() / scale_, y = event->position().y() / scale_;
    const float delta = event->angleDelta().y() / 120.f;
    if (delta != 0)
        if (auto *control = hit(x, y))
            control->OnMouseWheel(x, y, {0}, delta);
}

void Canvas::contextMenuEvent(QContextMenuEvent *event) {
    auto *control = hit(event->pos().x() / scale_, event->pos().y() / scale_);
    if (!control || !control->contextMenu_)
        return;
    CancelPointers();
    ClearHover();
    // The menu runs a modal loop in which the display timer may rebuild the controls.
    const auto handler = control->contextMenu_;
    handler(event->globalPos());
}

void Canvas::Gradient(Bounds r, Color top, Color bottom, float radius) {
    if (r.W() <= 0 || r.H() <= 0)
        return;
    QLinearGradient gradient(0, r.T, 0, r.B);
    gradient.setColorAt(0, top);
    gradient.setColorAt(1, bottom);
    painter_->fillPath(outline(r, radius), gradient);
}

void Canvas::FillRect(Color color, Bounds r) {
    painter_->fillRect(toQRect(r), color);
}

void Canvas::FillRoundRect(Color color, Bounds r, float radius) {
    if (r.W() <= 0 || r.H() <= 0)
        return;
    painter_->fillPath(outline(r, radius), color);
}

void Canvas::DrawRoundRect(Color color, Bounds r, float radius, float width) {
    painter_->strokePath(outline(r, radius), QPen(color, width));
}

void Canvas::DrawRect(Color color, Bounds r, float width) {
    painter_->strokePath(outline(r, 0), QPen(color, width));
}

void Canvas::FillCircle(Color color, float x, float y, float radius) {
    painter_->setPen(Qt::NoPen);
    painter_->setBrush(color);
    painter_->drawEllipse(QPointF(x, y), radius, radius);
    painter_->setBrush(Qt::NoBrush);
}

void Canvas::DrawLine(Color color, float x, float y, float endX, float endY) {
    painter_->setPen(QPen(color, 1));
    painter_->drawLine(QPointF(x, y), QPointF(endX, endY));
}

void Canvas::DrawLabel(TextStyle style, const char *value, Bounds r) {
    painter_->setFont(fontFor(style));
    painter_->setPen(style.color);
    const auto align = (style.align == Align::Center ? Qt::AlignHCenter : Qt::AlignLeft) |
                       Qt::AlignVCenter | Qt::TextSingleLine;
    painter_->drawText(toQRect(r), static_cast<int>(align), QString::fromUtf8(value));
}

float Canvas::MeasureText(TextStyle style, const char *value) {
    return static_cast<float>(QFontMetricsF(fontFor(style)).horizontalAdvance(QString::fromUtf8(value)));
}
}
