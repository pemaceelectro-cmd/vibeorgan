#include "UI/SettingsView.h"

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
    for (auto field : fields_)
        DestroyWindow(field);
    fields_.clear();
    editor_ = monitor_ = input_ = output_ = target_ = mode_ = nullptr;
}

void SettingsView::Layout(Canvas &canvas) {
    const auto draft = editor_ ? read(editor_) : std::string{};
    const auto revision = shownDocument_;
    build(canvas);
    if (editor_ && revision && revision == shownDocument_)
        write(editor_, draft);
}

void SettingsView::build(Canvas &canvas) {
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
    if (page_ == SettingsPage::Audio && field == driver_)
        updateAudio(*snapshot_);
    if (page_ == SettingsPage::Registrations && field == piston_)
        updateRegistrations(*snapshot_);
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
    label(g, {14, 80, middle - 8, 110}, "Keyboard assignments, mappings and feedback");
    label(g, {middle + 8, 80, w - 14, 110}, "MIDI monitor");
    editor_ = field(g, {14, 111, middle - 8, h - 143}, false);
    monitor_ = field(g, {middle + 8, 111, w - 14, h - 143}, false, true);
    float x = 14;
    const auto action = [&](float width, const char *text, std::function<void()> fn) {
        button(g, {x, h - 137, x + width, h - 104}, text, std::move(fn));
        x += width + 6;
    };
    action(106, "Apply mappings", [this] { post(ApplyMidiSettings{read(editor_)}); });
    action(102, "Import profile", [this, &g] { file(g, false); });
    action(102, "Export profile", [this, &g] { file(g, true); });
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
    }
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
    label(g, {14, 119, w - 14, 145}, "Registration, crescendo and piston configuration");
    editor_ = field(g, {14, 146, w - 14, h - 67}, false);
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
    editor_ = field(g, {14, 193, w - 14, h - 67}, false);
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
                            ",\"wet_db\":" + (wet.empty() ? "null" : wet);
            const auto room = read(editor_);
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
        } catch (const std::exception &) {
            status_->SetText("Enter valid left and right channel numbers", TextView::Tone::Error);
        }
    });
    status_ = new TextView({14, h - 25, w - 14, h - 1}, "", 13, TextView::Tone::Normal);
    g.AttachControl(status_);
}

void SettingsView::updateAudio(const SettingsSnapshot &s) {
    if (s.documentRevision != shownDocument_) {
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
    status_->SetText(s.status, TextView::Tone::Normal);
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
    label(g, {14, 172, w - 14, 196}, "VibeVerb acoustic zones");
    editor_ = field(g, {14, 198, w - 14, h - 67}, false);
    button(g, {14, h - 60, 130, h - 27}, "Apply organ", [this] {
        const auto mode = selected(temperament_);
        if (!mode.empty())
            post(ApplyOrganSettings{"{\"a4_hz\":" + read(pitch_) +
                                    ",\"transpose\":" + read(transpose_) +
                                    ",\"zones\":" + read(editor_) + "}", std::stoi(mode)});
    });
    status_ = new TextView({14, h - 25, w - 14, h - 1}, "", 13, TextView::Tone::Normal);
    g.AttachControl(status_);
}

void SettingsView::updateOrgan(const SettingsSnapshot &s) {
    if (s.documentRevision != shownDocument_) {
        write(pitch_, std::to_string(s.a4));
        write(transpose_, std::to_string(s.transpose));
    }
    updateDocument(s);
    updateChoices(temperament_, {{"Equal", "0"}, {"Quarter-comma meantone", "1"},
                                 {"Werckmeister III", "2"}, {"Vallotti", "3"}},
                  std::to_string(s.temperament));
    organInfo_->SetText(s.organInfo.empty() ? "No organ loaded" : s.organInfo, TextView::Tone::Title);
    organPath_->SetText(s.organPath.u8string(), TextView::Tone::Muted);
    status_->SetText(s.status, TextView::Tone::Normal);
}

void SettingsView::performancePage(Canvas &g) {
    const auto h = g.Height(), w = g.Width();
    label(g, {14, 8, w - 14, 39}, "Performance", 20);
    const float top = 56, step = std::min(86.f, (h - top - 48) / 4);
    constexpr std::array names{"Audio CPU", "Average block time", "Maximum block time",
                               "Estimated output latency", "Active notes", "Active pipes",
                               "Pipes in release", "Audio incidents", "State queue overflows"};
    meters_.clear();
    std::vector<Rect> panels;
    for (std::size_t i = 0; i < names.size(); ++i) {
        const float width = (w - 40) / 3;
        const float x = 14 + (i % 3) * (width + 6), y = top + (i / 3) * step;
        panels.push_back({x, y, x + width, y + step - 5});
    }
    g.AttachControl(new Backdrop({0, 40, w, top + 3 * step}, std::move(panels), {}, {}, {}));
    for (std::size_t i = 0; i < names.size(); ++i) {
        const float width = (w - 40) / 3;
        const float x = 14 + (i % 3) * (width + 6), y = top + (i / 3) * step;
        label(g, {x + 10, y + 3, x + width - 8, y + 27}, names[i], 13);
        auto *meter = new TextView({x + 10, y + 25, x + width - 8, y + step - 8}, "",
                                   21, TextView::Tone::Title);
        meters_.push_back(meter);
        g.AttachControl(meter);
    }
    status_ = new TextView({14, top + 3 * step + 8, w - 14, top + 3 * step + 37},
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
    const std::array values{format(p.cpuPercent, " %"), format(p.averageMs, " ms"),
                            format(p.maximumMs, " ms"), format(p.latencyMs, " ms"),
                            std::to_string(activity.notes), std::to_string(activity.pipes),
                            std::to_string(activity.releasing), std::to_string(p.incidents),
                            std::to_string(activity.overflows)};
    for (std::size_t i = 0; i < values.size(); ++i)
        meters_[i]->SetText(values[i], TextView::Tone::Title);
    status_->SetText(s.audioRunning ? "Audio stream running | Block timings since stream start"
                                     : "Audio stream is stopped", TextView::Tone::Normal);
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
