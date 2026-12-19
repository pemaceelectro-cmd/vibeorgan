#include "MainWindow.h"

#include "Canvas.h"
#include "ConsoleTab.h"
#include "SettingsPages.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QPalette>
#include <QStyleFactory>
#include <QPushButton>
#include <QShortcut>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>

namespace vpo::ui {
namespace {
// Room for the page buttons below the console's minimum size.
constexpr int navigationHeight = 38;
}

// The console's grey theme, also for the settings pages.
void applyTheme(QApplication &application) {
    application.setStyle(QStyleFactory::create("Fusion"));
    QPalette palette;
    palette.setColor(QPalette::Window, QColor(30, 30, 30));
    palette.setColor(QPalette::WindowText, QColor(235, 235, 235));
    palette.setColor(QPalette::Base, QColor(36, 36, 36));
    palette.setColor(QPalette::AlternateBase, QColor(44, 44, 44));
    palette.setColor(QPalette::Text, QColor(235, 235, 235));
    palette.setColor(QPalette::Button, QColor(52, 52, 52));
    palette.setColor(QPalette::ButtonText, QColor(240, 240, 240));
    palette.setColor(QPalette::Highlight, QColor(200, 200, 200));
    palette.setColor(QPalette::HighlightedText, QColor(20, 20, 20));
    palette.setColor(QPalette::ToolTipBase, QColor(52, 52, 52));
    palette.setColor(QPalette::ToolTipText, QColor(240, 240, 240));
    palette.setColor(QPalette::Disabled, QPalette::Text, QColor(130, 130, 130));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(130, 130, 130));
    palette.setColor(QPalette::Disabled, QPalette::WindowText, QColor(130, 130, 130));
    application.setPalette(palette);
    application.setStyleSheet(
        "#navigation { background: #262626; border-top: 1px solid #464646; }"
        "#pageTab { padding: 4px; }"
        "#pageTab:checked { background: #dddddd; color: #141414; font-weight: bold; }");
}


MainWindow::MainWindow(ConsoleController &controller, QWidget *parent)
    : QWidget(parent), controller_(controller) {
    setWindowTitle("VibeOrgan VPO");
    setMinimumSize(static_cast<int>(vpo::ui::minimumWidth),
                   static_cast<int>(vpo::ui::minimumHeight) + navigationHeight);
    resize(1280, 800);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    stack_ = new QStackedWidget;
    layout->addWidget(stack_, 1);

    canvas_ = new Canvas(vpo::ui::minimumWidth, vpo::ui::minimumHeight);
    console_ = std::make_unique<ConsoleTab>(controller_);
    // Rebuilding happens from the event loop, never inside a control's own handler.
    connect(canvas_, &Canvas::resized, this, [this] { console_->Layout(*canvas_); });
    stack_->addWidget(canvas_);
    pages_ = {new MidiPage(controller_), new RegistrationsPage(controller_),
              new AudioPage(controller_), new OrganPage(controller_),
              new PerformancePage(controller_)};
    for (auto *page : pages_)
        stack_->addWidget(page);

    auto *navigation = new QWidget;
    navigation->setObjectName("navigation");
    navigation->setFixedHeight(navigationHeight);
    auto *buttons = new QHBoxLayout(navigation);
    buttons->setContentsMargins(7, 3, 7, 3);
    buttons->setSpacing(4);
    const char *names[] = {"Console", "MIDI Settings", "Registrations", "Audio Settings",
                           "Organ Settings", "Performance"};
    for (std::size_t i = 0; i < tabs_.size(); ++i) {
        auto *tab = new QPushButton(names[i]);
        tab->setObjectName("pageTab");
        tab->setCheckable(true);
        tab->setFocusPolicy(Qt::NoFocus);
        const auto page = static_cast<SettingsPage>(i);
        connect(tab, &QPushButton::clicked, this, [this, page] { showPage(page); });
        buttons->addWidget(tab, 1);
        tabs_[i] = tab;
    }
    tabs_[0]->setChecked(true);
    layout->addWidget(navigation);

    // Ctrl+R starts or stops a WAV recording, on the console and on the settings pages.
    auto *record = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_R), this);
    record->setContext(Qt::WindowShortcut);
    record->setAutoRepeat(false);
    connect(record, &QShortcut::activated, this,
            [this] { controller_.post(ToggleRecording{}); });

    timer_ = new QTimer(this);
    connect(timer_, &QTimer::timeout, this, [this] {
        if (!isMinimized())
            tick();
    });
    timer_->start(16);
}

MainWindow::~MainWindow() {
    // Return any key held on screen to the console before the controller goes.
    canvas_->CancelPointers();
}

void MainWindow::showPage(SettingsPage page) {
    for (std::size_t i = 0; i < tabs_.size(); ++i)
        tabs_[i]->setChecked(static_cast<std::size_t>(page) == i);
    if (page == page_)
        return;
    canvas_->CancelPointers();
    page_ = page;
    controller_.post(ViewSettings{page});
    if (page == SettingsPage::Console) {
        stack_->setCurrentWidget(canvas_);
        console_->Layout(*canvas_);
        return;
    }
    auto *widget = pages_[static_cast<std::size_t>(page) - 1];
    widget->entered();
    stack_->setCurrentWidget(widget);
}

void MainWindow::tick() {
    if (page_ == SettingsPage::Console) {
        console_->Tick(*canvas_);
        return;
    }
    pages_[static_cast<std::size_t>(page_) - 1]->showSnapshot(controller_.settingsSnapshot());
}
}
