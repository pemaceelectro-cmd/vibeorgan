#pragma once

#include "UI/ConsoleController.h"

#include <QComboBox>
#include <QWidget>

#include <optional>
#include <string>
#include <utility>
#include <vector>

class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

namespace vpo::ui {
class JsonFormWidget;

// A drop-down list of {label, value} choices. Refilling it with the same choices keeps the
// user's selection; the first fill selects the saved value.
class ChoiceBox : public QComboBox {
public:
    using Choices = std::vector<std::pair<std::string, std::string>>;
    using QComboBox::QComboBox;
    void setChoices(Choices choices, const std::optional<std::string> &saved);
    std::string value() const;
    void select(const std::string &value);

private:
    Choices choices_;
};

// One settings page. The main window shows the controller's settings snapshots for the
// visible page; pages post their commands to the controller.
class SettingsPageWidget : public QWidget {
    Q_OBJECT
public:
    SettingsPageWidget(ConsoleController &controller, SettingsPage page, const char *title,
                       QWidget *parent = nullptr);
    SettingsPage page() const noexcept { return page_; }
    // The page becomes visible: the next snapshot rereads every field.
    void entered();
    void showSnapshot(std::shared_ptr<const SettingsSnapshot> snapshot);

protected:
    virtual void updatePage(const SettingsSnapshot &snapshot) = 0;
    void post(UiCommand command) { controller_.post(std::move(command)); }
    QPushButton *button(const char *text, std::function<void()> action);
    void setStatus(const std::string &text, bool error = false);
    // Writes the published document to the editor when it changed since it was shown.
    bool documentChanged(const SettingsSnapshot &snapshot) const {
        return snapshot.documentRevision != shownDocument_;
    }
    void showDocument(const SettingsSnapshot &snapshot, JsonFormWidget &form);
    // An import or export dialog; returns an empty path when cancelled.
    std::filesystem::path chooseFile(bool save, const char *title, const char *filter,
                                     const char *suffix);

    ConsoleController &controller_;
    std::shared_ptr<const SettingsSnapshot> snapshot_;
    QWidget *body_ = nullptr; // Page content, below the title.
    QLabel *status_ = nullptr;

private:
    const SettingsPage page_;
    std::uint64_t shownDocument_ = 0;
};

class MidiPage final : public SettingsPageWidget {
public:
    MidiPage(ConsoleController &controller, QWidget *parent = nullptr);

protected:
    void updatePage(const SettingsSnapshot &snapshot) override;

private:
    ChoiceBox *input_, *output_, *target_, *mode_;
    QListWidget *learned_;
    JsonFormWidget *mappings_;
    QPushButton *toggle_, *remove_, *apply_;
    QPlainTextEdit *monitor_;
    QPushButton *learn_, *replace_, *keep_, *cancel_;
    std::vector<std::string> shownLearned_, shownMonitor_;
    bool firstUpdate_ = true;
};

class RegistrationsPage final : public SettingsPageWidget {
public:
    RegistrationsPage(ConsoleController &controller, QWidget *parent = nullptr);

protected:
    void updatePage(const SettingsSnapshot &snapshot) override;

private:
    void refreshButtons();
    QLabel *bank_;
    QPushButton *previous_, *next_, *store_, *recall_, *storeLevel_, *removeLevel_;
    ChoiceBox *piston_, *crescendo_;
    JsonFormWidget *editor_;
};

class AudioPage final : public SettingsPageWidget {
public:
    AudioPage(ConsoleController &controller, QWidget *parent = nullptr);

protected:
    void updatePage(const SettingsSnapshot &snapshot) override;

private:
    void refreshDevices();
    void apply();
    ChoiceBox *driver_, *device_, *keepAwake_;
    QLineEdit *rate_, *buffer_, *left_, *right_, *gain_, *wet_;
    JsonFormWidget *room_;
    QPushButton *toggle_;
};

class OrganPage final : public SettingsPageWidget {
public:
    OrganPage(ConsoleController &controller, QWidget *parent = nullptr);

protected:
    void updatePage(const SettingsSnapshot &snapshot) override;

private:
    void apply();
    ChoiceBox *temperament_;
    QLabel *info_, *path_;
    QLineEdit *pitch_, *transpose_;
    JsonFormWidget *zones_;
    QPushButton *toggle_;
};

class PerformancePage final : public SettingsPageWidget {
public:
    PerformancePage(ConsoleController &controller, QWidget *parent = nullptr);

protected:
    void updatePage(const SettingsSnapshot &snapshot) override;

private:
    std::vector<QLabel *> meters_;
};
}
