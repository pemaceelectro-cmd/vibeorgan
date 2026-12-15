#include "UI/SettingsView.h"

#include "PitchResampler.h"

#include <commdlg.h>

#include <algorithm>
#include <array>
#include <iomanip>
#include <sstream>

namespace vpo::ui {
namespace {
std::wstring wide(const std::string &text) {
    const auto size = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                          nullptr, 0);
    std::wstring result(size, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), size);
    return result;
}

std::string read(HWND field) {
    const auto size = GetWindowTextLengthW(field);
    std::wstring value(size + 1, L'\0');
    const int count = GetWindowTextW(field, value.data(), size + 1);
    const auto bytes = WideCharToMultiByte(CP_UTF8, 0, value.data(), count, nullptr, 0,
                                           nullptr, nullptr);
    std::string result(bytes, '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), count, result.data(), bytes, nullptr, nullptr);
    return result;
}

void write(HWND field, const std::string &text) {
    std::wstring value;
    for (const auto c : wide(text)) {
        if (c == L'\n' && (value.empty() || value.back() != L'\r'))
            value += L'\r';
        value += c;
    }
    SetWindowTextW(field, value.c_str());
}

std::optional<std::string> port(std::string selected) {
    return selected.empty() ? std::nullopt : std::make_optional(std::move(selected));
}
}

SettingsView::SettingsView(ConsoleController &controller)
    : controller_(controller), console_(controller, [this](Canvas &canvas) { navigate(canvas); }) {}

void SettingsView::navigate(Canvas &canvas) {
    constexpr std::array names{"Console", "MIDI Settings", "Registrations", "Audio Settings", "Organ Settings", "Performance"};
    const float top = canvas.Height();
    const float width = canvas.Width();
    canvas.AttachControl(new Backdrop({0, top, width, top + Canvas::navigationHeight}, {}, {},
                                      {}, {4, top, width - 4, top + Canvas::navigationHeight}));
    const float step = (width - 14) / names.size();
    for (std::size_t i = 0; i < names.size(); ++i) {
        const auto page = static_cast<SettingsPage>(i);
        const float left = 7 + i * step;
        auto *tab = new ConsoleButton({left, top + 3, left + step - 4, top + 35}, names[i],
                                      ButtonStyle::Action, 14,
                                      [this, page] { requested_ = page; });
        tab->SetLit(page == page_);
        canvas.AttachControl(tab);
    }
}

void SettingsView::closeFields() {
    choices_.clear();
    displayedMonitor_.clear();
    for (auto window : formWindows_)
        DestroyWindow(window);
    formWindows_.clear();
    formFields_.clear();
    for (auto field : fields_)
        DestroyWindow(field);
    fields_.clear();
    editor_ = monitor_ = input_ = output_ = target_ = mode_ = nullptr;
    zone_ = learned_ = crescendo_ = nullptr;
}

void SettingsView::Layout(Canvas &canvas) {
    std::string draft;
    if (editor_) {
        try {
            draft = currentDocument();
        } catch (const std::exception &) {
            draft = read(editor_);
        }
    }
    const auto revision = shownDocument_;
    const auto element = formElement_;
    build(canvas);
    if (editor_ && revision && revision == shownDocument_) {
        write(editor_, draft);
        formDocument_ = draft;
        formElement_ = element;
        rebuildForm();
    }
}

void SettingsView::build(Canvas &canvas) {
    canvas_ = &canvas;
    closeFields();
    shownDocument_ = 0;
    if (page_ == SettingsPage::Console) {
        console_.Layout(canvas);
        return;
    }
    canvas.RemoveAllControls();
    canvas.AttachControl(new Backdrop({0, 0, canvas.Width(), canvas.Height()}, {}, {}, {}, {}));
    navigate(canvas);
    if (page_ == SettingsPage::Midi)
        midiPage(canvas);
    else if (page_ == SettingsPage::Registrations)
        registrationsPage(canvas);
    else if (page_ == SettingsPage::Audio)
        audioPage(canvas);
    else if (page_ == SettingsPage::Organ)
        organPage(canvas);
    else
        performancePage(canvas);
    if (snapshot_ && snapshot_->page == page_) {
        if (page_ == SettingsPage::Midi)
            updateMidi(*snapshot_);
        else if (page_ == SettingsPage::Registrations)
            updateRegistrations(*snapshot_);
        else if (page_ == SettingsPage::Audio)
            updateAudio(*snapshot_);
        else if (page_ == SettingsPage::Organ)
            updateOrgan(*snapshot_);
        else
            updatePerformance(*snapshot_);
    }
}

void SettingsView::Tick(Canvas &canvas) {
    if (requested_ != page_) {
        page_ = requested_;
        snapshot_.reset();
        post(ViewSettings{page_});
        build(canvas);
    }
    if (page_ == SettingsPage::Console) {
        console_.Tick(canvas);
        return;
    }
    if (toggleRequested_) {
        toggleRequested_ = false;
        std::string document;
        try {
            document = currentDocument();
        } catch (const std::exception &failure) {
            status_->SetText(failure.what(), TextView::Tone::Error);
            return;
        }
        advanced_ = !advanced_;
        const auto element = formElement_;
        build(canvas);
        if (editor_) {
            write(editor_, document);
            formDocument_ = document;
            formElement_ = element;
            rebuildForm();
        }
        return;
    }
    auto latest = controller_.settingsSnapshot();
    if (latest && latest->page == page_ && latest != snapshot_) {
        snapshot_ = std::move(latest);
        if (page_ == SettingsPage::Midi)
            updateMidi(*snapshot_);
        else if (page_ == SettingsPage::Registrations)
            updateRegistrations(*snapshot_);
        else if (page_ == SettingsPage::Audio)
            updateAudio(*snapshot_);
        else if (page_ == SettingsPage::Organ)
            updateOrgan(*snapshot_);
        else
            updatePerformance(*snapshot_);
    }
}

void SettingsView::ChoiceChanged(HWND field) {
    if (!snapshot_)
        return;
    // A new driver rebuilds the device list; a device of another driver falls back to
    // "Default output" because updateChoices keeps only a selection that is still listed.
    if (page_ == SettingsPage::Audio && field == driver_)
        updateAudio(*snapshot_);
    if (page_ == SettingsPage::Audio && field == device_)
        driverPanel_->SetActive(panelDevice().has_value());
    if (page_ == SettingsPage::Registrations && (field == piston_ || field == crescendo_))
        updateRegistrations(*snapshot_);
    if (page_ == SettingsPage::Organ && field == zone_)
        selectZone();
    // A temperament takes effect when it is chosen, with the other organ fields.
    if (page_ == SettingsPage::Organ && field == temperament_)
        applyOrgan();
}

void SettingsView::applyOrgan() {
    const auto mode = selected(temperament_);
    if (mode.empty())
        return;
    try {
        post(ApplyOrganSettings{"{\"a4_hz\":" + read(pitch_) +
                                ",\"transpose\":" + read(transpose_) +
                                ",\"zones\":" + currentDocument() + "}", std::stoi(mode)});
    } catch (const std::exception &failure) {
        status_->SetText(failure.what(), TextView::Tone::Error);
    }
}

ConsoleButton *SettingsView::button(Canvas &canvas, Rect bounds, std::string text,
                                    std::function<void()> action) {
    auto *control = new ConsoleButton(toBounds(bounds), std::move(text), ButtonStyle::Action,
                                      13, std::move(action));
    canvas.AttachControl(control);
    return control;
}

void SettingsView::label(Canvas &canvas, Rect bounds, std::string text, float size) {
    canvas.AttachControl(new TextView(toBounds(bounds), std::move(text), size, TextView::Tone::Title));
}

HWND SettingsView::field(Canvas &canvas, Rect r, bool combo, bool readOnly, bool singleLine) {
    const auto px = [&](float n) { return static_cast<int>(n * canvas.Scale()); };
    const DWORD editStyle = singleLine ? ES_AUTOHSCROLL
                                       : ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL | ES_WANTRETURN;
    const DWORD style = combo ? CBS_DROPDOWNLIST | WS_VSCROLL
                              : editStyle | (readOnly ? ES_READONLY : 0);
    const auto child = CreateWindowExW(WS_EX_CLIENTEDGE, combo ? L"COMBOBOX" : L"EDIT", nullptr,
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | style, px(r.l), px(r.t),
                                      px(r.r - r.l), px(combo ? 260 : r.b - r.t),
                                      canvas.GetWindow(), nullptr, GetModuleHandleW(nullptr), nullptr);
    SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
    if (!combo)
        SendMessageW(child, EM_SETLIMITTEXT, 4 * 1024 * 1024, 0);
    fields_.push_back(child);
    return child;
}

std::string SettingsView::selected(HWND field) const {
    const auto index = SendMessageW(field, CB_GETCURSEL, 0, 0);
    const auto found = choices_.find(field);
    if (found == choices_.end() || index < 0 || static_cast<std::size_t>(index) >= found->second.size())
        return {};
    return found->second[index].value;
}

void SettingsView::updateChoices(HWND field, std::vector<Choice> choices,
                                 const std::optional<std::string> &saved) {
    auto &previous = choices_[field];
    if (previous.size() == choices.size() &&
        std::equal(previous.begin(), previous.end(), choices.begin(), [](const auto &a, const auto &b) {
            return a.label == b.label && a.value == b.value;
        }))
        return;
    const auto value = previous.empty() ? saved.value_or("") : selected(field);
    int index = 0;
    SendMessageW(field, CB_RESETCONTENT, 0, 0);
    for (std::size_t i = 0; i < choices.size(); ++i) {
        SendMessageW(field, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(wide(choices[i].label).c_str()));
        if (choices[i].value == value)
            index = static_cast<int>(i);
    }
    previous = std::move(choices);
    SendMessageW(field, CB_SETCURSEL, index, 0);
}

void SettingsView::midiPage(Canvas &g) {
    const float w = g.Width(), h = g.Height(), middle = w * .56f;
    label(g, {14, 8, w - 14, 40}, "MIDI Settings", 20);
    label(g, {14, 45, 80, 72}, "Input");
    input_ = field(g, {82, 45, w * .42f, 73}, true);
    label(g, {w * .43f, 45, w * .51f, 72}, "Output");
    output_ = field(g, {w * .51f, 45, w - 118, 73}, true);
    button(g, {w - 110, 42, w - 14, 74}, "Set ports", [this] {
        post(SelectMidiPorts{port(selected(input_)), port(selected(output_))});
    });
    label(g, {14, 80, middle - 8, 110}, advanced_ ? "Keyboard assignments, mappings and feedback"
                                                  : "Learned assignments");
    label(g, {middle + 8, 80, w - 14, 110}, "MIDI monitor");
    editor(g, {14, 111, middle - 8, h - 143});
    if (!advanced_) {
        learned_ = child(g, L"LISTBOX", WS_TABSTOP | WS_VSCROLL | LBS_NOINTEGRALHEIGHT | LBS_NOTIFY,
                         {14, 111, middle - 8, h - 143});
        fields_.push_back(learned_);
    }
    monitor_ = field(g, {middle + 8, 111, w - 14, h - 143}, false, true);
    float x = 14;
    const auto action = [&](float width, const char *text, std::function<void()> fn) {
        button(g, {x, h - 137, x + width, h - 104}, text, std::move(fn));
        x += width + 6;
    };
    if (advanced_) {
        action(106, "Apply mappings", [this] { post(ApplyMidiSettings{read(editor_)}); });
    } else {
        action(106, "Remove", [this] {
            const auto index = SendMessageW(learned_, LB_GETCURSEL, 0, 0);
            if (index >= 0)
                post(RemoveLearnedBinding{static_cast<std::size_t>(index)});
        });
    }
    action(98, "Import profile", [this, &g] { file(g, false); });
    action(98, "Export profile", [this, &g] { file(g, true); });
    const auto toggleWidth = middle - 8 - x;
    if (toggleWidth >= 60)
        advancedButton(g, {x, h - 137, middle - 8, h - 104});
    x = middle + 8;
    action(82, "Clear", [this] { post(MonitorCommand{false}); });
    action(112, "Resend feedback", [this] { post(MonitorCommand{true}); });

    label(g, {14, h - 96, 93, h - 66}, "MIDI Learn");
    target_ = field(g, {96, h - 95, w * .45f, h - 66}, true);
    mode_ = field(g, {w * .46f, h - 95, w * .64f, h - 66}, true);
    updateChoices(mode_, {{"Keyboard", "0"}, {"Activation", "1"}, {"Deactivation", "2"},
                          {"Toggle", "3"}, {"Continuous", "4"}}, {});
    learn_ = new ConsoleButton({w * .65f, h - 98, w * .77f, h - 65}, "Learn",
                               ButtonStyle::Action, 13, [this] {
        const auto target = selected(target_);
        const auto mode = selected(mode_);
        if (snapshot_ && !target.empty() && !mode.empty()) {
            const auto &entry = snapshot_->targets.at(std::stoul(target));
            post(MidiLearnRequest{entry.second, static_cast<MidiLearnMode>(std::stoi(mode))});
        }
    });
    g.AttachControl(learn_);
    const auto decision = [&](float l, float r, const char *name, MidiLearnDecision value) {
        auto *control = new ConsoleButton({l, h - 58, r, h - 25}, name, ButtonStyle::Action,
                                          13, [this, value] { post(value); });
        g.AttachControl(control);
        return control;
    };
    replace_ = decision(14, 132, "Replace conflicts", MidiLearnDecision::Replace);
    keep_ = decision(138, 245, "Keep both", MidiLearnDecision::Keep);
    cancel_ = decision(251, 345, "Cancel learn", MidiLearnDecision::Cancel);
    status_ = new TextView({14, h - 24, w - 14, h - 1}, "", 13, TextView::Tone::Normal);
    g.AttachControl(status_);
    for (auto *control : {learn_, replace_, keep_, cancel_})
        control->SetActive(false);
}

void SettingsView::updateMidi(const SettingsSnapshot &s) {
    const auto endpoints = [](const auto &available, const auto &saved, const char *any) {
        std::vector<Choice> items{{any, ""}};
        bool availableSaved = false;
        for (const auto &endpoint : available) {
            items.push_back({endpoint.name, endpoint.id});
            availableSaved |= saved == endpoint.id;
        }
        if (saved && !availableSaved)
            items.push_back({"Unavailable: " + *saved, *saved});
        return items;
    };
    updateChoices(input_, endpoints(s.inputs, s.midiInput, "All inputs"), s.midiInput);
    updateChoices(output_, endpoints(s.outputs, s.midiOutput, "No default output"), s.midiOutput);
    std::vector<Choice> targets;
    for (std::size_t i = 0; i < s.targets.size(); ++i)
        targets.push_back({s.targets[i].first, std::to_string(i)});
    updateChoices(target_, std::move(targets), {});
    updateDocument(s);
    if (learned_ && (!snapshot_ || snapshot_->learned != s.learned || !SendMessageW(learned_, LB_GETCOUNT, 0, 0))) {
        const auto index = SendMessageW(learned_, LB_GETCURSEL, 0, 0);
        SendMessageW(learned_, LB_RESETCONTENT, 0, 0);
        for (const auto &line : s.learned)
            SendMessageW(learned_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(wide(line).c_str()));
        if (s.learned.empty())
            SendMessageW(learned_, LB_ADDSTRING, 0,
                         reinterpret_cast<LPARAM>(L"No learned assignments. Use MIDI Learn below."));
        else
            SendMessageW(learned_, LB_SETCURSEL, std::min<LRESULT>(index, s.learned.size() - 1), 0);
    }
    if (!snapshot_ || s.monitor != displayedMonitor_) {
        displayedMonitor_ = s.monitor;
        std::string log;
        for (const auto &line : s.monitor)
            log += line + '\n';
        write(monitor_, log);
        SendMessageW(monitor_, EM_SETSEL, -1, -1);
        SendMessageW(monitor_, EM_SCROLLCARET, 0, 0);
    }
    status_->SetText(s.status, TextView::Tone::Normal);
    learn_->SetActive(s.loaded);
    replace_->SetActive(s.learnReady);
    keep_->SetActive(s.learnReady);
    cancel_->SetActive(s.learnArmed || s.learnReady);
}

void SettingsView::updateDocument(const SettingsSnapshot &s) {
    if (editor_ && s.documentRevision != shownDocument_) {
        write(editor_, s.document);
        shownDocument_ = s.documentRevision;
        if (formDocument_ != s.document)
            formElement_ = page_ == SettingsPage::Organ ? 0 : -1;
        formDocument_ = s.document;
        rebuildForm();
    }
}

HWND SettingsView::child(Canvas &canvas, const wchar_t *type, DWORD style, Rect r) {
    const auto px = [&](float n) { return static_cast<int>(n * canvas.Scale()); };
    const auto window = CreateWindowExW(
        std::wstring(type) == L"STATIC" ? 0 : WS_EX_CLIENTEDGE, type, nullptr,
        WS_CHILD | WS_VISIBLE | style, px(r.l), px(r.t), px(r.r - r.l), px(r.b - r.t),
        canvas.GetWindow(), nullptr, GetModuleHandleW(nullptr), nullptr);
    SendMessageW(window, WM_SETFONT, reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
    return window;
}

void SettingsView::editor(Canvas &canvas, Rect bounds) {
    editor_ = field(canvas, bounds, false);
    formArea_ = bounds;
    if (!advanced_ && (formPage() || page_ == SettingsPage::Midi))
        ShowWindow(editor_, SW_HIDE);
}

ConsoleButton *SettingsView::advancedButton(Canvas &canvas, Rect bounds) {
    const bool midi = page_ == SettingsPage::Midi;
    const char *text = advanced_ ? (midi ? "List" : "Edit as fields") : (midi ? "JSON" : "Edit as JSON");
    return button(canvas, bounds, text, [this] { toggleRequested_ = true; });
}

// Lays out one label and edit field per setting in as many columns as the area needs.
void SettingsView::rebuildForm() {
    for (auto window : formWindows_)
        DestroyWindow(window);
    formWindows_.clear();
    formFields_.clear();
    if (!canvas_ || advanced_ || !formPage() || formDocument_.empty())
        return;
    std::vector<FormEntry> entries;
    float top = formArea_.t;
    try {
        if (page_ == SettingsPage::Organ) {
            const auto names = formElementNames(formDocument_);
            std::vector<Choice> zones;
            for (std::size_t i = 0; i < names.size(); ++i)
                zones.push_back({names[i], std::to_string(i)});
            if (zone_) {
                choices_.erase(zone_);
                updateChoices(zone_, std::move(zones), std::to_string(formElement_));
            }
            if (names.empty())
                return;
            formElement_ = std::clamp(formElement_, 0, static_cast<int>(names.size()) - 1);
        }
        entries = formEntries(formDocument_, formElement_);
    } catch (const std::exception &failure) {
        if (status_)
            status_->SetText(failure.what(), TextView::Tone::Error);
        return;
    }
    // Prefer readable labels: shrink rows down to 21 px before adding a column.
    constexpr float tallRow = 26, shortRow = 21, minimumCell = 190;
    const float width = formArea_.r - formArea_.l, height = formArea_.b - top;
    std::size_t scalars = 0, lists = 0;
    for (const auto &entry : entries)
        (entry.kind == FormEntry::Kind::NumberList ? lists : scalars)++;
    auto columns = std::max<std::size_t>(1, static_cast<std::size_t>(width / minimumCell));
    const auto rowsFor = [&](std::size_t count) { return (scalars + count - 1) / count + lists; };
    while (columns < 6 && rowsFor(columns) * shortRow > height)
        ++columns;
    const float row = std::clamp(height / rowsFor(columns), shortRow, tallRow);
    const float cell = width / columns;
    std::size_t index = 0;
    float y = top;
    const auto add = [&](const FormEntry &entry, Rect bounds, float labelWidth) {
        auto *name = child(*canvas_, L"STATIC", SS_LEFTNOWORDWRAP | SS_CENTERIMAGE | SS_ENDELLIPSIS,
                           {bounds.l, bounds.t, bounds.l + labelWidth - 4, bounds.b});
        SetWindowTextW(name, wide(entry.label).c_str());
        HWND edit = nullptr;
        if (entry.kind == FormEntry::Kind::Choice) {
            // Drop-down list; the height covers the open list.
            edit = child(*canvas_, L"COMBOBOX", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
                         {bounds.l + labelWidth, bounds.t, bounds.r - 8, bounds.t + 200});
            int index = -1;
            for (std::size_t i = 0; i < entry.choices.size(); ++i) {
                SendMessageW(edit, CB_ADDSTRING, 0,
                             reinterpret_cast<LPARAM>(wide(entry.choices[i].first).c_str()));
                if (entry.choices[i].second == entry.text)
                    index = static_cast<int>(i);
            }
            SendMessageW(edit, CB_SETCURSEL, index, 0);
        } else {
            edit = child(*canvas_, L"EDIT",
                         WS_TABSTOP | ES_AUTOHSCROLL | (entry.readOnly ? ES_READONLY : 0),
                         {bounds.l + labelWidth, bounds.t, bounds.r - 8, bounds.b});
            SetWindowTextW(edit, wide(entry.text).c_str());
        }
        formWindows_.push_back(name);
        formWindows_.push_back(edit);
        formFields_.emplace_back(entry, edit);
    };
    for (const auto &entry : entries) {
        if (entry.kind == FormEntry::Kind::NumberList)
            continue;
        const float x = formArea_.l + (index % columns) * cell;
        y = top + (index / columns) * row;
        add(entry, {x, y + 1, x + cell, y + row - 2}, cell * .58f);
        ++index;
    }
    y = top + ((index + columns - 1) / columns) * row;
    for (const auto &entry : entries) {
        if (entry.kind != FormEntry::Kind::NumberList)
            continue;
        add(entry, {formArea_.l, y + 1, formArea_.r, y + row - 2}, std::max(cell * .58f, 130.f));
        y += row;
    }
}

std::vector<FormEntry> SettingsView::formValues() const {
    std::vector<FormEntry> values;
    for (const auto &[entry, edit] : formFields_) {
        auto value = entry;
        if (entry.kind == FormEntry::Kind::Choice) {
            const auto index = SendMessageW(edit, CB_GETCURSEL, 0, 0);
            if (index >= 0 && static_cast<std::size_t>(index) < entry.choices.size())
                value.text = entry.choices[static_cast<std::size_t>(index)].second;
        } else {
            value.text = read(edit);
        }
        values.push_back(std::move(value));
    }
    return values;
}

std::string SettingsView::currentDocument() const {
    if (!advanced_ && formPage() && !formDocument_.empty())
        return applyForm(formDocument_, formValues(), formElement_);
    return editor_ ? read(editor_) : std::string{};
}

void SettingsView::selectZone() {
    const auto value = selected(zone_);
    if (value.empty() || std::stoi(value) == formElement_)
        return;
    try {
        formDocument_ = applyForm(formDocument_, formValues(), formElement_);
    } catch (const std::exception &failure) {
        status_->SetText(failure.what(), TextView::Tone::Error);
        SendMessageW(zone_, CB_SETCURSEL, formElement_, 0);
        return;
    }
    formElement_ = std::stoi(value);
    rebuildForm();
}

void SettingsView::registrationsPage(Canvas &g) {
    const float w = g.Width(), h = g.Height();
    label(g, {14, 8, w - 14, 39}, "Registrations", 20);
    const auto bank = [this](bool forward) {
        if (!snapshot_ || snapshot_->banks == 0)
            return;
        const auto count = snapshot_->banks;
        post(ConsoleCommand{SelectCombinationBank{
            (snapshot_->bank + (forward ? 1 : count - 1)) % count}});
    };
    button(g, {14, 43, 62, 76}, "<", [bank] { bank(false); });
    bank_ = new TextView({69, 43, 177, 76}, "Bank", 14, TextView::Tone::Title, true);
    g.AttachControl(bank_);
    button(g, {183, 43, 231, 76}, ">", [bank] { bank(true); });
    previous_ = button(g, {246, 43, 357, 76}, "Previous", [this] {
        post(ConsoleCommand{NavigateRegistration{false}});
    });
    next_ = button(g, {363, 43, 474, 76}, "Next", [this] {
        post(ConsoleCommand{NavigateRegistration{true}});
    });
    button(g, {490, 43, 609, 76}, "Read console", [this] { post(ViewSettings{page_}); });
    label(g, {14, 84, 76, 110}, "Piston");
    piston_ = field(g, {80, 84, w - 250, 112}, true);
    store_ = button(g, {w - 240, 81, w - 130, 114}, "Store current", [this] {
        const auto id = selected(piston_);
        if (!id.empty())
            post(ConsoleCommand{CapturePiston{id}});
    });
    recall_ = button(g, {w - 124, 81, w - 14, 114}, "Recall", [this] {
        const auto id = selected(piston_);
        if (id.empty() || !snapshot_)
            return;
        const auto &reversible = snapshot_->reversibles;
        if (std::find(reversible.begin(), reversible.end(), id) != reversible.end())
            post(ConsoleCommand{PressReversiblePiston{id}});
        else
            post(ConsoleCommand{RecallPiston{id}});
    });
    label(g, {14, 119, 130, 147}, "Crescendo level");
    crescendo_ = field(g, {134, 119, w - 360, 147}, true);
    storeLevel_ = button(g, {w - 350, 117, w - 130, 150}, "Store registration in level", [this] {
        const auto level = selected(crescendo_);
        if (!level.empty())
            post(ConsoleCommand{ProgramCrescendoLevel{std::stoul(level), false}});
    });
    removeLevel_ = button(g, {w - 124, 117, w - 14, 150}, "Remove level", [this] {
        const auto level = selected(crescendo_);
        if (!level.empty())
            post(ConsoleCommand{ProgramCrescendoLevel{std::stoul(level), true}});
    });
    label(g, {14, 154, w - 14, 180}, "Registration, crescendo and piston configuration");
    editor_ = field(g, {14, 181, w - 14, h - 67}, false);
    button(g, {14, h - 61, 110, h - 28}, "Apply edits", [this] {
        post(ApplyRegistrations{read(editor_)});
    });
    button(g, {116, h - 61, 228, h - 28}, "Import", [this, &g] { file(g, false); });
    button(g, {234, h - 61, 346, h - 28}, "Export", [this, &g] { file(g, true); });
    status_ = new TextView({14, h - 25, w - 14, h - 1}, "", 13, TextView::Tone::Normal);
    g.AttachControl(status_);
}

void SettingsView::updateRegistrations(const SettingsSnapshot &s) {
    updateDocument(s);
    bank_->SetText(s.loaded ? "Bank " + std::to_string(s.bank + 1) + "/" +
                                  std::to_string(s.banks) : "No organ", TextView::Tone::Title);
    std::vector<Choice> items;
    for (const auto &id : s.pistons)
        items.push_back({id, id});
    for (const auto &id : s.reversibles)
        items.push_back({"Reversible: " + id, id});
    updateChoices(piston_, std::move(items), {});
    std::vector<Choice> levels;
    for (std::size_t i = 0; i < s.crescendoLevels; ++i)
        levels.push_back({"Level " + std::to_string(i + 1) + " of " +
                              std::to_string(s.crescendoLevels), std::to_string(i)});
    levels.push_back({"New level " + std::to_string(s.crescendoLevels + 1),
                      std::to_string(s.crescendoLevels)});
    updateChoices(crescendo_, std::move(levels), {});
    const auto level = selected(crescendo_);
    storeLevel_->SetActive(s.loaded && !level.empty());
    removeLevel_->SetActive(!level.empty() && std::stoul(level) < s.crescendoLevels);
    const auto id = selected(piston_);
    previous_->SetActive(s.canNavigate);
    next_->SetActive(s.canNavigate);
    store_->SetActive(std::find(s.pistons.begin(), s.pistons.end(), id) != s.pistons.end());
    recall_->SetActive(!id.empty());
    status_->SetText(s.status, TextView::Tone::Normal);
}

void SettingsView::audioPage(Canvas &g) {
    const float w = g.Width(), h = g.Height();
    label(g, {14, 8, w - 14, 39}, "Audio Settings", 20);
    label(g, {14, 45, 70, 74}, "Driver");
    driver_ = field(g, {74, 45, w * .44f, 74}, true);
    label(g, {w * .46f, 45, w * .54f, 74}, "Device");
    device_ = field(g, {w * .55f, 45, w - 14, 74}, true);
    const float step = (w - 28) / 6;
    const auto number = [&](int index, const char *name) {
        const auto x = 14 + index * step;
        label(g, {x, 82, x + step - 10, 106}, name, 13);
        return field(g, {x, 107, x + step - 10, 134}, false, false, true);
    };
    rate_ = number(0, "Sample rate (Hz)");
    buffer_ = number(1, "Buffer (frames)");
    left_ = number(2, "Left channel");
    right_ = number(3, "Right channel");
    gain_ = number(4, "Master (dB)");
    wet_ = number(5, "Wet (dB)");
    label(g, {14, 139, w - 14, 164},
          "Channels start at 1. Buffer 0 uses the driver default. Blank Wet uses the organ setting.", 12);
    label(g, {14, 166, w - 14, 191}, "VibeVerb room parameters");
    editor(g, {14, 193, w - 14, h - 67});
    advancedButton(g, {136, h - 60, 252, h - 27});
    driverPanel_ = button(g, {258, h - 60, 374, h - 27}, "ASIO panel", [this, &g] {
        if (const auto device = panelDevice()) {
            status_->SetText("Opening the driver settings...", TextView::Tone::Normal);
            post(ShowAudioControlPanel{*device, g.GetWindow()});
        }
    });
    driverPanel_->SetActive(false);
    label(g, {384, h - 57, 482, h - 30}, "While playing", 13);
    keepAwake_ = field(g, {484, h - 59, std::min(w - 14, 730.f), h - 31}, true);
    button(g, {14, h - 60, 130, h - 27}, "Apply audio", [this] {
        try {
            const auto channel = [](HWND field) {
                const auto text = read(field);
                std::size_t end = 0;
                const int number = std::stoi(text, &end);
                if (end != text.size() || number < 1 || number > 64)
                    throw std::invalid_argument("Output channels must be between 1 and 64");
                return std::to_string(number - 1);
            };
            const auto wet = read(wet_);
            auto document = "{\"stream\":{\"sample_rate\":" + read(rate_) +
                            ",\"buffer_frames\":" + read(buffer_) + ",\"left\":" + channel(left_) +
                            ",\"right\":" + channel(right_) + "},\"gain_db\":" + read(gain_) +
                            ",\"wet_db\":" + (wet.empty() ? "null" : wet) +
                            ",\"keep_awake\":" +
                            (selected(keepAwake_) == "on" ? "true" : "false");
            const auto room = currentDocument();
            if (!room.empty())
                document += ",\"room\":" + room;
            auto driver = port(selected(driver_));
            std::optional<std::string> device;
            const auto id = selected(device_);
            if (snapshot_ && !id.empty()) {
                const auto &devices = snapshot_->devices;
                const auto found = std::find_if(devices.begin(), devices.end(), [&](const auto &item) {
                    return std::to_string(item.index) == id;
                });
                if (found != devices.end()) {
                    driver = found->driverName;
                    device = found->name;
                }
            }
            post(ApplyAudioSettings{document + "}", std::move(driver), std::move(device)});
        } catch (const std::exception &failure) {
            status_->SetText(failure.what(), TextView::Tone::Error);
        }
    });
    status_ = new TextView({14, h - 25, w - 14, h - 1}, "", 13, TextView::Tone::Normal);
    g.AttachControl(status_);
}

void SettingsView::updateAudio(const SettingsSnapshot &s) {
    const bool reread = s.documentRevision != shownDocument_;
    if (reread) {
        write(rate_, std::to_string(s.audioFormat.sampleRate));
        write(buffer_, std::to_string(s.audioFormat.bufferFrames));
        write(left_, std::to_string(s.audioFormat.left + 1));
        write(right_, std::to_string(s.audioFormat.right + 1));
        write(gain_, std::to_string(s.gainDb));
        write(wet_, s.wetDb ? std::to_string(*s.wetDb) : "");
    }
    updateDocument(s);
    std::vector<Choice> drivers{{"System default", ""}};
    for (const auto &device : s.devices)
        if (std::none_of(drivers.begin(), drivers.end(), [&](const auto &entry) {
                return entry.value == device.driverName;
            }))
            drivers.push_back({device.driverName, device.driverName});
    if (s.driver && std::none_of(drivers.begin(), drivers.end(),
                                  [&](const auto &entry) { return entry.value == *s.driver; }))
        drivers.push_back({"Unavailable: " + *s.driver, *s.driver});
    updateChoices(driver_, std::move(drivers), s.driver);
    // A selected driver lists only its own outputs; "System default" lists every output.
    // "Default output" is the selected driver's default, or the system output.
    const auto driver = selected(driver_);
    std::vector<Choice> devices{{"Default output", ""}};
    std::optional<std::string> savedDevice;
    for (const auto &device : s.devices) {
        if (!driver.empty() && device.driverName != driver)
            continue;
        const auto id = std::to_string(device.index);
        devices.push_back({device.name + " (" + device.driverName + ", " +
                               std::to_string(device.channels) + " ch)", id});
        if (s.device == device.name && (!s.driver || s.driver == device.driverName))
            savedDevice = id;
    }
    updateChoices(device_, std::move(devices), savedDevice);
    updateChoices(keepAwake_,
                  {{"Allow sleep (system settings)", "off"},
                   {"Prevent sleep, keep display on", "on"}},
                  std::string(s.keepAwake ? "on" : "off"));
    if (reread) // The controller may have refused the option.
        SendMessageW(keepAwake_, CB_SETCURSEL, s.keepAwake ? 1 : 0, 0);
    driverPanel_->SetActive(panelDevice().has_value());
    status_->SetText(s.status, TextView::Tone::Normal);
}

std::optional<int> SettingsView::panelDevice() const {
    const auto id = selected(device_);
    if (!snapshot_ || id.empty())
        return std::nullopt;
    for (const auto &device : snapshot_->devices)
        if (device.controlPanel && std::to_string(device.index) == id)
            return device.index;
    return std::nullopt;
}

void SettingsView::organPage(Canvas &g) {
    const float w = g.Width(), h = g.Height();
    label(g, {14, 8, w - 14, 39}, "Organ Settings", 20);
    button(g, {14, 43, 134, 76}, "Load organ...", [this, &g] {
        wchar_t path[32768]{};
        OPENFILENAMEW dialog{sizeof(dialog)};
        dialog.hwndOwner = g.GetWindow();
        dialog.lpstrTitle = L"Load organ";
        dialog.lpstrFilter = L"VibeOrgan instruments (*.organ.json)\0*.organ.json\0";
        dialog.lpstrFile = path;
        dialog.nMaxFile = static_cast<DWORD>(std::size(path));
        dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR | OFN_ENABLESIZING;
        if (GetOpenFileNameW(&dialog))
            post(LoadOrgan{path});
    });
    label(g, {151, 43, 247, 76}, "Temperament");
    temperament_ = field(g, {250, 45, w - 14, 76}, true);
    organInfo_ = new TextView({14, 83, w - 14, 108}, "No organ loaded", 15, TextView::Tone::Title);
    organPath_ = new TextView({14, 108, w - 14, 132}, "", 12, TextView::Tone::Muted);
    g.AttachControl(organInfo_);
    g.AttachControl(organPath_);
    label(g, {14, 139, 112, 166}, "A4 pitch (Hz)");
    pitch_ = field(g, {117, 139, 231, 167}, false, false, true);
    label(g, {251, 139, 417, 166}, "Transpose (semitones)");
    transpose_ = field(g, {420, 139, 512, 167}, false, false, true);
    label(g, {14, 172, 200, 196}, "VibeVerb acoustic zones");
    if (!advanced_)
        zone_ = field(g, {204, 170, w - 14, 198}, true);
    editor(g, {14, 204, w - 14, h - 67});
    button(g, {14, h - 60, 130, h - 27}, "Apply organ", [this] { applyOrgan(); });
    advancedButton(g, {136, h - 60, 252, h - 27});
    status_ = new TextView({14, h - 25, w - 14, h - 1}, "", 13, TextView::Tone::Normal);
    g.AttachControl(status_);
}

void SettingsView::updateOrgan(const SettingsSnapshot &s) {
    if (s.documentRevision != shownDocument_) {
        write(pitch_, std::to_string(s.a4));
        write(transpose_, std::to_string(s.transpose));
    }
    updateDocument(s);
    std::vector<Choice> temperaments;
    for (int i = 0; i < organ::temperamentCount; ++i)
        temperaments.push_back({organ::temperamentNames[i], std::to_string(i)});
    updateChoices(temperament_, std::move(temperaments), std::to_string(s.temperament));
    organInfo_->SetText(s.organInfo.empty() ? "No organ loaded" : s.organInfo, TextView::Tone::Title);
    organPath_->SetText(s.organPath.u8string(), TextView::Tone::Muted);
    status_->SetText(s.status, TextView::Tone::Normal);
}

void SettingsView::performancePage(Canvas &g) {
    const auto h = g.Height(), w = g.Width();
    label(g, {14, 8, w - 14, 39}, "Performance", 20);
    const float top = 56, step = std::min(86.f, (h - top - 48) / 4);
    constexpr std::array names{"Audio CPU, last second", "Audio CPU since start",
                               "Block time p99, last second", "Maximum block time",
                               "Estimated output latency", "Process memory", "Active notes",
                               "Active pipes", "Pipes in release", "Audio incidents",
                               "State queue overflows", "MIDI input losses"};
    meters_.clear();
    std::vector<Rect> panels;
    for (std::size_t i = 0; i < names.size(); ++i) {
        const float width = (w - 40) / 3;
        const float x = 14 + (i % 3) * (width + 6), y = top + (i / 3) * step;
        panels.push_back({x, y, x + width, y + step - 5});
    }
    const float rows = static_cast<float>((names.size() + 2) / 3);
    g.AttachControl(new Backdrop({0, 40, w, top + rows * step}, std::move(panels), {}, {}, {}));
    for (std::size_t i = 0; i < names.size(); ++i) {
        const float width = (w - 40) / 3;
        const float x = 14 + (i % 3) * (width + 6), y = top + (i / 3) * step;
        label(g, {x + 10, y + 3, x + width - 8, y + 27}, names[i], 13);
        auto *meter = new TextView({x + 10, y + 25, x + width - 8, y + step - 8}, "",
                                   21, TextView::Tone::Title);
        meters_.push_back(meter);
        g.AttachControl(meter);
    }
    status_ = new TextView({14, top + rows * step + 8, w - 14, top + rows * step + 37},
                           "", 13, TextView::Tone::Normal);
    g.AttachControl(status_);
}

void SettingsView::updatePerformance(const SettingsSnapshot &s) {
    const auto format = [](double number, const char *unit) {
        std::ostringstream text;
        text << std::fixed << std::setprecision(2) << number << unit;
        return text.str();
    };
    const auto &p = s.performance;
    const auto &activity = s.playback;
    std::ostringstream memory;
    memory << std::fixed << std::setprecision(0) << s.memoryMb << " MB";
    const std::array values{format(p.recentCpuPercent, " %"), format(p.cpuPercent, " %"),
                            format(p.recentP99Ms, " ms"), format(p.maximumMs, " ms"),
                            format(p.latencyMs, " ms"), memory.str(),
                            std::to_string(activity.notes), std::to_string(activity.pipes),
                            std::to_string(activity.releasing), std::to_string(p.incidents),
                            std::to_string(activity.overflows), std::to_string(s.midiInputLosses)};
    for (std::size_t i = 0; i < values.size(); ++i)
        meters_[i]->SetText(values[i], TextView::Tone::Title);
    std::ostringstream status;
    if (s.audioRunning)
        status << std::fixed << std::setprecision(2) << "Audio stream running | Last second: p95 "
               << p.recentP95Ms << " ms, maximum " << p.recentMaximumMs << " ms, budget "
               << p.budgetMs << " ms per block";
    else
        status << "Audio stream is stopped";
    status_->SetText(status.str(), TextView::Tone::Normal);
}

void SettingsView::file(Canvas &g, bool save) {
    wchar_t path[32768]{};
    OPENFILENAMEW dialog{sizeof(dialog)};
    dialog.hwndOwner = g.GetWindow();
    const bool registration = page_ == SettingsPage::Registrations;
    dialog.lpstrTitle = registration ? (save ? L"Export registrations" : L"Import registrations")
                                    : (save ? L"Export console profile" : L"Import console profile");
    dialog.lpstrFilter = L"VPO console profiles (*.console.json)\0*.console.json\0JSON files\0*.json\0";
    if (registration)
        dialog.lpstrFilter = L"VPO registrations (*.registration.json)\0*.registration.json\0";
    dialog.lpstrDefExt = registration ? L"registration.json" : L"console.json";
    dialog.lpstrFile = path;
    dialog.nMaxFile = static_cast<DWORD>(std::size(path));
    dialog.Flags = OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST | OFN_ENABLESIZING |
                   (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    if (save ? GetSaveFileNameW(&dialog) : GetOpenFileNameW(&dialog)) {
        if (registration)
            post(RegistrationFile{path, save});
        else
            post(MidiFile{path, save});
    }
}
}
