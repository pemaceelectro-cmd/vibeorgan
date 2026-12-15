#pragma once

#include "UI/JsonForm.h"

#include <QWidget>

#include <optional>
#include <string>
#include <utility>
#include <vector>

class QComboBox;
class QGridLayout;
class QPlainTextEdit;
class QScrollArea;
class QStackedWidget;

namespace vpo::ui {
// A JSON document edited either as fields (UI/JsonForm) or as raw text ("Edit as JSON").
// With elements, the document is an array of objects (the VibeVerb zones) and a drop-down
// list selects the object shown; edits of every object are kept in a working copy.
class JsonFormWidget : public QWidget {
    Q_OBJECT
public:
    JsonFormWidget(bool elements, QWidget *parent = nullptr);

    // Shows a document published by the controller. A different document resets the element.
    void setDocument(const std::string &document);
    // The edited document. Throws std::invalid_argument naming a field that is not valid.
    std::string document() const;
    // Switches between fields and raw text. Throws when the current fields are not valid.
    void toggleRaw();
    bool raw() const noexcept { return raw_; }
    // The raw editor only (MIDI mappings): there is no form.
    void setRawOnly();
    QPlainTextEdit *editor() const noexcept { return editor_; }

Q_SIGNALS:
    void failed(const QString &message);

private:
    void rebuild();
    std::vector<FormEntry> values() const;
    void selectElement(int index);

    const bool elements_;
    bool raw_ = false;
    bool rawOnly_ = false;
    std::string document_; // Working copy, including edits of other elements.
    int element_ = -1;
    QStackedWidget *stack_ = nullptr;
    QComboBox *selector_ = nullptr;
    QScrollArea *scroll_ = nullptr;
    QWidget *form_ = nullptr;
    QPlainTextEdit *editor_ = nullptr;
    std::vector<std::pair<FormEntry, QWidget *>> fields_;
};
}
