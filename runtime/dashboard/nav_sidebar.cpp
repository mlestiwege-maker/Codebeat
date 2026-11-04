#include "runtime/dashboard/nav_sidebar.hpp"

#include <QLabel>
#include <QPushButton>
#include <QStyle>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <vector>

#include "runtime/dashboard/theme.hpp"

using namespace codebeat::dashboard::theme;

namespace {

struct NavItem {
    QString id;
    QString label;
    NavIcon icon;
    QString badge;
};

const std::vector<NavItem>& navItems() {
    static const std::vector<NavItem> items = {
        {"dashboard", "AI Home", NavIcon::Home, ""},
        {"chat", "Chat", NavIcon::Chat, ""},
        {"terminal", "Terminal", NavIcon::Terminal, ""},
        {"files", "Projects", NavIcon::Folder, ""},
        {"monitor", "System Monitor", NavIcon::Monitor, ""},
        {"workflows", "Workflows", NavIcon::Workflows, ""},
        {"plugins", "Plugins", NavIcon::Plugin, ""},
        {"models", "Model Hub", NavIcon::Models, ""},
        {"charts", "Charts", NavIcon::Monitor, ""},
        {"automation", "Automation", NavIcon::Automation, ""},
        {"security", "Security", NavIcon::Security, ""},
        {"memory", "Memory", NavIcon::Memory, ""},
        {"logs", "Logs", NavIcon::Logs, ""},
        // Badge is driven live by MainWindow::pushNotification()/markNotificationsRead(),
        // not a fixed count — starts empty until something real happens.
        {"notifications", "Notifications", NavIcon::Notification, ""},
        {"settings", "Settings", NavIcon::Settings, ""},
    };
    return items;
}

}  // namespace

NavSidebar::NavSidebar(QWidget* parent) : QWidget(parent) {
    setFixedWidth(212);
    setStyleSheet(QString("NavSidebar { background-color: %1; border-right: 1px solid %2; }")
                      .arg(kBgPanel, kBorder));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 14, 10, 12);
    layout->setSpacing(3);

    // New Chat button
    auto* newChatBtn = new QPushButton(this);
    newChatBtn->setFixedHeight(40);
    newChatBtn->setCursor(Qt::PointingHandCursor);
    newChatBtn->setText("  + New Chat");
    newChatBtn->setStyleSheet(
        QString("QPushButton { background-color: %1; color: %2; border: 1px solid %3; border-radius: 8px; "
                "font-family: 'Segoe UI'; font-size: 12px; font-weight: 600; text-align: left; padding-left: 12px; }"
                "QPushButton:hover { background-color: %4; border: 1px solid %5; }")
            .arg(kAccentCyan, "#000", kAccentCyan, "#00b8cc", kAccentCyan));
    QObject::connect(newChatBtn, &QPushButton::clicked, this, [this]() {
        emit newChatRequested();
    });
    layout->addWidget(newChatBtn);
    layout->addSpacing(8);

    for (const auto& item : navItems()) {
        auto* btn = new QPushButton(this);
        btn->setFixedHeight(38);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setIcon(navIcon(item.icon, QColor(kTextSecondary), 18));
        btn->setIconSize(QSize(18, 18));
        btn->setLayoutDirection(Qt::LeftToRight);
        btn->setText("  " + item.label + (item.badge.isEmpty() ? "" : QString("   ") + item.badge));
        btn->setStyleSheet(navButtonStyle(item.id == activeItem_));
        navButtons_[item.id] = btn;
        navLabels_[item.id] = item.label;
        navIcons_[item.id] = item.icon;
        layout->addWidget(btn);

        QObject::connect(btn, &QPushButton::clicked, this, [this, id = item.id]() {
            setActiveItem(id);
            emit navItemSelected(id);
        });
    }

    // Conversations section
    auto* convLabel = new QLabel("CONVERSATIONS", this);
    convLabel->setStyleSheet(QString("color: %1; font-family: 'Monospace'; font-size: 9px; font-weight: 700; border: none; letter-spacing: 1px; margin-top: 8px;")
                                .arg(kTextMuted));
    layout->addWidget(convLabel);

    for (const auto& group : {"Today", "Yesterday", "Previous 7 days", "Archived"}) {
        auto* groupBtn = new QPushButton(this);
        groupBtn->setFixedHeight(26);
        groupBtn->setCursor(Qt::PointingHandCursor);
        groupBtn->setText(QString("  %1").arg(group));
        groupBtn->setStyleSheet(
            QString("QPushButton { background-color: transparent; color: %1; border: none; border-radius: 6px; "
                    "text-align: left; padding-left: 12px; font-family: 'Segoe UI'; font-size: 11px; }"
                    "QPushButton:hover { background-color: #0a141c; }")
                .arg(kTextSecondary));
        layout->addWidget(groupBtn);

        QObject::connect(groupBtn, &QPushButton::clicked, this, [this, group]() {
            emit conversationSelected(group);
        });
    }

    layout->addStretch();

    // Voice status card
    auto* voiceCard = new QWidget(this);
    voiceCard->setStyleSheet(cardFrame(QColor(kAccentPurple)));
    auto* voiceLayout = new QVBoxLayout(voiceCard);
    voiceLayout->setContentsMargins(10, 12, 10, 10);
    voiceLayout->setSpacing(6);
    voiceLayout->setAlignment(Qt::AlignHCenter);

    auto* voiceStatusTitle = new QLabel("VOICE STATUS", voiceCard);
    voiceStatusTitle->setAlignment(Qt::AlignHCenter);
    voiceStatusTitle->setStyleSheet(
        QString("color: %1; font-family: 'Monospace'; font-size: 10px; font-weight: 700; "
                "border: none;")
            .arg(kAccentPurple));
    voiceLayout->addWidget(voiceStatusTitle);

    voiceCircleButton_ = new QPushButton(voiceCard);
    voiceCircleButton_->setFixedSize(70, 70);
    voiceCircleButton_->setCursor(Qt::PointingHandCursor);
    voiceCircleButton_->setIcon(themedIcon("audio-input-microphone", QStyle::SP_MediaVolume));
    voiceCircleButton_->setIconSize(QSize(26, 26));
    // MainWindow::startVoiceCapture()/finalizeVoiceCapture() call setText()
    // on this button (it doubles as the legacy voiceButton_); keep text
    // transparent so the circle stays icon-only regardless of what it says.
    voiceCircleButton_->setStyleSheet(
        QString("QPushButton {"
                "  background-color: #081018;"
                "  border: 2px solid %1;"
                "  border-radius: 35px;"
                "  color: transparent;"
                "}"
                "QPushButton:hover { border: 2px solid %2; }"
                "QPushButton:disabled { border: 2px solid #2a3540; }")
            .arg(kAccentPurple, kAccentCyan));
    auto* voiceCircleRow = new QHBoxLayout();
    voiceCircleRow->setAlignment(Qt::AlignHCenter);
    voiceCircleRow->addWidget(voiceCircleButton_);
    voiceLayout->addLayout(voiceCircleRow);

    auto* listeningLabel = new QLabel("LISTENING", voiceCard);
    listeningLabel->setAlignment(Qt::AlignHCenter);
    listeningLabel->setStyleSheet(
        QString("color: %1; font-family: 'Monospace'; font-size: 11px; font-weight: 700; border: none;")
            .arg(kAccentGreen));
    voiceLayout->addWidget(listeningLabel);

    auto* hintLabel = new QLabel("Say \"Codebeat\" to activate", voiceCard);
    hintLabel->setAlignment(Qt::AlignHCenter);
    hintLabel->setStyleSheet(mutedLabel());
    voiceLayout->addWidget(hintLabel);

    auto* iconRow = new QHBoxLayout();
    iconRow->setAlignment(Qt::AlignHCenter);
    iconRow->setSpacing(10);
    const std::vector<std::pair<QColor, QString>> miniIcons = {
        {QColor(kAccentCyan), "audio-input-microphone"},
        {QColor(kAccentPurple), "input-keyboard"},
        {QColor(kAccentGreen), "audio-volume-high"},
        {QColor(kAccentPink), "help-about"},
    };
    for (const auto& [tint, themeIcon] : miniIcons) {
        auto* iconLabel = new QLabel(voiceCard);
        iconLabel->setPixmap(themedIcon(themeIcon, QStyle::SP_MediaVolume).pixmap(14, 14));
        iconLabel->setStyleSheet(
            QString("background-color: rgba(%1,%2,%3,40); border-radius: 7px; border: none;")
                .arg(tint.red())
                .arg(tint.green())
                .arg(tint.blue()));
        iconRow->addWidget(iconLabel);
    }
    voiceLayout->addLayout(iconRow);

    layout->addWidget(voiceCard);

    // Paint the active row (AI Home) with the accent colour from the start.
    setActiveItem(activeItem_);
}

void NavSidebar::setBadge(const QString& id, const QString& badge) {
    if (!navButtons_.contains(id) || !navLabels_.contains(id)) {
        return;
    }
    navButtons_[id]->setText("  " + navLabels_[id] + (badge.isEmpty() ? "" : QString("   ") + badge));
}

void NavSidebar::setActiveItem(const QString& id) {
    if (!navButtons_.contains(id)) {
        return;
    }
    activeItem_ = id;
    for (auto it = navButtons_.constBegin(); it != navButtons_.constEnd(); ++it) {
        const bool active = (it.key() == activeItem_);
        it.value()->setStyleSheet(navButtonStyle(active));
        if (navIcons_.contains(it.key())) {
            it.value()->setIcon(navIcon(navIcons_.value(it.key()),
                                       QColor(active ? kAccentCyan : kTextSecondary), 18));
        }
    }
}
