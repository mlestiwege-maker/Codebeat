#include "runtime/dashboard/dock_bar.hpp"

#include <QDateTime>
#include <QHBoxLayout>
#include <QLabel>
#include <QStyle>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include "runtime/dashboard/brain_icon.hpp"
#include "runtime/dashboard/theme.hpp"

using namespace codebeat::dashboard::theme;

namespace {

QToolButton* dockButton(QWidget* parent, const QIcon& icon, const QString& tooltip,
                        const QString& id, DockBar* dock, bool active = false) {
    auto* btn = new QToolButton(parent);
    btn->setIcon(icon);
    btn->setIconSize(QSize(21, 21));
    btn->setFixedSize(40, 40);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setToolTip(tooltip);
    btn->setStyleSheet(
        QString("QToolButton { background-color: %1; border: 1px solid %2; border-radius: 11px; }"
                "QToolButton:hover { background-color: #12314a; border-color: %3; }")
            .arg(active ? QStringLiteral("rgba(0,140,200,70)") : QStringLiteral("rgba(10,18,32,140)"),
                 active ? QStringLiteral("#00d8ff") : QStringLiteral("rgba(90,140,190,60)"),
                 QStringLiteral("#38bdf8")));
    QObject::connect(btn, &QToolButton::clicked, dock, [dock, id]() { emit dock->actionRequested(id); });
    return btn;
}

QLabel* statusIcon(QWidget* parent, const QString& themeName, QStyle::StandardPixmap fallback) {
    auto* label = new QLabel(parent);
    label->setPixmap(themedIcon(themeName, fallback).pixmap(17, 17));
    label->setFixedSize(22, 22);
    label->setAlignment(Qt::AlignCenter);
    label->setStyleSheet(QString("background: transparent; border: none; opacity: 0.85;"));
    return label;
}

}  // namespace

DockBar::DockBar(QWidget* parent) : QWidget(parent) {
    setFixedHeight(54);
    setStyleSheet(QString("DockBar { background-color: %1; border-top: 1px solid %2; }")
                      .arg(kBgPanel, kBorder));

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(14, 4, 14, 4);
    layout->setSpacing(8);

    // Left: brain mark + wordmark.
    auto* logo = new QLabel(this);
    logo->setPixmap(codebeat::dashboard::brainicon::renderBrainPixmap(26));
    layout->addWidget(logo);
    auto* word = new QLabel(QStringLiteral("<span style='color:#e8f6ff'>CODE</span><span style='color:#38bdf8'>BEAT</span>"), this);
    word->setStyleSheet("font-family: 'Segoe UI'; font-size: 13px; font-weight: 800; border: none; background: transparent;");
    layout->addWidget(word);

    layout->addStretch(1);

    // Centre: app launcher icons.
    layout->addWidget(dockButton(this, themedIcon(QStringLiteral("user-home"), QStyle::SP_DirHomeIcon),
                                 QStringLiteral("Home"), QStringLiteral("home"), this));
    layout->addWidget(dockButton(this, themedIcon(QStringLiteral("edit-find"), QStyle::SP_FileDialogContentsView),
                                 QStringLiteral("Search"), QStringLiteral("search"), this));
    layout->addWidget(dockButton(this, themedIcon(QStringLiteral("folder-open"), QStyle::SP_DirOpenIcon),
                                 QStringLiteral("File Explorer"), QStringLiteral("files"), this));
    layout->addWidget(dockButton(this, themedIcon(QStringLiteral("code"), QStyle::SP_DesktopIcon),
                                 QStringLiteral("Visual Studio Code"), QStringLiteral("code"), this));
    layout->addWidget(dockButton(this, themedIcon(QStringLiteral("firefox"), QStyle::SP_DriveNetIcon),
                                 QStringLiteral("Firefox"), QStringLiteral("firefox"), this));
    layout->addWidget(dockButton(this, themedIcon(QStringLiteral("spotify"), QStyle::SP_MediaPlay),
                                 QStringLiteral("Spotify"), QStringLiteral("music"), this));
    layout->addWidget(dockButton(this, themedIcon(QStringLiteral("utilities-terminal"), QStyle::SP_ComputerIcon),
                                 QStringLiteral("Terminal"), QStringLiteral("terminal"), this));
    {
        auto brainIcon = QIcon(codebeat::dashboard::brainicon::renderBrainPixmap(22));
        layout->addWidget(dockButton(this, brainIcon, QStringLiteral("Codebeat Home"),
                                     QStringLiteral("home"), this, true));
    }

    layout->addStretch(1);

    // Right: status icons + live clock.
    layout->addWidget(dockButton(this, themedIcon(QStringLiteral("audio-input-microphone"), QStyle::SP_MediaVolume),
                                 QStringLiteral("Voice command"), QStringLiteral("voice"), this));
    layout->addWidget(dockButton(this, themedIcon(QStringLiteral("notification-symbolic"), QStyle::SP_MessageBoxWarning),
                                 QStringLiteral("Notifications"), QStringLiteral("notifications"), this));
    layout->addWidget(statusIcon(this, QStringLiteral("network-wifi-symbolic"), QStyle::SP_DriveNetIcon));
    layout->addWidget(statusIcon(this, QStringLiteral("audio-volume-high"), QStyle::SP_MediaVolume));
    layout->addWidget(statusIcon(this, QStringLiteral("battery-full"), QStyle::SP_ComputerIcon));

    auto* clockBox = new QWidget(this);
    clockBox->setStyleSheet("background: transparent; border: none;");
    auto* clockLayout = new QVBoxLayout(clockBox);
    clockLayout->setContentsMargins(6, 0, 0, 0);
    clockLayout->setSpacing(0);
    clockLabel_ = new QLabel(this);
    clockLabel_->setStyleSheet("color: #e8f6ff; font-family: 'Segoe UI'; font-size: 12px; font-weight: 700; background: transparent; border: none;");
    clockLabel_->setAlignment(Qt::AlignRight);
    dateLabel_ = new QLabel(this);
    dateLabel_->setStyleSheet("color: #7e93ad; font-family: 'Segoe UI'; font-size: 9px; background: transparent; border: none;");
    dateLabel_->setAlignment(Qt::AlignRight);
    clockLayout->addWidget(clockLabel_);
    clockLayout->addWidget(dateLabel_);
    layout->addWidget(clockBox);

    refreshClock();
    clockTimer_ = new QTimer(this);
    clockTimer_->setInterval(1000);
    QObject::connect(clockTimer_, &QTimer::timeout, this, [this]() { refreshClock(); });
    clockTimer_->start();
}

void DockBar::refreshClock() {
    const auto now = QDateTime::currentDateTime();
    if (clockLabel_ != nullptr) {
        clockLabel_->setText(now.toString(QStringLiteral("hh:mm AP")));
    }
    if (dateLabel_ != nullptr) {
        dateLabel_->setText(now.toString(QStringLiteral("ddd, MMM d, yyyy")));
    }
}
