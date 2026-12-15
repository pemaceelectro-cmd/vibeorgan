#include "JsonFormWidget.h"

#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <stdexcept>

namespace vpo::ui {
JsonFormWidget::JsonFormWidget(bool elements, QWidget *parent)
    : QWidget(parent), elements_(elements) {
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    if (elements_) {
        selector_ = new QComboBox;
        layout->addWidget(selector_);
        connect(selector_, &QComboBox::activated, this, [this](int index) { selectElement(index); });
    }
    stack_ = new QStackedWidget;
    scroll_ = new QScrollArea;
    scroll_->setWidgetResizable(true);
    scroll_->setFrameShape(QFrame::NoFrame);
    editor_ = new QPlainTextEdit;
    editor_->setLineWrapMode(QPlainTextEdit::NoWrap);
    QFont mono("Monospace");
    mono.setStyleHint(QFont::TypeWriter);
    editor_->setFont(mono);
    stack_->addWidget(scroll_);
    stack_->addWidget(editor_);
    layout->addWidget(stack_, 1);
}

void JsonFormWidget::setRawOnly() {
    rawOnly_ = raw_ = true;
    stack_->setCurrentWidget(editor_);
}

void JsonFormWidget::setDocument(const std::string &document) {
    if (document != document_)
        element_ = elements_ ? 0 : -1;
    document_ = document;
    editor_->setPlainText(QString::fromStdString(document));
    rebuild();
}

std::vector<FormEntry> JsonFormWidget::values() const {
    std::vector<FormEntry> result;
    for (const auto &[entry, widget] : fields_) {
        auto value = entry;
        if (entry.kind == FormEntry::Kind::Choice) {
            const auto index = static_cast<QComboBox *>(widget)->currentIndex();
            if (index >= 0 && static_cast<std::size_t>(index) < entry.choices.size())
                value.text = entry.choices[static_cast<std::size_t>(index)].second;
        } else {
            value.text = static_cast<QLineEdit *>(widget)->text().toStdString();
        }
        result.push_back(std::move(value));
    }
    return result;
}

std::string JsonFormWidget::document() const {
    if (!raw_ && !document_.empty())
        return applyForm(document_, values(), element_);
    return editor_->toPlainText().toStdString();
}

void JsonFormWidget::toggleRaw() {
    if (rawOnly_)
        return;
    const auto current = document();
    raw_ = !raw_;
    document_ = current;
    editor_->setPlainText(QString::fromStdString(current));
    rebuild();
}

void JsonFormWidget::selectElement(int index) {
    if (index == element_)
        return;
    try {
        document_ = applyForm(document_, values(), element_);
    } catch (const std::exception &failure) {
        const QSignalBlocker block(selector_);
        selector_->setCurrentIndex(element_);
        Q_EMIT failed(QString::fromStdString(failure.what()));
        return;
    }
    element_ = index;
    rebuild();
}

// One label and field per setting, in two columns; lists of numbers take a whole row.
void JsonFormWidget::rebuild() {
    fields_.clear();
    if (form_) {
        scroll_->takeWidget();
        form_->deleteLater();
        form_ = nullptr;
    }
    stack_->setCurrentWidget(raw_ ? static_cast<QWidget *>(editor_) : scroll_);
    if (selector_)
        selector_->setVisible(!raw_);
    if (raw_ || document_.empty())
        return;
    std::vector<FormEntry> entries;
    try {
        if (elements_) {
            const auto names = formElementNames(document_);
            const QSignalBlocker block(selector_);
            selector_->clear();
            for (const auto &name : names)
                selector_->addItem(QString::fromStdString(name));
            if (names.empty())
                return;
            element_ = std::clamp(element_, 0, static_cast<int>(names.size()) - 1);
            selector_->setCurrentIndex(element_);
        }
        entries = formEntries(document_, element_);
    } catch (const std::exception &failure) {
        Q_EMIT failed(QString::fromStdString(failure.what()));
        return;
    }
    form_ = new QWidget;
    auto *grid = new QGridLayout(form_);
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(3, 1);
    const auto field = [this](const FormEntry &entry) -> QWidget * {
        if (entry.kind == FormEntry::Kind::Choice) {
            auto *combo = new QComboBox;
            int index = -1;
            for (std::size_t i = 0; i < entry.choices.size(); ++i) {
                combo->addItem(QString::fromStdString(entry.choices[i].first));
                if (entry.choices[i].second == entry.text)
                    index = static_cast<int>(i);
            }
            combo->setCurrentIndex(index);
            return combo;
        }
        auto *edit = new QLineEdit(QString::fromStdString(entry.text));
        edit->setReadOnly(entry.readOnly);
        return edit;
    };
    int row = 0, column = 0;
    for (const auto &entry : entries) {
        if (entry.kind == FormEntry::Kind::NumberList)
            continue;
        auto *widget = field(entry);
        grid->addWidget(new QLabel(QString::fromStdString(entry.label)), row, column * 2);
        grid->addWidget(widget, row, column * 2 + 1);
        fields_.emplace_back(entry, widget);
        if (++column == 2) {
            column = 0;
            ++row;
        }
    }
    if (column)
        ++row;
    for (const auto &entry : entries) {
        if (entry.kind != FormEntry::Kind::NumberList)
            continue;
        auto *widget = field(entry);
        grid->addWidget(new QLabel(QString::fromStdString(entry.label)), row, 0);
        grid->addWidget(widget, row++, 1, 1, 3);
        fields_.emplace_back(entry, widget);
    }
    grid->setRowStretch(row, 1);
    scroll_->setWidget(form_);
}
}
