#include "ConsoleTab.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include <QAction>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QMenu>

#include <cstdlib>

namespace vpo::ui {
namespace {
const char *const previousArrow = "\xe2\x80\xb9";
const char *const nextArrow = "\xe2\x80\xba";

// Folder offered first when no organ is loaded: VIBEORGAN_ORGANS_DIR, then the example organs
// of an installed copy (share/vibeorgan-vpo/organs), then the repository's examples.
QString organsFolder() {
    if (const char *folder = std::getenv("VIBEORGAN_ORGANS_DIR"); folder && *folder)
        return QString::fromUtf8(folder);
    const QStringList candidates = {
        QCoreApplication::applicationDirPath() + "/../share/vibeorgan-vpo/organs",
        "/usr/local/share/vibeorgan-vpo/organs", "/usr/share/vibeorgan-vpo/organs",
        QString::fromUtf8(VIBEORGAN_EXAMPLE_ORGANS)};
    for (const auto &candidate : candidates)
        if (QDir(candidate).exists())
            return QDir(candidate).absolutePath();
    return QDir::homePath();
}

// Fader travel in dB. Saved levels outside it (down to -80 dB) keep their value and show at
// the end of the travel until the fader moves.
constexpr double faderBottom = -60, faderTop = 12;

double faderDb(double position) {
    return std::round((faderBottom + position * (faderTop - faderBottom)) * 10) / 10;
}

double faderPosition(double db) {
    return std::clamp((db - faderBottom) / (faderTop - faderBottom), 0., 1.);
}

bool continuousTarget(MidiControlKind kind) {
    return kind == MidiControlKind::Expression || kind == MidiControlKind::Crescendo;
}

bool keyboardTarget(MidiControlKind kind) {
    return kind == MidiControlKind::Manual || kind == MidiControlKind::Pedalboard;
}

// Stops, couplers and tremulants accept a toggle or separate on and off messages.
bool switchTarget(MidiControlKind kind) {
    return kind == MidiControlKind::Stop || kind == MidiControlKind::Coupler ||
           kind == MidiControlKind::Tremulant;
}
}

template <typename T>
T *ConsoleTab::learnable(Canvas &g, T *control, MidiControlKind kind, std::string id,
                         std::string label) {
    if (id.empty() && (keyboardTarget(kind) || switchTarget(kind) || continuousTarget(kind) ||
                       kind == MidiControlKind::Piston))
        return control;
    control->SetContextMenu(
        [this, &g, target = MidiControlTarget{kind, std::move(id)}, label](QPoint screen) {
            showLearnMenu(g, screen, target, label);
        });
    return control;
}

void ConsoleTab::showLearnMenu(Canvas &g, QPoint screen, const MidiControlTarget &target,
                               const std::string &label) {
    enum Choice { None, Learn, LearnOn, LearnOff, Unlearn, CancelLearn };
    bool learned = false;
    bool armed = false;
    if (snapshot_) {
        learned = std::find(snapshot_->learnedTargets.begin(), snapshot_->learnedTargets.end(),
                            target) != snapshot_->learnedTargets.end();
        armed = snapshot_->learnTarget.has_value();
    }
    QMenu menu(&g);
    menu.addAction(QString::fromStdString(label))->setEnabled(false);
    menu.addSeparator();
    const auto add = [&menu](const char *text, Choice value, bool enabled = true) {
        auto *action = menu.addAction(QString::fromUtf8(text));
        action->setData(static_cast<int>(value));
        action->setEnabled(enabled);
    };
    if (switchTarget(target.kind)) {
        add("MIDI Learn (toggle)", Learn);
        add("MIDI Learn (on)", LearnOn);
        add("MIDI Learn (off)", LearnOff);
    } else {
        add("MIDI Learn", Learn);
    }
    add("MIDI Unlearn", Unlearn, learned);
    if (armed)
        add("Cancel MIDI Learn", CancelLearn);
    const auto *picked = menu.exec(screen);
    const int choice = picked ? picked->data().toInt() : None;

    MidiLearnMode mode = MidiLearnMode::Activation;
    if (keyboardTarget(target.kind))
        mode = MidiLearnMode::Keyboard;
    else if (continuousTarget(target.kind))
        mode = MidiLearnMode::Continuous;
    else if (switchTarget(target.kind))
        mode = MidiLearnMode::Toggle;
    switch (choice) {
    case LearnOn:
        mode = MidiLearnMode::Activation;
        [[fallthrough]];
    case Learn:
        post(ConsoleMidiLearn{{target, mode}, label});
        break;
    case LearnOff:
        post(ConsoleMidiLearn{{target, MidiLearnMode::Deactivation}, label});
        break;
    case Unlearn:
        post(ConsoleMidiUnlearn{target, label});
        break;
    case CancelLearn:
        post(MidiLearnDecision::Cancel);
        break;
    default:
        break;
    }
}

std::vector<ConsoleTab::Slot> ConsoleTab::jambItems(int division) const {
    const auto &model = *builtLayout_;
    const auto &item = model.divisions[division];
    std::vector<Slot> slots;
    for (const int stop : item.stops)
        slots.push_back({Slot::Kind::Stop, stop});
    slots.push_back({Slot::Kind::Tremulant, division});
    for (const int coupler : item.couplers)
        slots.push_back({Slot::Kind::Coupler, coupler});
    return slots;
}

void ConsoleTab::Layout(Canvas &g) {
    if (!snapshot_) {
        shownRevision_ = controller_.revision();
        snapshot_ = controller_.snapshot();
    }
    build(g);
}

void ConsoleTab::Tick(Canvas &g) {
    const auto revision = controller_.revision();
    if (revision != shownRevision_) {
        shownRevision_ = revision;
        auto latest = controller_.snapshot();
        if (latest) {
            rebuild_ |= !snapshot_ || latest->layout != builtLayout_;
            snapshot_ = std::move(latest);
            if (!rebuild_)
                apply(*snapshot_);
        }
    }
    if (rebuild_) {
        rebuild_ = false;
        build(g);
    }
}

void ConsoleTab::build(Canvas &g) {
    // Controls are about to be destroyed: return their keys to the console first.
    g.RemoveAllControls();
    title_ = status_ = bankLabel_ = nullptr;
    record_ = recordMode_ = nullptr;
    set_ = cancel_ = previous_ = next_ = nullptr;
    stops_.clear();
    couplers_.clear();
    tremulants_.clear();
    generals_.clear();
    divisionals_.clear();
    keyboards_.clear();
    expressions_.clear();
    crescendo_ = wet_ = volume_ = nullptr;

    auto layout = snapshot_ ? snapshot_->layout : nullptr;
    if (layout != builtLayout_) {
        std::string caption = "VibeOrgan VPO";
        if (layout)
            caption += " | " + layout->organName;
        g.SetWindowTitle(caption.c_str());
    }
    builtLayout_ = std::move(layout);
    const ConsoleLayoutModel *model = builtLayout_.get();
    const auto geometry = computeConsoleGeometry(
        geometryInput(model, static_cast<float>(g.Width()), static_cast<float>(g.Height())));
    const float font = geometry.fontSize;
    const auto add = [&g](auto *control) {
        g.AttachControl(control);
        return control;
    };

    std::vector<Rect> panels, wells;
    std::vector<Backdrop::Caption> captions;
    if (model) {
        for (const auto &column : geometry.columns)
            panels.push_back(column.frame);
        panels.push_back(geometry.keyslip);
        for (const auto *rows : {&geometry.manuals, &geometry.pedals})
            for (const auto &row : *rows)
                wells.push_back({row.keys.l - 3, row.keys.t - 2, row.keys.r + 3, row.keys.b + 2});
    } else {
        panels.push_back(geometry.jambs);
        const Rect message{geometry.jambs.l, geometry.jambs.t, geometry.jambs.r,
                           (geometry.jambs.t + geometry.jambs.b) * .5f};
        captions.push_back({message, "Load an organ (.organ.json) to build its console.",
                            font * 1.2f, true});
        captions.push_back({{message.l, message.b, message.r, message.b + font * 2.5f},
                            "Stops, couplers, keyboards and pistons follow its composition.", font,
                            true});
    }
    add(new Backdrop(toBounds(geometry.bounds), panels, wells, captions, geometry.header));

    // Header.
    add(new TextView(toBounds(geometry.brand), "VibeOrgan VPO", font * 1.25f,
                     TextView::Tone::Title));
    auto *tab = add(new ConsoleButton(toBounds(geometry.tab), "Console", ButtonStyle::Tab, font, {}));
    tab->SetIgnoreMouse(true); // The current tab indicator, not a button.
    title_ = add(new TextView(toBounds(geometry.title), "", font * 1.15f, TextView::Tone::Title));
    status_ = add(new TextView(toBounds(geometry.status), "", font * .92f, TextView::Tone::Muted));
    add(new ConsoleButton(toBounds(geometry.load), "Load organ...", ButtonStyle::Action, font,
                          [this, &g] { openOrgan(g); }));
    record_ = add(new ConsoleButton(toBounds(geometry.record), "Record", ButtonStyle::Record, font,
                                    [this] { post(ToggleRecording{}); }));
    recordMode_ = add(new ConsoleButton(toBounds(geometry.recordMode), "On 1st note",
                                        ButtonStyle::Action, font, [this] {
                                            if (snapshot_)
                                                post(SetRecordOnFirstNote{
                                                    !snapshot_->recordOnFirstNote});
                                        }));
    add(new ConsoleButton(toBounds(geometry.panic), "Panic", ButtonStyle::Danger, font, [this, &g] {
        g.CancelPointers();
        post(Panic{});
    }));
    if (!model) {
        if (snapshot_)
            apply(*snapshot_);
        return;
    }

    stops_.assign(model->stops.size(), nullptr);
    couplers_.assign(model->couplers.size(), nullptr);
    tremulants_.assign(model->divisions.size(), nullptr);
    divisionals_.assign(model->divisionalPistons.size(), nullptr);

    // Jambs, generated from the composition.
    for (std::size_t c = 0; c < geometry.columns.size(); ++c) {
        const int division = model->jambs[c];
        const auto &item = model->divisions[division];
        const auto &column = geometry.columns[c];
        auto &page = pages_[item.id];
        page = std::min(page, column.pages - 1);
        const auto heading = column.pages > 1 ? item.label + "  " + std::to_string(page + 1) + "/" +
                                                    std::to_string(column.pages)
                                              : item.label;
        add(new TextView(toBounds(column.title), heading, font * 1.05f, TextView::Tone::Title));
        if (column.pages > 1) {
            const auto pages = column.pages;
            const auto id = item.id;
            add(new ConsoleButton(toBounds(column.previous), previousArrow, ButtonStyle::Page,
                                  font * 1.3f, [this, id, pages] {
                                      pages_[id] = (pages_[id] + pages - 1) % pages;
                                      rebuild_ = true; // Never destroy a control in its handler.
                                  }));
            add(new ConsoleButton(toBounds(column.next), nextArrow, ButtonStyle::Page, font * 1.3f,
                                  [this, id, pages] {
                                      pages_[id] = (pages_[id] + 1) % pages;
                                      rebuild_ = true;
                                  }));
        }
        for (std::size_t i = 0; i < column.pistons.size() && i < item.pistons.size(); ++i) {
            const int piston = item.pistons[i];
            const auto id = model->divisionalPistons[piston];
            divisionals_[piston] = learnable(
                g,
                add(new ConsoleButton(toBounds(column.pistons[i]), std::to_string(i + 1),
                                      ButtonStyle::Piston, font,
                                      [this, id] { post(ConsoleCommand{PressPiston{id}}); })),
                MidiControlKind::Piston, id, item.label + " piston " + std::to_string(i + 1));
        }
        const auto items = jambItems(division);
        for (std::size_t s = 0; s < column.slots.size(); ++s) {
            const std::size_t index = page * column.slots.size() + s;
            if (index >= items.size())
                break;
            const auto slot = items[index];
            const auto bounds = toBounds(column.slots[s]);
            switch (slot.kind) {
            case Slot::Kind::Stop: {
                const int stop = slot.index;
                stops_[stop] = learnable(
                    g,
                    add(new ConsoleButton(
                        bounds, model->stops[stop].name, ButtonStyle::Drawstop, font, [this, stop] {
                            post(ConsoleCommand{SetStop{builtLayout_->stops[stop].id,
                                                        !snapshot_->stops[stop]}});
                        })),
                    MidiControlKind::Stop, model->stops[stop].id,
                    "Stop: " + model->stops[stop].name + " (" + item.label + ")");
                break;
            }
            case Slot::Kind::Tremulant: {
                const int d = slot.index;
                tremulants_[d] = learnable(
                    g,
                    add(new ConsoleButton(bounds, "Tremulant", ButtonStyle::Tremulant, font,
                                          [this, d] {
                                              post(SetTremulantEnabled{
                                                  builtLayout_->divisions[d].tremulantId,
                                                  !snapshot_->tremulants[d]});
                                          })),
                    MidiControlKind::Tremulant, model->divisions[d].tremulantId,
                    "Tremulant: " + model->divisions[d].label);
                break;
            }
            case Slot::Kind::Coupler: {
                const int coupler = slot.index;
                couplers_[coupler] = learnable(
                    g,
                    add(new ConsoleButton(
                        bounds, model->couplers[coupler].label, ButtonStyle::Coupler, font,
                        [this, coupler] {
                            post(ConsoleCommand{SetCoupler{builtLayout_->couplers[coupler].id,
                                                           !snapshot_->couplers[coupler]}});
                        })),
                    MidiControlKind::Coupler, model->couplers[coupler].id,
                    "Coupler: " + model->couplers[coupler].label);
                break;
            }
            }
        }
    }

    // Keyslip: combination memory and sequencer.
    if (model->banks > 1) {
        const unsigned banks = model->banks;
        add(new ConsoleButton(toBounds(geometry.bankPrevious), previousArrow, ButtonStyle::Page,
                              font * 1.3f, [this, banks] {
                                  post(ConsoleCommand{
                                      SelectCombinationBank{(snapshot_->bank + banks - 1) % banks}});
                              }));
        add(new ConsoleButton(toBounds(geometry.bankNext), nextArrow, ButtonStyle::Page, font * 1.3f,
                              [this, banks] {
                                  post(ConsoleCommand{
                                      SelectCombinationBank{(snapshot_->bank + 1) % banks}});
                              }));
    }
    bankLabel_ = add(new TextView(toBounds(geometry.bank), "", font, TextView::Tone::Normal, true));
    set_ = learnable(
        g, add(new ConsoleButton(toBounds(geometry.set), "Set", ButtonStyle::Action, font, [this] {
            post(ConsoleCommand{ArmCombinationSet{!snapshot_->setArmed}});
        })),
        MidiControlKind::CombinationSet, "", "Set combination");
    for (std::size_t i = 0; i < geometry.generals.size(); ++i) {
        const auto id = model->generalPistons[i];
        generals_.push_back(learnable(
            g,
            add(new ConsoleButton(toBounds(geometry.generals[i]), std::to_string(i + 1),
                                  ButtonStyle::Piston, font,
                                  [this, id] { post(ConsoleCommand{PressPiston{id}}); })),
            MidiControlKind::Piston, id, "General piston " + std::to_string(i + 1)));
    }
    cancel_ = learnable(g,
                        add(new ConsoleButton(toBounds(geometry.cancel), "Cancel",
                                              ButtonStyle::Action, font,
                                              [this] { post(ConsoleCommand{GeneralCancel{}}); })),
                        MidiControlKind::GeneralCancel, "", "General cancel");
    previous_ = learnable(g,
                          add(new ConsoleButton(toBounds(geometry.previous),
                                                std::string(previousArrow) + " Prev",
                                                ButtonStyle::Action, font, [this] {
                                                    post(ConsoleCommand{
                                                        NavigateRegistration{false}});
                                                })),
                          MidiControlKind::PreviousRegistration, "", "Previous registration");
    next_ = learnable(g,
                      add(new ConsoleButton(toBounds(geometry.next),
                                            std::string("Next ") + nextArrow, ButtonStyle::Action,
                                            font, [this] {
                                                post(ConsoleCommand{NavigateRegistration{true}});
                                            })),
                      MidiControlKind::NextRegistration, "", "Next registration");

    // Keyboards, generated from the divisions' compasses.
    const auto addKeyboard = [&](int division, const KeyboardGeometry &row, bool pedal) {
        const auto &item = model->divisions[division];
        add(new TextView(toBounds(row.label), item.label, font, TextView::Tone::Title));
        const auto id = item.id;
        keyboards_.emplace_back(
            division,
            learnable(g,
                      add(new KeyboardView(toBounds(row.keys), item.low, item.high, pedal,
                                           [this, id](int note, bool down) {
                                               post(ConsoleCommand{
                                                   SetKey{id, note, down, KeySource::Console}});
                                           })),
                      pedal ? MidiControlKind::Pedalboard : MidiControlKind::Manual, id,
                      "Keyboard: " + item.label));
    };
    for (std::size_t i = 0; i < geometry.manuals.size(); ++i)
        addKeyboard(model->manuals[i], geometry.manuals[i], false);
    for (std::size_t i = 0; i < geometry.pedals.size(); ++i)
        addKeyboard(model->pedalboards[i], geometry.pedals[i], true);

    // Expression shoes, then the crescendo pedal.
    for (std::size_t i = 0; i < model->expressions.size(); ++i) {
        const auto id = model->expressions[i].id;
        expressions_.push_back(learnable(
            g,
            add(new ShoeControl(toBounds(geometry.sliders[i]), model->expressions[i].label, font,
                                0,
                                [this, id](double v) {
                                    post(ConsoleCommand{SetExpression{id, v}});
                                })),
            MidiControlKind::Expression, id, "Expression: " + model->expressions[i].label));
    }
    const auto crescendoId = model->crescendoId;
    const auto crescendoSlot = model->expressions.size();
    crescendo_ = learnable(g,
                           add(new ShoeControl(toBounds(geometry.sliders[crescendoSlot]), "Cresc.", font,
                                               model->crescendoLevels,
                                               [this, crescendoId](double v) {
                                                   post(ConsoleCommand{
                                                       SetCrescendo{crescendoId, v}});
                                               })),
                           MidiControlKind::Crescendo, crescendoId, "Crescendo");

    // Output faders in dB: wet/dry balance and master volume.
    const auto fader = [&](std::size_t slot, const char *label, SetLevel::Kind kind) {
        auto *control = add(new ShoeControl(toBounds(geometry.sliders[slot]), label, font, 0,
                                            [this, kind](double v) {
                                                post(SetLevel{kind, faderDb(v)});
                                            }));
        control->SetReadout(
            [](double v) {
                char text[16];
                std::snprintf(text, sizeof(text), "%+.1f", faderDb(v));
                return std::string(text);
            },
            0.5 / (faderTop - faderBottom));
        return control;
    };
    wet_ = fader(crescendoSlot + 1, "Wet dB", SetLevel::Kind::Wet);
    volume_ = fader(crescendoSlot + 2, "Vol. dB", SetLevel::Kind::Gain);
    apply(*snapshot_);
}

void ConsoleTab::apply(const ConsoleSnapshot &snapshot) {
    const auto *model = snapshot.layout.get();
    if (title_)
        title_->SetText(model ? model->organName : "No organ loaded", TextView::Tone::Title);
    if (status_) {
        if (!snapshot.error.empty())
            status_->SetText(snapshot.error, TextView::Tone::Error);
        else
            status_->SetText(snapshot.status, TextView::Tone::Muted);
    }
    if (record_) {
        using Recording = ConsoleSnapshot::Recording;
        record_->SetLit(snapshot.recording != Recording::Off);
        record_->SetLabel(snapshot.recording == Recording::Off         ? "Record"
                          : snapshot.recording == Recording::Waiting   ? "Armed"
                          : snapshot.recording == Recording::Finishing ? "Ending..."
                                                                        : "Stop");
    }
    if (recordMode_)
        recordMode_->SetLit(snapshot.recordOnFirstNote);
    if (!model || model != builtLayout_.get())
        return;
    for (std::size_t i = 0; i < stops_.size(); ++i)
        if (stops_[i]) {
            stops_[i]->SetLit(snapshot.stops[i]);
            stops_[i]->SetMarked(snapshot.effectiveStops[i] && !snapshot.stops[i]);
        }
    for (std::size_t i = 0; i < couplers_.size(); ++i)
        if (couplers_[i]) {
            couplers_[i]->SetLit(snapshot.couplers[i]);
            couplers_[i]->SetMarked(snapshot.effectiveCouplers[i] && !snapshot.couplers[i]);
        }
    for (std::size_t i = 0; i < tremulants_.size(); ++i)
        if (tremulants_[i])
            tremulants_[i]->SetLit(snapshot.tremulants[i]);
    for (std::size_t i = 0; i < generals_.size(); ++i) {
        generals_[i]->SetLit(snapshot.generalActive[i]);
        generals_[i]->SetMarked(snapshot.generalStored[i]);
    }
    for (std::size_t i = 0; i < divisionals_.size(); ++i)
        if (divisionals_[i]) {
            divisionals_[i]->SetLit(snapshot.divisionalActive[i]);
            divisionals_[i]->SetMarked(snapshot.divisionalStored[i]);
        }
    set_->SetLit(snapshot.setArmed);
    previous_->SetActive(snapshot.canNavigate);
    next_->SetActive(snapshot.canNavigate);
    bankLabel_->SetText("Bank " + std::to_string(snapshot.bank + 1) + "/" +
                            std::to_string(model->banks),
                        TextView::Tone::Normal);
    for (const auto &[division, keyboard] : keyboards_)
        keyboard->SetKeys(snapshot.held[division], snapshot.sounding[division]);
    for (std::size_t i = 0; i < expressions_.size(); ++i)
        expressions_[i]->SetValue(snapshot.expression[i], 0);
    crescendo_->SetValue(snapshot.crescendo, snapshot.crescendoLevel);
    wet_->SetValue(faderPosition(snapshot.wetDb), 0);
    volume_->SetValue(faderPosition(snapshot.gainDb), 0);
}

void ConsoleTab::openOrgan(Canvas &g) {
    g.CancelPointers();
    QString folder;
    if (builtLayout_ && !builtLayout_->organPath.empty())
        folder = QString::fromStdString(builtLayout_->organPath.parent_path().u8string());
    else
        folder = organsFolder();
    const auto file = QFileDialog::getOpenFileName(
        &g, "Load organ", folder, "VibeOrgan instruments (*.organ.json);;JSON files (*.json)");
    if (!file.isEmpty())
        post(LoadOrgan{std::filesystem::u8path(file.toStdString())});
}
}
