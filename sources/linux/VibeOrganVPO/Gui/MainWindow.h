#pragma once

#include "UI/ConsoleController.h"

#include <QWidget>

#include <array>
#include <memory>

class QApplication;
class QPushButton;
class QStackedWidget;
class QTimer;

namespace vpo::ui {
class Canvas;
class ConsoleTab;
class SettingsPageWidget;

// Fusion style with the console's grey palette, also for the settings pages.
void applyTheme(QApplication &application);

// The VibeOrgan VPO window: the console tab and the five settings pages, with the page
// buttons along the bottom edge as on Windows. A 16 ms timer shows the controller's
// snapshots; every action is a command posted to the controller's control thread.
class MainWindow : public QWidget {
    Q_OBJECT
public:
    explicit MainWindow(ConsoleController &controller, QWidget *parent = nullptr);
    ~MainWindow() override;

    void showPage(SettingsPage page);
    SettingsPage page() const noexcept { return page_; }
    Canvas &canvas() const noexcept { return *canvas_; }
    // Runs one display refresh; the timer calls it, tests call it directly.
    void tick();

private:
    ConsoleController &controller_;
    Canvas *canvas_ = nullptr;
    std::unique_ptr<ConsoleTab> console_;
    QStackedWidget *stack_ = nullptr;
    std::array<SettingsPageWidget *, 5> pages_{};
    std::array<QPushButton *, 6> tabs_{};
    QTimer *timer_ = nullptr;
    SettingsPage page_ = SettingsPage::Console;
};
}
