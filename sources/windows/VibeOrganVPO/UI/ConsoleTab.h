#pragma once

#include "UI/ConsoleController.h"
#include "UI/ConsoleWidgets.h"

#include <map>
#include <memory>
#include <vector>

namespace vpo::ui {
// Builds the Console tab from the loaded organ and keeps it in step with the
// controller's snapshots. Runs on the UI thread; controls belong to Canvas.
class ConsoleTab {
public:
    ConsoleTab(ConsoleController &controller, std::function<void(Canvas &)> navigation)
        : controller_(controller), navigation_(std::move(navigation)) {}

    // Rebuilds every control for the current window size.
    void Layout(Canvas &g);
    // Display timer: adopts a newer snapshot and performs deferred rebuilds.
    void Tick(Canvas &g);

private:
    struct Slot {
        enum class Kind { Stop, Tremulant, Coupler } kind;
        int index; // Stop, division or coupler index.
    };

    void build(Canvas &g);
    void apply(const ConsoleSnapshot &snapshot);
    std::vector<Slot> jambItems(int division) const;
    void openOrgan(Canvas &g);
    // Right-click menu with MIDI Learn and MIDI Unlearn for one console control.
    template <typename T>
    T *learnable(Canvas &g, T *control, MidiControlKind kind, std::string id, std::string label);
    void showLearnMenu(HWND owner, POINT screen, const MidiControlTarget &target,
                       const std::string &label);
    void post(UiCommand command) {
        controller_.post(std::move(command));
    }

    ConsoleController &controller_;
    std::function<void(Canvas &)> navigation_;
    std::shared_ptr<const ConsoleSnapshot> snapshot_;
    std::shared_ptr<const ConsoleLayoutModel> builtLayout_;
    std::uint64_t shownRevision_ = 0;
    bool rebuild_ = false;
    std::map<std::string, std::size_t> pages_; // By division ID, kept across rebuilds.

    // Owned by Canvas; valid until the next rebuild.
    TextView *title_ = nullptr;
    TextView *status_ = nullptr;
    TextView *bankLabel_ = nullptr;
    ConsoleButton *record_ = nullptr;
    ConsoleButton *recordMode_ = nullptr; // Start on the first note.
    ConsoleButton *set_ = nullptr;
    ConsoleButton *cancel_ = nullptr;
    ConsoleButton *previous_ = nullptr;
    ConsoleButton *next_ = nullptr;
    std::vector<ConsoleButton *> stops_;      // By stop index, null when on another page.
    std::vector<ConsoleButton *> couplers_;   // By coupler index.
    std::vector<ConsoleButton *> tremulants_; // By division index.
    std::vector<ConsoleButton *> generals_;
    std::vector<ConsoleButton *> divisionals_;
    std::vector<std::pair<int, KeyboardView *>> keyboards_;
    std::vector<ShoeControl *> expressions_;
    ShoeControl *crescendo_ = nullptr;
    ShoeControl *wet_ = nullptr;    // Wet/dry balance in dB.
    ShoeControl *volume_ = nullptr; // Master volume in dB.
};
}
