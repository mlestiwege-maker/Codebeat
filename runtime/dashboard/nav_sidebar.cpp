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
    // Order/labels match the login mockup. Chat's badge is driven live by
    // MainWindow::pushNotification()/markNotificationsRead().
    static const std::vector<NavItem> items = {
        {"dashboard", "Home", NavIcon::Home, ""},
        {"chat", "Chat", NavIcon::Chat, ""},
        {"voice", "Voice Assistant", NavIcon::Mic, ""},
        {"terminal", "Terminal", NavIcon::Terminal, ""},
        {"explorer", "File Explorer", NavIcon::FileOpen, ""},
        {"files", "Projects", NavIcon::Folder, ""},
        {"editor", "Code Editor", NavIcon::Code, ""},
        {"browser", "Browser", NavIcon::Globe, ""},
        {"models", "AI Models", NavIcon::Models, ""},
        {"monitor", "System Monitor", NavIcon::Monitor, ""},
        {"automation", "Automation", NavIcon::Automation, ""},
        {"plugins", "Plugins", NavIcon::Plugin, ""},
        {"knowledge", "Knowledge Base", NavIcon::Book, ""},
        {"tasks", "Tasks", NavIcon::Task, ""},
        {"settings", "Settings", NavIcon::Settings, ""},
    };
    return items;
}

}  // namespace

NavSidebar::NavSidebar(QWidget* parent) : QWidget(parent) {
    setFixedWidth(250);
    setStyleSheet(QString("NavSidebar { background-color: %1; border-right: 1px solid %2; }")
                      .arg(kBgPanel, kBorder));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 14, 10, 12);
    layout->setSpacing(3);


    for (const auto& item : navItems()) {
        auto* btn = new QPushButton(this);
        btn->setFixedHeight(38);
        btn->setCursor(Qt::PointingHandCursor);
        btn->setIcon(navIcon(item.icon, QColor(kTextSecondary), 18));
        btn->setIconSize(QSize(20, 20));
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

    layout->addStretch();

    // Voice Assistant card (mockup): waveform tile + live status + mic button.
    auto* voiceCard = new QWidget(this);
    voiceCard->setStyleSheet(cardFrame(QColor(kAccentPurple)));
    auto* voiceLayout = new QHBoxLayout(voiceCard);
    voiceLayout->setContentsMargins(12, 10, 12, 10);
    voiceLayout->setSpacing(10);

    auto* waveTile = new QLabel(voiceCard);
    waveTile->setFixedSize(44, 44);
    waveTile->setAlignment(Qt::AlignCenter);
    waveTile->setText(QStringLiteral("♪"));
    waveTile->setStyleSheet(
        QString("background-color: rgba(%1,%2,%3,72); border-radius: 12px; border: none; color: %4; font-size: 20px; font-weight: 700;")
            .arg(QColor(kAccentPurple).red())
            .arg(QColor(kAccentPurple).green())
            .arg(QColor(kAccentPurple).blue())
            .arg(kAccentPurple));
    voiceLayout->addWidget(waveTile, 0, Qt::AlignVCenter);

    auto* voiceTexts = new QWidget(voiceCard);
    voiceTexts->setStyleSheet("background: transparent; border: none;");
    auto* voiceTextLayout = new QVBoxLayout(voiceTexts);
    voiceTextLayout->setContentsMargins(0, 0, 0, 0);
    voiceTextLayout->setSpacing(1);
    auto* voiceTitle = new QLabel("Voice Assistant", voiceTexts);
    voiceTitle->setStyleSheet(
        QString("color: %1; font-family: 'Segoe UI'; font-size: 11px; font-weight: 700; border: none; background: transparent;")
            .arg(kAccentCyan));
    voiceStatusLabel_ = new QLabel(QStringLiteral("● Listening"), voiceTexts);
    voiceStatusLabel_->setStyleSheet(
        QString("color: %1; font-family: 'Segoe UI'; font-size: 10px; font-weight: 600; border: none; background: transparent;")
            .arg(kAccentGreen));
    auto* hintLabel = new QLabel("(Wake Word: Hey Codebeat)", voiceTexts);
    hintLabel->setWordWrap(true);
    hintLabel->setStyleSheet(
        QString("color: %1; font-family: 'Segoe UI'; font-size: 9px; border: none; background: transparent;")
            .arg(kTextMuted));
    voiceTextLayout->addWidget(voiceTitle);
    voiceTextLayout->addWidget(voiceStatusLabel_);
    voiceTextLayout->addWidget(hintLabel);
    voiceLayout->addWidget(voiceTexts, 1);

    voiceCircleButton_ = new QPushButton(voiceCard);
    voiceCircleButton_->setFixedSize(44, 44);
    voiceCircleButton_->setCursor(Qt::PointingHandCursor);
    voiceCircleButton_->setToolTip(QStringLiteral("Voice command"));
    voiceCircleButton_->setIcon(themedIcon("audio-input-microphone", QStyle::SP_MediaVolume));
    voiceCircleButton_->setIconSize(QSize(19, 19));
    // MainWindow::startVoiceCapture()/finalizeVoiceCapture() call setText()
    // on this button (it doubles as the legacy voiceButton_); keep text
    // transparent so the circle stays icon-only regardless of what it says.
    voiceCircleButton_->setStyleSheet(
        QString("QPushButton {"
                "  background-color: #081018;"
                "  border: 2px solid %1;"
                "  border-radius: 22px;"
                "  color: transparent;"
                "}"
                "QPushButton:hover { border: 2px solid %2; }"
                "QPushButton:disabled { border: 2px solid #2a3540; }")
            .arg(kAccentPurple, kAccentCyan));
    voiceLayout->addWidget(voiceCircleButton_, 0, Qt::AlignVCenter);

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
                                       QColor(active ? QColor(255, 255, 255) : QColor(kTextSecondary)), 20));
        }
    }
}

void NavSidebar::setVoiceStatus(const QString& text, const QColor& color) {
    if (voiceStatusLabel_ == nullptr) {
        return;
    }
    voiceStatusLabel_->setText(QStringLiteral("● ") + text);
    voiceStatusLabel_->setStyleSheet(
        QString("color: %1; font-family: 'Segoe UI'; font-size: 10px; font-weight: 600; border: none; background: transparent;")
            .arg(color.name()));
}
