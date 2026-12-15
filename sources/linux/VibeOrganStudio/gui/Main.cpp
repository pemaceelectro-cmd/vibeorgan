// VibeOrgan Studio (Qt): vibeorgan_studio [examples-folder]
// Without a folder, the file dialogs start in the installed examples, if any.
#include "StudioWindow.h"

#include <QApplication>
#include <QIcon>
#include <QMessageBox>

#include <cstdlib>
#include <iostream>

namespace {
studio::fs::path examplesFolder(int argc, char** argv) {
    namespace fs = studio::fs;
    std::error_code error;
    if (argc > 1)
        return fs::absolute(fs::u8path(argv[1]), error);
    std::vector<fs::path> candidates;
    if (const char* folder = std::getenv("VIBEORGAN_EXAMPLES_DIR"); folder && *folder)
        candidates.push_back(fs::u8path(folder));
    const auto here = fs::u8path(QCoreApplication::applicationDirPath().toStdString());
    candidates.push_back(here / "examples");
    candidates.push_back(here / "../share/vibeorgan-studio/examples");
    candidates.push_back("/usr/local/share/vibeorgan-studio/examples");
    candidates.push_back("/usr/share/vibeorgan-studio/examples");
#ifdef VIBEORGAN_EXAMPLES_DIR
    candidates.push_back(fs::u8path(VIBEORGAN_EXAMPLES_DIR));
#endif
    for (const auto& candidate : candidates)
        if (fs::is_directory(candidate, error))
            return fs::weakly_canonical(candidate, error);
    return {};
}
}

int main(int argc, char** argv) {
    QApplication application(argc, argv);
    QApplication::setApplicationName("VibeOrgan Studio");
    QApplication::setDesktopFileName("vibeorgan-studio");
    QApplication::setWindowIcon(QIcon::fromTheme("vibeorgan-studio"));
    studio::gui::applyTheme(application);
    try {
        studio::Session session;
        studio::gui::StudioWindow window(session, examplesFolder(argc, argv).u8string());
        window.show();
        return application.exec();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        QMessageBox::critical(nullptr, "VibeOrgan Studio", QString::fromStdString(error.what()));
        return 1;
    }
}
