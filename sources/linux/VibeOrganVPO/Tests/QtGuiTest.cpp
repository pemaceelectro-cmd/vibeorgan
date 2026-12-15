// Qt window test, run without a display (QT_QPA_PLATFORM=offscreen): loads an organ through
// the controller with simulated MIDI and no audio device, plays the console with the mouse
// and visits every settings page.
#include "Canvas.h"
#include "MainWindow.h"
#include "MIDI/MidiInput.h"
#include "UI/ConsoleGeometry.h"

#include <QApplication>
#include <QComboBox>
#include <QImage>
#include <QLabel>
#include <QTest>

#include <chrono>
#include <functional>
#include <iostream>
#include <stdexcept>

using namespace vpo;
using namespace vpo::ui;

namespace {
void check(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}

// Runs the window's display refresh until the condition holds.
bool waitFor(MainWindow &window, const std::function<bool()> &condition, int seconds = 120) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (std::chrono::steady_clock::now() < end) {
        QApplication::processEvents();
        window.tick();
        if (condition())
            return true;
        QTest::qWait(10);
    }
    return false;
}

// VPO_QT_SCREENSHOTS=<folder> saves the window as <folder>/vpo-<name>.png for review.
void screenshot(QWidget &window, const std::string &name) {
    if (const char *folder = std::getenv("VPO_QT_SCREENSHOTS"); folder && *folder) {
        QApplication::processEvents();
        window.grab().save(QString::fromUtf8(folder) + "/vpo-" + QString::fromStdString(name) +
                           ".png");
    }
}

QPoint pixel(const Canvas &canvas, float x, float y) {
    return {static_cast<int>(x * canvas.Scale()), static_cast<int>(y * canvas.Scale())};
}

void run(const char *organ) {
    ControllerOptions options;
    options.liveAudio = false;
    options.organ = std::filesystem::u8path(organ);
    ConsoleController controller(std::make_unique<SimulatedMidiBackend>(), options);
    MainWindow window(controller);
    window.resize(1280, 800);
    window.show();
    check(QTest::qWaitForWindowExposed(&window), "the window is shown");

    check(waitFor(window, [&] {
              const auto snapshot = controller.snapshot();
              return snapshot && snapshot->layout && !snapshot->loading;
          }),
          "the organ loads");
    const auto layout = controller.snapshot()->layout;
    check(waitFor(window, [&] {
              return window.windowTitle().contains(QString::fromStdString(layout->organName));
          }),
          "the window title names the organ");
    std::cout << "Loaded: " << layout->organName << '\n';

    auto &canvas = window.canvas();
    const auto geometry =
        computeConsoleGeometry(geometryInput(layout.get(), canvas.Width(), canvas.Height()));
    const QImage image = canvas.grab().toImage();
    check(!image.isNull() && image.pixelColor(image.width() / 2, image.height() / 2) !=
                                 image.pixelColor(1, 1),
          "the console is drawn");
    screenshot(window, "console");

    // Toggle the first stop of the first jamb with a click.
    const int division = layout->jambs.at(0);
    const int stop = layout->divisions.at(division).stops.at(0);
    const auto &slot = geometry.columns.at(0).slots.at(0);
    const bool drawn = controller.snapshot()->stops.at(stop);
    QTest::mouseClick(&canvas, Qt::LeftButton, {},
                      pixel(canvas, (slot.l + slot.r) / 2, (slot.t + slot.b) / 2));
    check(waitFor(window, [&] { return controller.snapshot()->stops.at(stop) != drawn; }, 20),
          "a click toggles the stop");
    std::cout << (drawn ? "Pushed in " : "Drew ") << layout->stops.at(stop).name << '\n';

    // Hold a key of the first manual, then release it.
    const int manual = layout->manuals.at(0);
    const auto &keys = geometry.manuals.at(0).keys;
    const auto key = pixel(canvas, (keys.l + keys.r) / 2, keys.b - 3);
    QTest::mousePress(&canvas, Qt::LeftButton, {}, key);
    check(waitFor(window, [&] { return controller.snapshot()->held.at(manual).any(); }, 20),
          "pressing a key holds it");
    QTest::mouseRelease(&canvas, Qt::LeftButton, {}, key);
    check(waitFor(window, [&] { return controller.snapshot()->held.at(manual).none(); }, 20),
          "releasing the key lets it go");

    // Every settings page receives its snapshot.
    for (const auto page : {SettingsPage::Midi, SettingsPage::Registrations, SettingsPage::Audio,
                            SettingsPage::Organ, SettingsPage::Performance}) {
        window.showPage(page);
        check(waitFor(window, [&] {
                  const auto settings = controller.settingsSnapshot();
                  return settings && settings->page == page;
              }, 20),
              "a settings page receives its snapshot");
        window.tick();
        screenshot(window, "page" + std::to_string(static_cast<int>(page)));
    }
    // The organ page names the organ and lists the temperaments.
    window.showPage(SettingsPage::Organ);
    check(waitFor(window, [&] {
              for (auto *label : window.findChildren<QLabel *>())
                  if (label->isVisible() && label->text().contains(
                                                QString::fromStdString(layout->organName)))
                      return true;
              return false;
          }, 20),
          "the organ page shows the organ");
    bool temperaments = false;
    for (auto *combo : window.findChildren<QComboBox *>())
        temperaments |= combo->isVisible() && combo->count() == 11;
    check(temperaments, "the organ page lists the temperaments");

    window.showPage(SettingsPage::Console);
    check(waitFor(window, [&] { return controller.snapshot()->stops.at(stop) != drawn; }, 5),
          "the console comes back with its state");
    std::cout << "Qt window test passed\n";
}
}

int main(int argc, char **argv) {
    QApplication application(argc, argv);
    applyTheme(application);
    if (argc != 2) {
        std::cerr << "Usage: vibeorgan_vpo_qt_test <instrument.organ.json>\n";
        return 2;
    }
    try {
        run(argv[1]);
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "FAILED: " << error.what() << '\n';
        return 1;
    }
}
