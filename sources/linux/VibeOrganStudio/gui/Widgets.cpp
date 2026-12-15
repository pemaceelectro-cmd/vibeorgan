#include "Widgets.h"

#include "CommandList.h"

#include <QCloseEvent>
#include <QHeaderView>
#include <QKeyEvent>
#include <QPainter>

#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace studio::gui {
std::vector<std::string> items(const std::string& reply) {
    return splitList(reply);
}

Rows rows(const std::string& reply) {
    Rows out;
    for (const auto& item : splitList(reply))
        out.push_back(splitList(item));
    return out;
}

std::string format(const char* pattern, double value) {
    char buffer[64];
    std::snprintf(buffer, sizeof(buffer), pattern, value);
    return buffer;
}

std::string shortest(double value) {
    if (!std::isfinite(value))
        return format("%g", value);
    for (int digits = 1; digits <= 17; ++digits) {
        char buffer[64];
        std::snprintf(buffer, sizeof(buffer), "%.*g", digits, value);
        if (std::strtod(buffer, nullptr) == value)
            return buffer;
    }
    return format("%.17g", value);
}

bool isNumber(const std::string& text) {
    if (text.empty())
        return false;
    char* end = nullptr;
    const double value = std::strtod(text.c_str(), &end);
    while (end && *end == ' ')
        ++end;
    return end && *end == 0 && std::isfinite(value);
}

double toNumber(const std::string& text, double fallback) {
    return isNumber(text) ? std::strtod(text.c_str(), nullptr) : fallback;
}

Sketch::Sketch(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_OpaquePaintEvent);
}

void Sketch::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), background);
    painter.setRenderHint(QPainter::Antialiasing);
    if (paint)
        paint(painter);
}

void Sketch::mousePressEvent(QMouseEvent* event) {
    if (press)
        press(event);
}

void Sketch::mouseMoveEvent(QMouseEvent* event) {
    if (move)
        move(event);
}

void Sketch::mouseReleaseEvent(QMouseEvent* event) {
    if (release)
        release(event);
}

void Sketch::mouseDoubleClickEvent(QMouseEvent* event) {
    if (doubleClick)
        doubleClick(event);
    else if (press)
        press(event);
}

void Sketch::wheelEvent(QWheelEvent* event) {
    if (wheel)
        wheel(event);
    else
        QWidget::wheelEvent(event);
}

void Sketch::keyPressEvent(QKeyEvent* event) {
    if (key)
        key(event, true);
    else
        QWidget::keyPressEvent(event);
}

void Sketch::keyReleaseEvent(QKeyEvent* event) {
    if (key)
        key(event, false);
    else
        QWidget::keyReleaseEvent(event);
}

void Sketch::resizeEvent(QResizeEvent*) {
    if (resized)
        resized();
}

void Sketch::focusOutEvent(QFocusEvent*) {
    if (focusLost)
        focusLost();
}

Entry::Entry(const QString& text, int characters, QWidget* parent) : QLineEdit(text, parent) {
    if (characters > 0)
        setFixedWidth(fontMetrics().horizontalAdvance('0') * characters + 16);
}

void Entry::keyPressEvent(QKeyEvent* event) {
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && enter) {
        enter();
        return;
    }
    if (event->key() == Qt::Key_Escape && escape) {
        escape();
        return;
    }
    QLineEdit::keyPressEvent(event);
}

ValueSlider::ValueSlider(double lo, double hi, QWidget* parent) : QSlider(Qt::Horizontal, parent) {
    setBounds(lo, hi);
    connect(this, &QSlider::valueChanged, this, [this] {
        if (moved && !signalsBlocked())
            moved(number());
    });
    connect(this, &QSlider::sliderReleased, this, [this] {
        if (finished)
            finished(number());
    });
}

void ValueSlider::setBounds(double lo, double hi, bool integer) {
    lo_ = lo;
    hi_ = hi > lo ? hi : lo + 1;
    integer_ = integer;
    const QSignalBlocker blocker(this);
    if (integer_) {
        setRange(static_cast<int>(std::lround(lo_)), static_cast<int>(std::lround(hi_)));
        setSingleStep(1);
        setPageStep(1);
    } else {
        setRange(0, steps);
        setSingleStep(10);
        setPageStep(100);
    }
}

double ValueSlider::number() const {
    if (integer_)
        return value();
    return lo_ + (hi_ - lo_) * value() / steps;
}

void ValueSlider::setNumber(double v) {
    const QSignalBlocker blocker(this);
    if (integer_)
        setValue(static_cast<int>(std::lround(v)));
    else
        setValue(static_cast<int>(std::lround((v - lo_) / (hi_ - lo_) * steps)));
}

Dialog::Dialog(QWidget* parent) : QDialog(parent) {
    setAttribute(Qt::WA_DeleteOnClose);
}

void Dialog::closeEvent(QCloseEvent* event) {
    if (closing && !closing()) {
        event->ignore();
        return;
    }
    QDialog::closeEvent(event);
}

void Dialog::reject() {
    if (closing && !closing())
        return;
    QDialog::reject();
}

QTreeWidget* table(const QStringList& columns, const QList<int>& widths) {
    auto* tree = new QTreeWidget;
    tree->setColumnCount(columns.size());
    tree->setHeaderLabels(columns);
    tree->setRootIsDecorated(false);
    tree->setItemsExpandable(false);
    tree->setUniformRowHeights(true);
    tree->setAlternatingRowColors(true);
    tree->setSelectionMode(QAbstractItemView::SingleSelection);
    tree->setAllColumnsShowFocus(true);
    for (int i = 0; i < widths.size() && i < columns.size(); ++i)
        tree->setColumnWidth(i, widths[i]);
    tree->header()->setStretchLastSection(true);
    tree->header()->setSectionsMovable(false);
    return tree;
}

void fill(QTreeWidget* tree, const Rows& data) {
    const int previous = hasSelection(tree) ? tree->indexOfTopLevelItem(tree->selectedItems()[0])
                                            : -1;
    tree->clear();
    QList<QTreeWidgetItem*> created;
    for (const auto& row : data) {
        QStringList texts;
        for (const auto& cell : row)
            texts << q(cell);
        created << new QTreeWidgetItem(texts);
    }
    tree->addTopLevelItems(created);
    if (previous >= 0 && previous < tree->topLevelItemCount())
        select(tree, previous);
}

bool hasSelection(QTreeWidget* tree) {
    return !tree->selectedItems().isEmpty();
}

int selected(QTreeWidget* tree) {
    if (!hasSelection(tree))
        throw std::runtime_error("Select a row first");
    return tree->indexOfTopLevelItem(tree->selectedItems()[0]);
}

void select(QTreeWidget* tree, int row) {
    if (auto* item = tree->topLevelItem(row)) {
        tree->setCurrentItem(item);
        item->setSelected(true);
        tree->scrollToItem(item);
    }
}

Row values(QTreeWidget* tree, int row) {
    Row out;
    if (auto* item = tree->topLevelItem(row))
        for (int i = 0; i < item->columnCount(); ++i)
            out.push_back(s(item->text(i)));
    return out;
}
}
