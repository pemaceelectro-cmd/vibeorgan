#include "ConsolePanel.h"
#if IPLUG_EDITOR
#include "ConsoleLayout.h"
#include "DivisionStopPages.h"
#include "ConsoleTheme.h"
#include "../src/PitchResampler.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <functional>
#ifdef _WIN32
#include <filesystem>
#include <windows.h>
#include <commdlg.h>
#endif
namespace {
namespace layout = organ::ui::layout;
using namespace organ::ui::theme;
IRECT bounds(organ::ui::Rect r) {
    return {r.l, r.t, r.r, r.b};
}
#ifdef _WIN32
UINT_PTR CALLBACK EnglishOpenButtons(HWND hook, UINT message, WPARAM, LPARAM data) {
    if (message == WM_NOTIFY && reinterpret_cast<const NMHDR *>(data)->code == CDN_INITDONE) {
        const auto dialog = GetParent(hook);
        SetDlgItemTextW(dialog, IDOK, L"&Open");
        SetDlgItemTextW(dialog, IDCANCEL, L"Cancel");
    }
    return 0;
}

// The installer records its example organs folder; per-user installs take precedence.
std::wstring InstalledOrgansDir() {
    for (const auto root : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE}) {
        wchar_t dir[MAX_PATH]{};
        DWORD size = sizeof(dir);
        if (RegGetValueW(root, L"Software\\VibeOrgan", L"OrgansDir", RRF_RT_REG_SZ, nullptr, dir,
                         &size) == ERROR_SUCCESS &&
            GetFileAttributesW(dir) != INVALID_FILE_ATTRIBUTES)
            return dir;
    }
    return {};
}
#endif

std::string OpenOrganFile(IGraphics &graphics) {
#ifdef _WIN32
    const auto owner = static_cast<HWND>(graphics.GetWindow());
    if (!owner)
        return {};
    wchar_t file[32768]{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrTitle = L"Open organ";
    dialog.lpstrFilter = L"VibeOrgan instruments (*.organ.json)\0*.organ.json\0"
                         L"JSON files (*.json)\0*.json\0";
    dialog.nFilterIndex = 1;
    dialog.lpstrFile = file;
    // Windows prefers the folder last used in this dialog, so this applies to the first open.
    const auto organsDir = InstalledOrgansDir();
    dialog.lpstrInitialDir = organsDir.empty() ? nullptr : organsDir.c_str();
    dialog.nMaxFile = static_cast<DWORD>(sizeof(file) / sizeof(*file));
    dialog.Flags = OFN_EXPLORER | OFN_ENABLEHOOK | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST |
                   OFN_NOCHANGEDIR | OFN_ENABLESIZING;
    dialog.lpfnHook = EnglishOpenButtons;
    return GetOpenFileNameW(&dialog) ? std::filesystem::path(file).u8string() : std::string{};
#else
    WDL_String file, path;
    graphics.PromptForFile(file, path, EFileAction::Open, "json");
    return file.Get();
#endif
}

std::string DivisionLabel(const std::string &name) {
    if (name == "great")
        return "Great";
    if (name == "swell")
        return "Swell";
    if (name == "positive")
        return "Positive";
    if (name == "choir")
        return "Choir";
    if (name == "pedal")
        return "Pedal";
    return name;
}

// Measure using the loaded font, not the number of UTF-8 bytes.
// When space is limited, truncate only at character boundaries.
std::string FitText(IGraphics &g, const IText &style, std::string label, IRECT r) {
    for (char &c : label)
        if (c == '\n' || c == '\r' || c == '\t')
            c = ' ';
    IRECT measured = r;
    if (!label.empty() && g.MeasureText(style, label.c_str(), measured) > r.W()) {
        do {
            size_t end = label.size() - 1;
            while (end && (static_cast<unsigned char>(label[end]) & 0xC0) == 0x80)
                --end;
            label.resize(end);
            measured = r;
        } while (!label.empty() && g.MeasureText(style, (label + "…").c_str(), measured) > r.W());
        label += "…";
    }
    return label;
}
void DrawFittedText(IGraphics &g, const IText &style, const std::string &label, IRECT r) {
    const auto fitted = FitText(g, style, label, r);
    g.DrawText(style, fitted.c_str(), r);
}

}

// iPlug2 view only: the atomic ConsoleControls model conveys commands.
// The view owns neither pipes nor reverb states.
class OrganPanel final : public IControl {
    enum Page { kStops = 0, kRouting, kCouplers, kTremulant, kTuning, kAcoustics };
    enum Style { kButton = 0, kTab, kKnob, kCard, kMini };

    struct Item {
        IRECT rect;
        std::string title;
        std::string subtitle;
        bool selected = false;
        int style = kButton;
        std::function<void()> action;
        // Refresh the cache only when controls are rebuilt.
        std::string displayTitle{}, displaySubtitle{};
        bool textReady = false;
    };

    struct ManualView {
        IRECT rect;
        int division;
        std::string name;
        std::vector<organ::ui::Key> keys;
    };
    VibeOrgan &p;
    int page = kStops;
    bool showZones = false;
    int selectedZone = 0;
    organ::ui::DivisionStopPages stopPages;
    // Console-local display preference; does not change the document.
    organ::ui::ManualConvention convention = organ::ui::ManualConvention::Romantic;
    std::vector<Item> items;
    std::vector<ManualView> manualsUI;
    std::shared_ptr<organ::ConsoleControls> model;
    bool draggingKey = false;
    int hoveredItem = -1;
    bool itemsDirty = true; // MIDI changes only repaint; they do not rebuild actions.
    unsigned drawnRevision = 0;
    int drawnActive = -1;
    double drawnPitch = -1, drawnWidth = -1;
    int drawnTemperament = -1;
    bool drawnPending = false;
    double drawnHostRate = 0, drawnAudioRate = 0;

    // ConsoleTheme.h centralizes the palette, including sliders.
    IText TitleText(float size, EAlign align = EAlign::Near) const {
        return IText(size, text, "OrganFont", align, EVAlign::Middle);
    }
    IText DimText(float size, EAlign align = EAlign::Near) const {
        return IText(size, muted, "OrganFont", align, EVAlign::Middle);
    }
    IText DarkText(float size, EAlign align = EAlign::Center) const {
        return IText(size, darkText, "OrganFont", align, EVAlign::Middle);
    }

    void Add(IRECT r, std::string title, std::function<void()> fn, bool selected = false,
             int style = kButton, std::string subtitle = {}) {
        items.push_back({r, std::move(title), std::move(subtitle), selected, style, std::move(fn)});
    }

    // The level sliders are separate controls, visible on the Acoustics page only.
    void ShowAcousticSliders() {
        if (auto *ui = GetUI())
            for (int tag : {VibeOrgan::DirectTag, VibeOrgan::EarlyTag, VibeOrgan::LateTag})
                if (auto *control = ui->GetControlWithTag(tag))
                    control->Hide(page != kAcoustics || !model);
    }

    void ChangePage(int n) {
        ReleaseActiveKey();
        draggingKey = false;
        page = n;
        ShowAcousticSliders();
        hoveredItem = -1;
        items.clear();
        itemsDirty = true;
        SetDirty(false);
    }

    // KeyboardLayout supplies geometry that can be tested without the SDK.
    void BuildConsoleLayout(const organ::ConsoleControls &e) {
        manualsUI.clear();
        const auto keyboardOrder = organ::ui::keyboardOrder(e.divisions, convention);
        const auto &order = keyboardOrder.manuals;
        const int pedal = keyboardOrder.pedal;
        auto addManual = [&](int d, IRECT r, bool isPedal) {
            const auto &div = e.divisions[d];
            manualsUI.push_back(
                {r, d, DivisionLabel(div.name),
                 organ::ui::keyboard({r.L, r.T, r.R, r.B}, d, div.low, div.high, isPedal)});
        };
        for (int i = 0; i < int(order.size()); ++i)
            addManual(order[i], bounds(layout::manual(i, int(order.size()), pedal >= 0)), false);
        if (pedal >= 0)
            addManual(pedal, bounds(layout::pedal(int(order.size()))), true);
    }
    void ReleaseActiveKey() {
        if (model)
            model->release();
    }
    bool PressKeyAt(float x, float y) {
        if (!model)
            return false;
        for (const auto &m : manualsUI)
            if (auto k = organ::ui::hit(m.keys, x, y)) {
                model->key.store(k->division * 128 + k->note);
                return true;
            }
        ReleaseActiveKey();
        return false;
    }

    void BuildHeaderItems() {
        Add(bounds(layout::open), "Open organ", [this] {
            ReleaseActiveKey();
            draggingKey = false;
            const auto file = OpenOrganFile(*GetUI());
            if (!file.empty())
                p.LoadBank(file.c_str());
            SetDirty(false);
        });
        Add(bounds(layout::panic), "Panic",
            model ? std::function<void()>([this] {
                draggingKey = false;
                model->requestPanic();
            })
                  : std::function<void()>{});

        const char *names[] = {"Console", "MIDI Routing", "Couplers", "Tremulant", "Tuning",
                               "Acoustics"};
        for (int i = 0; i < layout::tabCount; ++i)
            Add(bounds(layout::tab(i)), names[i],
                model ? std::function<void()>([this, i] { ChangePage(i); })
                      : std::function<void()>{},
                model && page == i, kTab);
    }

    void DrawHeader(IGraphics &g, const organ::ConsoleControls *e) {
        g.FillRoundRect(surface, bounds(layout::header), 8.f);
        g.DrawRoundRect(border, bounds(layout::header), 8.f, nullptr, 1.f);
        g.DrawText(TitleText(22), "VibeOrgan", bounds(layout::brand));
        g.DrawLine(border, 18.f, 52.f, 718.f, 52.f);

        std::string instrument = e ? e->instrument : "No organ loaded";
        std::string meta = e ? std::to_string(e->stops.size()) + " stops · " +
                                   std::to_string(e->divisions.size()) + " divisions · " +
                                   std::to_string(p.active.load()) + " active pipes"
                             : "Load an .organ.json instrument";
        std::string status = meta;
        {
            std::lock_guard<std::mutex> lock(p.errorMutex);
            if (!p.error.empty())
                status = "Error: " + p.error;
        }
        if (status == meta && e && drawnHostRate > 0.0 &&
            std::abs(drawnHostRate - drawnAudioRate) > 0.1)
            status = "Waiting for audio engine at host rate";

        DrawFittedText(g, TitleText(17), instrument, bounds(layout::instrument));
        DrawFittedText(g, DimText(12), status, bounds(layout::status));
    }

    void DrawConsole(IGraphics &g, const organ::ConsoleControls &e) {
        for (const auto &r : {layout::console, layout::stopsPanel}) {
            g.FillRoundRect(surface, bounds(r), 6.f);
            g.DrawRoundRect(border, bounds(r), 6.f, nullptr, 1.f);
        }

        g.DrawText(DimText(12), "Keyboards", bounds(layout::consoleTitle));

        // One snapshot per division is enough to draw all its keys.
        const int mouseKey = e.key.load();
        for (const auto &mv : manualsUI) {
            const auto &held = e.held[mv.division];
            const std::uint64_t mask[] = {held[0].load(), held[1].load()};
            DrawFittedText(
                g, TitleText(12), mv.name,
                bounds(layout::keyboardLabel({mv.rect.L, mv.rect.T, mv.rect.R, mv.rect.B})));
            g.FillRoundRect(recess, mv.rect, 3.f);
            // KeyboardLayout returns natural keys before accidentals.
            for (const auto &k : mv.keys) {
                IRECT r = bounds(k.rect);
                const bool down = ((mask[k.note / 64] >> (k.note % 64)) & 1u) ||
                                  mouseKey == k.division * 128 + k.note;
                const auto color =
                    k.black ? (down ? keyBlackDown : keyBlack) : (down ? keyWhiteDown : keyWhite);
                g.FillRect(color, r);
                g.DrawRect(recess, r, nullptr, .7f);
                // High-contrast pressed-key marker, readable without colour.
                if (down && r.W() > 2.f)
                    g.FillRect(k.black ? darkText : text, {r.L + 1, r.B - 4, r.R - 1, r.B - 1});
                else if (k.black && r.W() > 2.f)
                    g.FillRect(border, {r.L + 1, r.B - 3, r.R - 1, r.B - 1});
            }
        }
    }

    void DrawItems(IGraphics &g) {
        for (int index = 0; index < int(items.size()); ++index) {
            auto &it = items[index];
            const bool enabled = static_cast<bool>(it.action);
            const bool over = enabled && index == hoveredItem;
            // Stops remain drawknob-like buttons with an explicit ON/OFF state.
            if (it.style == kKnob) {
                g.FillRoundRect(over ? hover : button, it.rect, 5.f);
                g.DrawRoundRect(it.selected ? selected : border, it.rect, 5.f, nullptr, 1.f);
                // A compact ON/OFF indicator leaves more room for the stop name.
                const IRECT indicator(it.rect.L + 4, it.rect.T + 4, it.rect.L + 34, it.rect.B - 4);
                g.FillRoundRect(it.selected ? selected : surface, indicator, 3.f);
                g.DrawText(it.selected ? DarkText(10) : DimText(10, EAlign::Center),
                           it.selected ? "ON" : "OFF", indicator);
                const IRECT labelRect(it.rect.L + 40, it.rect.T + 2, it.rect.R - 5, it.rect.B - 2);
                if (!it.textReady) {
                    it.displayTitle = FitText(g, TitleText(13), it.title, labelRect);
                    it.textReady = true;
                }
                g.DrawText(TitleText(13), it.displayTitle.c_str(), labelRect);
                continue;
            }
            // A card without an action is a value readout, not a disabled button:
            // keep it recessed but give its value full contrast.
            const bool readout = !enabled && it.style == kCard;
            const auto fill = it.selected ? selected : (over ? hover : (enabled ? button : recess));
            g.FillRoundRect(fill, it.rect, 5.f);
            g.DrawRoundRect(it.selected ? text : border, it.rect, 5.f, nullptr, 1.f);
            const auto titleStyle = it.selected ? DarkText(13, EAlign::Center)
                                                : (enabled || readout
                                                       ? TitleText(13, EAlign::Center)
                                                       : IText(13, disabledText, "OrganFont",
                                                               EAlign::Center, EVAlign::Middle));
            const float middle = (it.rect.T + it.rect.B) * .5f;
            const auto titleRect = it.subtitle.empty()
                                       ? IRECT(it.rect.L + 4, it.rect.T, it.rect.R - 4, it.rect.B)
                                       : IRECT(it.rect.L + 5, it.rect.T + 1, it.rect.R - 5, middle);
            const auto subtitleStyle = it.selected ? DarkText(11) : DimText(11, EAlign::Center);
            const IRECT subtitleRect(it.rect.L + 5, middle, it.rect.R - 5, it.rect.B - 1);
            if (!it.textReady) {
                it.displayTitle = FitText(g, titleStyle, it.title, titleRect);
                if (!it.subtitle.empty())
                    it.displaySubtitle = FitText(g, subtitleStyle, it.subtitle, subtitleRect);
                it.textReady = true;
            }
            g.DrawText(titleStyle, it.displayTitle.c_str(), titleRect);
            if (!it.subtitle.empty())
                g.DrawText(subtitleStyle, it.displaySubtitle.c_str(), subtitleRect);
        }
    }

    void BuildStopsPage(const organ::ConsoleControls &e) {
        // This option is useful only when Great and Positive coexist.
        if (organ::ui::canChooseConvention(e.divisions)) {
            using organ::ui::ManualConvention;
            Add(
                bounds(layout::manualConvention),
                convention == ManualConvention::Romantic ? "Order: Romantic" : "Order: Classical",
                [this] {
                    ReleaseActiveKey();
                    draggingKey = false;
                    convention = convention == ManualConvention::Romantic
                                     ? ManualConvention::Classical
                                     : ManualConvention::Romantic;
                    if (model)
                        BuildConsoleLayout(*model);
                },
                false, kMini);
        }
        // Tabs show the counts for every division, including inactive tabs.
        for (int tab = 0; tab < stopPages.count(); ++tab) {
            const auto &indices = stopPages.stops(tab);
            int active = 0;
            for (int index : indices)
                active += e.enabled[index].load() != 0;
            Add(
                bounds(layout::divisionTab(tab, stopPages.count())),
                DivisionLabel(e.divisions[stopPages.division(tab)].name),
                [this, tab] { stopPages.select(tab); }, tab == stopPages.selectedTab(), kTab,
                std::to_string(active) + " / " + std::to_string(indices.size()) + " active");
        }
        if (stopPages.selectedDivision() < 0)
            return;

        // A page contains only the stops of the selected division.
        // Actions capture the original stop index, never its display position.
        const auto &indices = stopPages.stops(stopPages.selectedTab());
        for (int pos = stopPages.begin(); pos < stopPages.end(); ++pos) {
            const int i = indices[pos];
            const auto &s = e.stops[i];
            Add(
                bounds(layout::stop(pos - stopPages.begin())), s.name,
                [this, i] {
                    if (model && i < int(model->stops.size()))
                        model->enabled[i].store(!model->enabled[i].load());
                },
                e.enabled[i].load() != 0, kKnob);
        }
        // A division with more than 16 stops retains local pagination.
        if (stopPages.pages() > 1) {
            Add(bounds(layout::previous), "‹ Prev",
                stopPages.page() > 0 ? std::function<void()>([this] { stopPages.move(-1); })
                                     : std::function<void()>{});
            Add(bounds(layout::next), "Next ›",
                stopPages.page() + 1 < stopPages.pages()
                    ? std::function<void()>([this] { stopPages.move(1); })
                    : std::function<void()>{});
        }
    }

    void BuildRoutingPage(const organ::ConsoleControls &e) {
        const auto &divs = e.divisions;
        for (int ch = 0; ch < 16; ++ch) {
            const int d = e.routes[ch].load();
            Add(
                bounds(layout::routing(ch)), std::string("MIDI channel ") + std::to_string(ch + 1),
                [this, ch] {
                    if (model)
                        model->routes[ch].store((model->routes[ch].load() + 2) %
                                                    (int(model->divisions.size()) + 1) -
                                                1);
                },
                d >= 0, kCard, d < 0 ? "Muted" : DivisionLabel(divs[d].name));
        }
    }

    void BuildCouplersPage(const organ::ConsoleControls &e) {
        const auto &divs = e.divisions;
        int k = 0;
        for (int a = 0; a < int(divs.size()); ++a) {
            for (int b = 0; b < int(divs.size()); ++b) {
                if (a == b)
                    continue;
                Add(
                    bounds(layout::coupler(k)),
                    DivisionLabel(divs[a].name) + " plays " + DivisionLabel(divs[b].name),
                    [this, a, b] {
                        if (model && a < int(model->divisions.size()) &&
                            b < int(model->divisions.size()))
                            model->couplers[a][b].store(!model->couplers[a][b].load());
                    },
                    e.couplers[a][b].load(), kCard,
                    e.couplers[a][b].load() ? "Engaged" : "Disengaged");
                ++k;
            }
        }
    }

    void BuildTremPage(const organ::ConsoleControls &e) {
        const auto &divs = e.divisions;
        for (int d = 0; d < int(divs.size()); ++d) {
            char info[80];
            std::snprintf(info, sizeof(info), "Rate %.1f Hz · Depth %.0f %%", e.tremRate[d].load(),
                          e.tremDepth[d].load() * 100.0);
            Add(bounds(layout::tremInfo(d)), DivisionLabel(divs[d].name), {}, false, kCard, info);
            Add(
                bounds(layout::tremButton(d, 0)), "Rate −",
                [this, d] {
                    if (model && d < int(model->divisions.size()))
                        model->tremRate[d].store(
                            std::clamp(model->tremRate[d].load() - 0.5, 0.1, 12.0));
                },
                false, kMini);
            Add(
                bounds(layout::tremButton(d, 1)), "Rate +",
                [this, d] {
                    if (model && d < int(model->divisions.size()))
                        model->tremRate[d].store(
                            std::clamp(model->tremRate[d].load() + 0.5, 0.1, 12.0));
                },
                false, kMini);
            Add(
                bounds(layout::tremButton(d, 2)), "Depth −",
                [this, d] {
                    if (model && d < int(model->divisions.size()))
                        model->tremDepth[d].store(
                            std::clamp(model->tremDepth[d].load() - 0.05, 0.0, 0.5));
                },
                false, kMini);
            Add(
                bounds(layout::tremButton(d, 3)), "Depth +",
                [this, d] {
                    if (model && d < int(model->divisions.size()))
                        model->tremDepth[d].store(
                            std::clamp(model->tremDepth[d].load() + 0.05, 0.0, 0.5));
                },
                false, kMini);
        }
    }

    void SetParameterFromUI(int index, double value) {
        const auto normalized = p.GetParam(index)->ToNormalized(value);
        p.BeginInformHostOfParamChangeFromUI(index);
        p.SendParameterValueFromUI(index, normalized);
        p.EndInformHostOfParamChangeFromUI(index);
        p.SendParameterValueFromDelegate(index, normalized, true);
    }
    void BuildTuningPage() {
        const double pitch = p.GetParam(VibeOrgan::ReferencePitch)->Value();
        const int temperament = int(p.GetParam(VibeOrgan::Temperament)->Value());
        char label[64];
        std::snprintf(label, sizeof(label), "Reference pitch: A4 = %.1f Hz", pitch);
        Add({18, 132, 378, 172}, label, {}, false, kCard);
        const double increments[] = {-1., -.1, .1, 1.};
        const char *labels[] = {"−1 Hz", "−0.1 Hz", "+0.1 Hz", "+1 Hz"};
        for (int i = 0; i < 4; ++i) {
            const float x = 390.f + 82.f * i;
            Add({x, 132, x + 76, 172}, labels[i], [this, delta = increments[i]] {
                SetParameterFromUI(
                    VibeOrgan::ReferencePitch,
                    std::clamp(p.GetParam(VibeOrgan::ReferencePitch)->Value() + delta, 392., 470.));
            });
        }
        const int presets[] = {392, 415, 430, 435, 440, 442, 465, 469};
        for (int i = 0; i < 8; ++i) {
            const float x = 18.f + 88.f * i;
            Add(
                {x, 182, x + 82, 220}, std::to_string(presets[i]) + " Hz",
                [this, hz = presets[i]] { SetParameterFromUI(VibeOrgan::ReferencePitch, hz); },
                std::abs(pitch - presets[i]) < .05, kTab);
        }
        for (int i = 0; i < organ::temperamentCount; ++i) {
            const float x = 18.f + 176.f * (i % 4), y = 240.f + 38.f * (i / 4);
            Add(
                {x, y, x + 170, y + 34}, organ::temperamentNames[i],
                [this, i] { SetParameterFromUI(VibeOrgan::Temperament, i); }, temperament == i,
                kTab);
        }
        const auto width = p.GetParam(VibeOrgan::StereoWidth)->Value();
        std::snprintf(label, sizeof(label), "Stereo Width: %.1f%%", width);
        Add({18, 356, 242, 396}, label, {}, false, kCard);
        const double widths[] = {0., 25., 50., 75., 100.};
        for (int i = 0; i < 5; ++i) {
            const float x = 254.f + 92.f * i;
            Add({x, 356, x + 84, 396}, std::to_string(int(widths[i])) + "%",
                [this, value = widths[i]] { SetParameterFromUI(VibeOrgan::StereoWidth, value); },
                std::abs(width - widths[i]) < .05, kTab);
        }
        Add({18, 402, 242, 432}, "Zone placement...", [this] {
            showZones = true;
            itemsDirty = true;
        });
        const int steps[] = {-5, -1, 1, 5};
        const char *stepLabels[] = {"-5%", "-1%", "+1%", "+5%"};
        for (int i = 0; i < 4; ++i) {
            const float x = 254.f + 92.f * i;
            Add({x, 402, x + 84, 432}, stepLabels[i], [this, delta = steps[i]] {
                const auto current = p.GetParam(VibeOrgan::StereoWidth)->Value();
                SetParameterFromUI(VibeOrgan::StereoWidth, std::clamp(current + delta, 0., 100.));
            });
        }
    }

    void BuildAcousticsPage() {
        const int network = int(p.GetParam(VibeOrgan::LateEngine)->Value() + .5);
        const char *names[] = {"Single volume (one FDN)", "Coupled volumes (two FDNs)"};
        for (int i = 0; i < 2; ++i)
            Add(bounds(layout::lateNetwork(i)), names[i], [this, i] {
                SetParameterFromUI(VibeOrgan::LateEngine, i);
                itemsDirty = true;
            }, network == i, kTab);
        Add({18, 182, 718, 226},
            network ? "Nave coupled to choir, transepts or galleries: two decays"
                    : "One open volume: an even decay",
            {}, false, kCard,
            "Same RT60 and late level in both modes. They come from the organ file.");
        Add({18, 410, 718, 432}, "Wet / dry at +24 dB removes the direct sound", {}, false, kMini);
    }

    void BuildZonePage(organ::ConsoleControls &e) {
        for (int z = 0; z < int(e.zoneNames.size()); ++z) {
            const float x = 18.f + 176.f * (z % 4), y = 132.f + 36.f * (z / 4);
            Add({x, y, x + 168, y + 32}, e.zoneNames[z], [this, z] {
                selectedZone = z;
                itemsDirty = true;
            }, z == selectedZone, kTab);
        }
        auto &width = e.zoneWidth[selectedZone];
        auto &mode = e.zoneLayout[selectedZone];
        Add({18, 212, 244, 250}, "Zone Stereo Width: " +
            std::to_string(int(width.load() + .5)) + "%", {}, false, kCard);
        const int steps[] = {-100, -10, -1, 1, 10, 100};
        const char *labels[] = {"0%", "-10%", "-1%", "+1%", "+10%", "100%"};
        for (int i = 0; i < 6; ++i) {
            const float x = 254.f + 76.f * i;
            Add({x, 212, x + 68, 250}, labels[i], [this, &width, delta = steps[i]] {
                width.store(std::clamp(width.load() + delta, 0., 100.));
                itemsDirty = true;
            });
        }
        for (int i = 0; i < int(organ::pipeLayoutNames.size()); ++i) {
            const float x = 18.f + 232.f * (i % 3), y = 268.f + 50.f * (i / 3);
            Add({x, y, x + 224, y + 42}, organ::pipeLayoutNames[i], [this, &mode, i] {
                mode.store(i);
                itemsDirty = true;
            }, mode.load() == i, kTab);
        }
        Add({18, 402, 242, 432}, "Back to tuning", [this] {
            showZones = false;
            itemsDirty = true;
        });
    }
    // Rebuild controls only when the model, page or command changes.
    // MIDI notes trigger repainting only.
    void RebuildItems() {
        items.clear();
        hoveredItem = -1;
        BuildHeaderItems();
        if (model) {
            switch (page) {
            case kStops:
                BuildStopsPage(*model);
                break;
            case kRouting:
                BuildRoutingPage(*model);
                break;
            case kCouplers:
                BuildCouplersPage(*model);
                break;
            case kTremulant:
                BuildTremPage(*model);
                break;
            case kTuning:
                if (showZones)
                    BuildZonePage(*model);
                else
                    BuildTuningPage();
                break;
            case kAcoustics:
                BuildAcousticsPage();
                break;
            }
        }
        itemsDirty = false;
    }

public:
    OrganPanel(const IRECT &r, VibeOrgan &owner) : IControl(r), p(owner) {
        items.reserve(32);
        manualsUI.reserve(organ::maxDivisions);
    }

    ~OrganPanel() override {
        ReleaseActiveKey();
    }

    bool IsDirty() override {
        p.exchange.reclaim(); // GUI thread: retired banks are never destroyed by audio.
        auto current = std::atomic_load(&p.controls);
        return IControl::IsDirty() || current != model ||
               (page == kTuning &&
                (p.GetParam(VibeOrgan::ReferencePitch)->Value() != drawnPitch ||
                 int(p.GetParam(VibeOrgan::Temperament)->Value()) != drawnTemperament ||
                 p.GetParam(VibeOrgan::StereoWidth)->Value() != drawnWidth ||
                 p.tuningPending.load() != drawnPending)) ||
               (current && current->keyRevision.load() != drawnRevision) ||
               p.active.load() != drawnActive || p.hostRate.load() != drawnHostRate ||
               p.audioRate.load() != drawnAudioRate;
    }

    void Draw(IGraphics &g) override {
        auto next = std::atomic_load(&p.controls);
        if (next != model) {
            ReleaseActiveKey();
            draggingKey = false;
            model = std::move(next);
            selectedZone = 0;
            manualsUI.clear();
            itemsDirty = true;
            if (model) {
                stopPages.reset(model->divisions, model->stops);
                BuildConsoleLayout(*model);
            } else {
                stopPages.reset({}, {});
            }
        }
        if (page == kTuning) {
            const double pitch = p.GetParam(VibeOrgan::ReferencePitch)->Value();
            const int temperament = int(p.GetParam(VibeOrgan::Temperament)->Value());
            const auto width = p.GetParam(VibeOrgan::StereoWidth)->Value();
            if (pitch != drawnPitch || temperament != drawnTemperament || width != drawnWidth)
                itemsDirty = true;
            drawnPitch = pitch;
            drawnWidth = width;
            drawnTemperament = temperament;
            drawnPending = p.tuningPending.load();
        }
        ShowAcousticSliders();
        if (itemsDirty)
            RebuildItems();
        g.FillRect(background, mRECT);
        const auto *e = model.get();
        drawnRevision = e ? e->keyRevision.load() : 0;
        drawnActive = p.active.load();
        drawnHostRate = p.hostRate.load();
        drawnAudioRate = p.audioRate.load();
        DrawHeader(g, e);
        if (!e) {
            DrawItems(g);
            g.FillRoundRect(surface, bounds(layout::settings), 8.f);
            g.DrawText(TitleText(18, EAlign::Center), "Open an .organ.json instrument to start",
                       IRECT(18, 220, 718, 260));
            g.DrawText(DimText(13, EAlign::Center),
                       "Choose an instrument to enable the manuals, pedalboard and stops.",
                       IRECT(18, 264, 718, 294));
            return;
        }

        if (page == kStops)
            DrawConsole(g, *e);
        else {
            g.FillRoundRect(surface, bounds(layout::settings), 8.f);
            const char *headings[] = {"", "MIDI routing  /  Click a channel to change its destination",
                                      "Couplers  /  Choose which divisions a manual plays",
                                      "Tremulant  /  Adjust rate and depth for each division",
                                      "Tuning  /  Reference pitch, temperament and stereo width",
                                      "Acoustics  /  Late reverberation and acoustic balance"};
            DrawFittedText(g, TitleText(14), page == kTuning && showZones
                               ? "Zone placement" : headings[page], bounds(layout::settingsTitle));
        }
        if (page != kStops)
            g.DrawText(DimText(12, EAlign::Center),
                       page == kTuning && !showZones
                           ? (drawnPending ? "Release all notes to apply tuning"
                                           : "Changes apply when all pipes have released")
                           : "Changes apply at the next audio block",
                       bounds(layout::footer));
        else if (stopPages.selectedDivision() >= 0) {
            const auto &indices = stopPages.stops(stopPages.selectedTab());
            std::string info = DivisionLabel(e->divisions[stopPages.selectedDivision()].name) +
                               "  ·  " + std::to_string(indices.size()) + " stops";
            if (stopPages.pages() > 1)
                info += "  ·  Page " + std::to_string(stopPages.page() + 1) + " / " +
                        std::to_string(stopPages.pages());
            if (hoveredItem >= 0 && items[hoveredItem].style == kKnob)
                info = items[hoveredItem].title;
            DrawFittedText(g, DimText(12, EAlign::Center), info,
                           bounds(organ::ui::canChooseConvention(e->divisions)
                                      ? layout::footerWithConvention
                                      : layout::footer));
            if (indices.empty())
                g.DrawText(DimText(14, EAlign::Center), "No stops in this division",
                           bounds(layout::stopsPanel));
        }
        DrawItems(g);
    }

    void OnMouseDown(float x, float y, const IMouseMod &mod) override {
        if (!mod.L)
            return;
        if (std::atomic_load(&p.controls) != model) {
            ReleaseActiveKey();
            SetDirty(false);
            return;
        }
        if (page == kStops && PressKeyAt(x, y)) {
            draggingKey = true;
            SetDirty(false);
            return;
        }
        if (page == kTuning) {
            const double pitch = p.GetParam(VibeOrgan::ReferencePitch)->Value();
            const int temperament = int(p.GetParam(VibeOrgan::Temperament)->Value());
            const auto width = p.GetParam(VibeOrgan::StereoWidth)->Value();
            if (pitch != drawnPitch || temperament != drawnTemperament || width != drawnWidth)
                itemsDirty = true;
            drawnPitch = pitch;
            drawnWidth = width;
            drawnTemperament = temperament;
            drawnPending = p.tuningPending.load();
        }
        if (itemsDirty)
            RebuildItems();
        for (auto &i : items) {
            if (i.action && i.rect.Contains(x, y)) {
                auto fn = i.action;
                if (fn)
                    fn();
                itemsDirty = true;
                SetDirty(false);
                return;
            }
        }
    }

    void OnMouseDrag(float x, float y, float, float, const IMouseMod &) override {
        if (!draggingKey)
            return;
        if (std::atomic_load(&p.controls) != model) {
            ReleaseActiveKey();
            draggingKey = false;
            SetDirty(false);
            return;
        }
        PressKeyAt(x, y);
        SetDirty(false);
    }

    void OnMouseUp(float, float, const IMouseMod &) override {
        if (!draggingKey)
            return;
        draggingKey = false;
        ReleaseActiveKey();
        SetDirty(false);
    }

    // The footer reveals the full name without covering controls.
    void OnMouseOver(float x, float y, const IMouseMod &) override {
        int hit = -1;
        if (!draggingKey && !itemsDirty)
            for (int i = 0; i < int(items.size()); ++i)
                if (items[i].action && items[i].rect.Contains(x, y)) {
                    hit = i;
                    break;
                }
        if (hit != hoveredItem) {
            hoveredItem = hit;
            SetDirty(false);
        }
    }

    void OnMouseOut() override {
        if (!draggingKey && hoveredItem < 0)
            return;

        hoveredItem = -1;
        draggingKey = false;
        ReleaseActiveKey();
        SetDirty(false);
    }
};
igraphics::IControl *CreateOrganPanel(const igraphics::IRECT &r, VibeOrgan &owner) {
    return new OrganPanel(r, owner);
}
#endif
