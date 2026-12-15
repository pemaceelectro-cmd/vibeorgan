#pragma once
// Small Qt building blocks for the Studio window: a widget drawn through callbacks, entries
// and sliders with the behaviour of the Tk ones, tables, and dialogs that may refuse to close.
#include <QDialog>
#include <QLineEdit>
#include <QSlider>
#include <QString>
#include <QTreeWidget>

#include <functional>
#include <string>
#include <vector>

class QPainter;

namespace studio::gui {
using Row = std::vector<std::string>;
using Rows = std::vector<Row>;

inline QString q(const std::string& text) {
    return QString::fromStdString(text);
}
inline std::string s(const QString& text) {
    return text.toStdString();
}

// Splits a command reply into its elements, and each element into its own list.
std::vector<std::string> items(const std::string& reply);
Rows rows(const std::string& reply);
// Tcl's number formats, used where the Tk interface formats values.
std::string format(const char* pattern, double value);
double toNumber(const std::string& text, double fallback = 0);
// The shortest text that reads back as the same number, as Tcl prints doubles.
std::string shortest(double value);
bool isNumber(const std::string& text);

// A widget drawn and handled through callbacks.
class Sketch : public QWidget {
    Q_OBJECT

public:
    explicit Sketch(QWidget* parent = nullptr);
    std::function<void(QPainter&)> paint;
    std::function<void(QMouseEvent*)> press, move, release, doubleClick;
    std::function<void(QWheelEvent*)> wheel;
    std::function<void(QKeyEvent*, bool)> key;
    std::function<void()> resized, focusLost;
    QColor background{32, 32, 32};

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseDoubleClickEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
    void keyPressEvent(QKeyEvent*) override;
    void keyReleaseEvent(QKeyEvent*) override;
    void resizeEvent(QResizeEvent*) override;
    void focusOutEvent(QFocusEvent*) override;
};

// A line entry that reports Return and Escape.
class Entry : public QLineEdit {
    Q_OBJECT

public:
    explicit Entry(const QString& text = {}, int characters = 0, QWidget* parent = nullptr);
    std::function<void()> enter, escape;

protected:
    void keyPressEvent(QKeyEvent*) override;
};

// A horizontal slider over a range of real numbers.
class ValueSlider : public QSlider {
    Q_OBJECT

public:
    explicit ValueSlider(double lo = 0, double hi = 1, QWidget* parent = nullptr);
    void setBounds(double lo, double hi, bool integer = false);
    double number() const;
    // Moves the slider without reporting it.
    void setNumber(double value);
    std::function<void(double)> moved;   // while dragging and on clicks or keys
    std::function<void(double)> finished; // when the mouse lets go

private:
    double lo_ = 0, hi_ = 1;
    bool integer_ = false;
    static constexpr int steps = 1000;
};

// A dialog whose close button and Escape key may be refused.
class Dialog : public QDialog {
    Q_OBJECT

public:
    explicit Dialog(QWidget* parent);
    std::function<bool()> closing; // returns false to keep the dialog open

protected:
    void closeEvent(QCloseEvent*) override;
    void reject() override;
};

// A table with headings and one selected row at most.
QTreeWidget* table(const QStringList& columns, const QList<int>& widths);
// Replaces the rows, keeping the selected row index when it still exists.
void fill(QTreeWidget* table, const Rows& rows);
// The selected row index; throws "Select a row first" without one.
int selected(QTreeWidget* table);
bool hasSelection(QTreeWidget* table);
void select(QTreeWidget* table, int row);
Row values(QTreeWidget* table, int row);
}
