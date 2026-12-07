#pragma once

#include "UI/ConsoleTab.h"

namespace vpo::ui {
class SettingsView {
public:
    explicit SettingsView(ConsoleController &controller);
    void Layout(Canvas &canvas);
    void Tick(Canvas &canvas);
    void ChoiceChanged(HWND field);

private:
    struct Choice {
        std::string label;
        std::string value;
    };

    void navigate(Canvas &canvas);
    void build(Canvas &canvas);
    void closeFields();
    void midiPage(Canvas &canvas);
    void performancePage(Canvas &canvas);
    void updatePerformance(const SettingsSnapshot &snapshot);
    void organPage(Canvas &canvas);
    void updateOrgan(const SettingsSnapshot &snapshot);
    void audioPage(Canvas &canvas);
    void updateAudio(const SettingsSnapshot &snapshot);
    void registrationsPage(Canvas &canvas);
    void updateRegistrations(const SettingsSnapshot &snapshot);
    void updateDocument(const SettingsSnapshot &snapshot);
    void updateMidi(const SettingsSnapshot &snapshot);
    void updateChoices(HWND field, std::vector<Choice> choices,
                       const std::optional<std::string> &saved);
    ConsoleButton *button(Canvas &canvas, Rect bounds, std::string text, std::function<void()> action);
    void label(Canvas &canvas, Rect bounds, std::string text, float size = 14);
    HWND field(Canvas &canvas, Rect bounds, bool combo, bool readOnly = false,
               bool singleLine = false);
    std::string selected(HWND field) const;
    void file(Canvas &canvas, bool save);
    void post(UiCommand command) { controller_.post(std::move(command)); }

    ConsoleController &controller_;
    ConsoleTab console_;
    SettingsPage page_ = SettingsPage::Console;
    SettingsPage requested_ = SettingsPage::Console;
    std::vector<HWND> fields_;
    std::map<HWND, std::vector<Choice>> choices_;
    std::shared_ptr<const SettingsSnapshot> snapshot_;
    std::uint64_t shownDocument_ = 0;
    std::vector<std::string> displayedMonitor_;
    HWND editor_ = nullptr, monitor_ = nullptr, input_ = nullptr, output_ = nullptr;
    HWND target_ = nullptr, mode_ = nullptr;
    std::vector<TextView *> meters_;
    HWND rate_ = nullptr, buffer_ = nullptr, left_ = nullptr, right_ = nullptr;
    HWND gain_ = nullptr, wet_ = nullptr, pitch_ = nullptr, transpose_ = nullptr;
    HWND temperament_ = nullptr;
    TextView *organInfo_ = nullptr, *organPath_ = nullptr;
    HWND driver_ = nullptr, device_ = nullptr;
    HWND piston_ = nullptr;
    TextView *bank_ = nullptr;
    ConsoleButton *previous_ = nullptr, *next_ = nullptr;
    ConsoleButton *store_ = nullptr, *recall_ = nullptr;
    TextView *status_ = nullptr;
    ConsoleButton *learn_ = nullptr, *replace_ = nullptr, *keep_ = nullptr, *cancel_ = nullptr;
};
}
