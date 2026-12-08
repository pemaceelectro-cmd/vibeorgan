#pragma once

#include "UI/ConsoleTab.h"
#include "UI/JsonForm.h"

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
    HWND child(Canvas &canvas, const wchar_t *type, DWORD style, Rect bounds);
    // Native forms for the VibeVerb room and zones. "Edit as JSON" shows the raw editor.
    bool formPage() const {
        return page_ == SettingsPage::Audio || page_ == SettingsPage::Organ;
    }
    void editor(Canvas &canvas, Rect bounds);
    void rebuildForm();
    std::vector<FormEntry> formValues() const;
    std::string currentDocument() const;
    void selectZone();
    ConsoleButton *advancedButton(Canvas &canvas, Rect bounds);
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
    Canvas *canvas_ = nullptr;
    bool advanced_ = false;          // Raw JSON editor instead of the native form or list.
    bool toggleRequested_ = false;   // Rebuilt from Tick, never inside a control handler.
    Rect formArea_{};
    std::string formDocument_;       // Working copy, including edits of other zones.
    int formElement_ = -1;
    std::vector<HWND> formWindows_;
    std::vector<std::pair<FormEntry, HWND>> formFields_;
    HWND zone_ = nullptr, learned_ = nullptr, crescendo_ = nullptr;
    ConsoleButton *storeLevel_ = nullptr, *removeLevel_ = nullptr;
    HWND target_ = nullptr, mode_ = nullptr;
    std::vector<TextView *> meters_;
    HWND rate_ = nullptr, buffer_ = nullptr, left_ = nullptr, right_ = nullptr;
    HWND gain_ = nullptr, wet_ = nullptr, pitch_ = nullptr, transpose_ = nullptr;
    HWND temperament_ = nullptr;
    TextView *organInfo_ = nullptr, *organPath_ = nullptr;
    HWND driver_ = nullptr, device_ = nullptr;
    ConsoleButton *driverPanel_ = nullptr;
    // PortAudio index of the selected device when its driver has a settings window.
    std::optional<int> panelDevice() const;
    // Keeps the Driver and Device lists consistent after the user changes one of them.
    void syncAudioChoices(HWND changed);
    HWND piston_ = nullptr;
    TextView *bank_ = nullptr;
    ConsoleButton *previous_ = nullptr, *next_ = nullptr;
    ConsoleButton *store_ = nullptr, *recall_ = nullptr;
    TextView *status_ = nullptr;
    ConsoleButton *learn_ = nullptr, *replace_ = nullptr, *keep_ = nullptr, *cancel_ = nullptr;
};
}
