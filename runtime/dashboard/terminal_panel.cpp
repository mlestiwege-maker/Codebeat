#include "runtime/dashboard/terminal_panel.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QProcessEnvironment>
#include <QShowEvent>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

#include "runtime/dashboard/theme.hpp"

#if defined(CODEBEAT_HAS_QTERMWIDGET) && __has_include(<qtermwidget.h>)
#include <qtermwidget.h>
#define CODEBEAT_TERMINAL_AVAILABLE 1
#endif

using namespace codebeat::dashboard::theme;

namespace {

// The shell runs in the Codebeat project root when we can find it, so
// "ls", "cmake --build" and friends behave the way the user expects.
QString projectRootPath() {
    QDir dir(QCoreApplication::applicationDirPath());
    for (int i = 0; i < 6; ++i) {
        if (QFile::exists(dir.filePath("CMakeLists.txt")) && QDir(dir.filePath("runtime")).exists()) {
            return dir.absolutePath();
        }
        if (!dir.cdUp()) {
            break;
        }
    }
    return QDir::homePath();
}

QString shellProgramPath() {
    const QString fromEnv = qEnvironmentVariable("SHELL");
    if (!fromEnv.isEmpty() && QFile::exists(fromEnv)) {
        return fromEnv;
    }
    for (const char* candidate : {"/bin/bash", "/usr/bin/bash", "/bin/sh"}) {
        if (QFile::exists(candidate)) {
            return QString::fromLatin1(candidate);
        }
    }
    return QString::fromLatin1("/bin/sh");
}

// Dark colour schemes first so the terminal matches the neon dashboard.
QString preferredColorScheme() {
#ifdef CODEBEAT_TERMINAL_AVAILABLE
    const auto schemes = QTermWidget::availableColorSchemes();
    for (const auto& wanted : {"BreezeModified", "Kali-Dark", "Nord", "DarkPastels", "WhiteOnBlack", "Linux"}) {
        if (schemes.contains(wanted)) {
            return wanted;
        }
    }
#endif
    return QString();
}

}  // namespace

TerminalPanel::TerminalPanel(QWidget* parent) : QWidget(parent) {
    setStyleSheet(cardFrame());
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* tabStrip = new QFrame(this);
    tabStrip->setStyleSheet(QString("QFrame { background-color: %1; border: none; "
                                     "border-bottom: 1px solid %2; border-top-left-radius: 10px; "
                                     "border-top-right-radius: 10px; }")
                                 .arg(kBgPanelAlt, kBorder));
    auto* tabLayout = new QHBoxLayout(tabStrip);
    tabLayout->setContentsMargins(12, 6, 8, 6);
    tabLayout->setSpacing(8);

    auto* title = new QLabel("Terminal", tabStrip);
    title->setStyleSheet(panelTitleLabel());
    tabLayout->addWidget(title);

    auto* bashTab = new QLabel("bash  ×", tabStrip);
    bashTab->setStyleSheet(pillLabel(kTextPrimary, kBgInset, kBorderAccent));
    tabLayout->addWidget(bashTab);

    auto* addTab = new QLabel("+", tabStrip);
    addTab->setStyleSheet(mutedLabel());
    tabLayout->addWidget(addTab);

    tabLayout->addStretch();
    for (const auto& iconName : {"view-split-left-right", "view-fullscreen", "view-more-symbolic"}) {
        auto* btn = new QToolButton(tabStrip);
        btn->setIcon(themedIcon(iconName, QStyle::SP_TitleBarNormalButton));
        btn->setFixedSize(20, 20);
        btn->setStyleSheet("QToolButton { background: transparent; border: none; }");
        tabLayout->addWidget(btn);
    }
    layout->addWidget(tabStrip);

#ifdef CODEBEAT_TERMINAL_AVAILABLE
    // startnow = 0 on purpose: the shell program, working directory and
    // environment have to be configured *before* the process is spawned.
    // Passing 1 here (or never calling startShellProgram()) leaves the
    // widget dead — keystrokes are swallowed and no command ever runs.
    auto* console = new QTermWidget(0, this);
    console->setFocusPolicy(Qt::StrongFocus);
    console->setMinimumSize(160, 90);

    QFont termFont("Monospace");
    termFont.setPointSize(10);
    console->setTerminalFont(termFont);
    console->setScrollBarPosition(QTermWidget::ScrollBarRight);

    const QString scheme = preferredColorScheme();
    if (!scheme.isEmpty() && console->availableColorSchemes().contains(scheme)) {
        console->setColorScheme(scheme);
    }

    console->setShellProgram(shellProgramPath());
    console->setArgs({"-i"});
    console->setWorkingDirectory(projectRootPath());

    QStringList env = QProcessEnvironment::systemEnvironment().toStringList();
    if (!env.contains("TERM=xterm-256color")) {
        env.append("TERM=xterm-256color");
    }
    if (!env.contains("COLORTERM=truecolor")) {
        env.append("COLORTERM=truecolor");
    }
    console->setEnvironment(env);

    console->startShellProgram();

    console_ = console;
    layout->addWidget(console, 1);
#else
    auto* fallback = new QLabel(
        "Real terminal unavailable: install libqtermwidget-dev and rebuild to enable this panel.", this);
    fallback->setWordWrap(true);
    fallback->setAlignment(Qt::AlignCenter);
    fallback->setStyleSheet(mutedLabel());
    layout->addWidget(fallback, 1);
#endif
}

bool TerminalPanel::hasShell() const {
    return console_ != nullptr;
}

void TerminalPanel::focusTerminal() {
    if (console_ != nullptr) {
        console_->setFocus(Qt::OtherFocusReason);
    }
}

void TerminalPanel::runCommand(const QString& command) {
    if (command.trimmed().isEmpty()) {
        return;
    }
#ifdef CODEBEAT_TERMINAL_AVAILABLE
    if (auto* console = qobject_cast<QTermWidget*>(console_)) {
        console->sendText(command + "\r");
    }
#endif
}

void TerminalPanel::showEvent(QShowEvent* event) {
    QWidget::showEvent(event);
    // The shell only reacts to keystrokes when it owns the focus, so grab it
    // as soon as the Terminal page becomes visible.
    focusTerminal();
}
