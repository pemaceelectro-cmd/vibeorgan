// VibeOrgan VPO desktop application (Qt 6).
// Usage: VibeOrganVPOApp [<instrument.organ.json>] [--session FILE]
#include "MainWindow.h"

#include "Configuration/SessionSerializer.h"
#include "MIDI/MidiInput.h"

#include <QApplication>
#include <QIcon>
#include <QMessageBox>

#include <filesystem>
#include <iostream>
#include <optional>

namespace {
struct Arguments {
    std::optional<std::filesystem::path> organ;
    std::filesystem::path session;
};

Arguments parseArguments(const QStringList &values) {
    Arguments result;
    for (int i = 1; i < values.size(); ++i) {
        const auto value = values[i].toStdString();
        if (value == "--session" && i + 1 < values.size())
            result.session = std::filesystem::u8path(values[++i].toStdString());
        else
            result.organ = std::filesystem::u8path(value);
    }
    if (result.session.empty())
        result.session = vpo::SessionSerializer::lastSessionPath();
    return result;
}
}

int main(int argc, char **argv) {
    QApplication application(argc, argv);
    QApplication::setApplicationName("VibeOrgan VPO");
    QApplication::setDesktopFileName("vibeorgan-vpo");
    QApplication::setWindowIcon(QIcon::fromTheme("vibeorgan-vpo"));
    vpo::ui::applyTheme(application);
    try {
        const auto arguments = parseArguments(QApplication::arguments());
        vpo::ui::ControllerOptions options;
        options.sessionPath = arguments.session;
        options.organ = arguments.organ;
        // The controller saves the session and closes the audio stream when it is destroyed,
        // after the window.
        vpo::ui::ConsoleController controller(vpo::makeSystemMidiBackend(), options);
        vpo::ui::MainWindow window(controller);
        window.show();
        return QApplication::exec();
    } catch (const std::exception &error) {
        std::cerr << "VibeOrgan VPO: " << error.what() << '\n';
        QMessageBox::critical(nullptr, "VibeOrgan VPO", QString::fromStdString(error.what()));
        return 1;
    }
}
