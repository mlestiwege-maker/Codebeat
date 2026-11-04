#include "runtime/dashboard/title_bar.hpp"

#include <QAction>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

#include "runtime/dashboard/brain_icon.hpp"
#include "runtime/dashboard/theme.hpp"

using namespace codebeat::dashboard::theme;

namespace {

QToolButton* makeIconButton(QWidget* parent, const QString& themeName, QStyle::StandardPixmap fallback,
                             int size = 30) {
    auto* btn = new QToolButton(parent);
    btn->setIcon(themedIcon(themeName, fallback));
    btn->setFixedSize(size, size);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setStyleSheet(
        QString("QToolButton { background-color: transparent; border: none; border-radius: 6px; }"
                "QToolButton:hover { background-color: #101a24; }"));
    return btn;
}

}  // namespace

TitleBar::TitleBar(QWidget* parent) : QWidget(parent) {
    setFixedHeight(56);
    setStyleSheet(QString("TitleBar { background-color: %1; border-bottom: 1px solid %2; }")
                      .arg(kBgPanel, kBorder));

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(16, 0, 12, 0);
    layout->setSpacing(14);

    // Logo + name — the same brain mark drawn on the splash screen, so the
    // branding is consistent from login through the dashboard.
    auto* logo = new QLabel(this);
    logo->setPixmap(codebeat::dashboard::brainicon::renderBrainPixmap(30));
    layout->addWidget(logo);

    auto* nameBox = new QWidget(this);
    auto* nameLayout = new QVBoxLayout(nameBox);
    nameLayout->setContentsMargins(0, 0, 0, 0);
    nameLayout->setSpacing(0);
    auto* title = new QLabel("CODEBEAT", nameBox);
    title->setStyleSheet(
        QString("color: %1; font-family: 'Segoe UI', 'Calibri'; font-size: 16px; font-weight: 800; "
                "border: none;")
            .arg(kTextPrimary));
    auto* subtitle = new QLabel("AI Operating Environment", nameBox);
    subtitle->setStyleSheet(mutedLabel());
    nameLayout->addWidget(title);
    nameLayout->addWidget(subtitle);
    layout->addWidget(nameBox);

    // Global search / command bar
    searchInput_ = new QLineEdit(this);
    searchInput_->setPlaceholderText("Ask Codebeat or type a command...  (Ctrl+K)");
    searchInput_->setMinimumHeight(36);
    searchInput_->setStyleSheet(
        QString("QLineEdit {"
                "  background-color: %1;"
                "  color: %2;"
                "  border: 1px solid %3;"
                "  border-radius: 8px;"
                "  padding: 4px 14px;"
                "  font-family: 'Segoe UI', 'Calibri';"
                "  font-size: 12px;"
                "}"
                "QLineEdit:focus { border: 1px solid %4; }"
                "QLineEdit::placeholder { color: %5; }")
            .arg(kBgInset, kTextPrimary, kBorder, kAccentCyan, kTextMuted));
    layout->addWidget(searchInput_, 1);

    // Voice active pill — the colored border/background is owned by
    // voiceStatusLabel_ itself (MainWindow::updateVoiceModeBadge() sets a
    // full pill style on it per state), so this container stays neutral.
    auto* voicePill = new QWidget(this);
    voicePill->setStyleSheet("QWidget { background-color: transparent; border: none; }");
    auto* voicePillLayout = new QHBoxLayout(voicePill);
    voicePillLayout->setContentsMargins(10, 4, 8, 4);
    voicePillLayout->setSpacing(8);

    auto* micIcon = new QLabel(voicePill);
    micIcon->setPixmap(themedIcon("audio-input-microphone", QStyle::SP_MediaVolume).pixmap(16, 16));
    voicePillLayout->addWidget(micIcon);

    auto* voiceTextBox = new QWidget(voicePill);
    auto* voiceTextLayout = new QVBoxLayout(voiceTextBox);
    voiceTextLayout->setContentsMargins(0, 0, 0, 0);
    voiceTextLayout->setSpacing(0);
    voiceStatusLabel_ = new QLabel("VOICE READY", voiceTextBox);
    voiceStatusLabel_->setStyleSheet(
        QString("color: %1; font-family: 'Monospace'; font-size: 10px; font-weight: 700; border: none;")
            .arg(kAccentGreen));
    voiceTextLayout->addWidget(voiceStatusLabel_);
    voicePillLayout->addWidget(voiceTextBox);

    voicePlayButton_ = new QPushButton(voicePill);
    voicePlayButton_->setIcon(themedIcon("media-playback-start", QStyle::SP_MediaPlay));
    voicePlayButton_->setFixedSize(24, 24);
    voicePlayButton_->setCursor(Qt::PointingHandCursor);
    voicePlayButton_->setStyleSheet(
        QString("QPushButton { background-color: transparent; border: none; border-radius: 12px; }"
                "QPushButton:hover { background-color: #0a2a22; }"));
    voicePillLayout->addWidget(voicePlayButton_);

    layout->addWidget(voicePill);

    auto* bellBtn = makeIconButton(this, "notification-symbolic", QStyle::SP_MessageBoxWarning);
    layout->addWidget(bellBtn);

    // "help-about" is already proven safe elsewhere in this codebase (the
    // nav sidebar's mini icon row) — "face-smile-big" used to sit here and
    // it turns out that theme name resolves to a literal smiley-face icon
    // on this system, not a generic mark, which read as a bug not a feature.
    auto* insightsBtn = makeIconButton(this, "help-about", QStyle::SP_MessageBoxInformation);
    layout->addWidget(insightsBtn);

    auto* settingsBtn = makeIconButton(this, "preferences-system", QStyle::SP_FileDialogDetailedView);
    layout->addWidget(settingsBtn);

    QObject::connect(bellBtn, &QToolButton::clicked, this, [this]() { emit bellClicked(); });
    QObject::connect(insightsBtn, &QToolButton::clicked, this, [this]() { emit insightsClicked(); });
    QObject::connect(settingsBtn, &QToolButton::clicked, this, [this]() { emit settingsClicked(); });

    // Account menu
    auto* accountBtn = new QToolButton(this);
    accountBtn->setCursor(Qt::PointingHandCursor);
    accountBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    accountBtn->setIcon(themedIcon("avatar-default", QStyle::SP_DirHomeIcon));
    accountBtn->setText("OWNER\nAdmin ▾");
    accountBtn->setStyleSheet(
        QString("QToolButton { color: %1; background-color: transparent; border: none; "
                "font-family: 'Segoe UI'; font-size: 10px; font-weight: 600; text-align: left; }"
                "QToolButton:hover { background-color: #101a24; border-radius: 6px; }")
            .arg(kTextPrimary));
    accountBtn->setPopupMode(QToolButton::InstantPopup);
    auto* accountMenu = new QMenu(accountBtn);
    auto* lockAction = accountMenu->addAction("Lock");
    QObject::connect(lockAction, &QAction::triggered, this, [this]() { emit lockRequested(); });
    accountBtn->setMenu(accountMenu);
    layout->addWidget(accountBtn);

    // Window controls
    auto* minBtn = makeIconButton(this, "window-minimize", QStyle::SP_TitleBarMinButton, 26);
    auto* maxBtn = makeIconButton(this, "window-maximize", QStyle::SP_TitleBarMaxButton, 26);
    auto* closeBtn = makeIconButton(this, "window-close", QStyle::SP_TitleBarCloseButton, 26);
    closeBtn->setStyleSheet(closeBtn->styleSheet() +
                             QString("QToolButton:hover { background-color: %1; }").arg(kAccentPink));
    layout->addWidget(minBtn);
    layout->addWidget(maxBtn);
    layout->addWidget(closeBtn);

    QObject::connect(minBtn, &QToolButton::clicked, this, [this]() { emit minimizeClicked(); });
    QObject::connect(maxBtn, &QToolButton::clicked, this, [this]() { emit maximizeRestoreClicked(); });
    QObject::connect(closeBtn, &QToolButton::clicked, this, [this]() { emit closeClicked(); });
}

void TitleBar::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        dragging_ = true;
        dragStartGlobalPos_ = event->globalPosition().toPoint();
        windowStartPos_ = window()->pos();
    }
    QWidget::mousePressEvent(event);
}

void TitleBar::mouseMoveEvent(QMouseEvent* event) {
    if (dragging_ && (event->buttons() & Qt::LeftButton)) {
        const QPoint delta = event->globalPosition().toPoint() - dragStartGlobalPos_;
        window()->move(windowStartPos_ + delta);
    }
    QWidget::mouseMoveEvent(event);
}

void TitleBar::mouseReleaseEvent(QMouseEvent* event) {
    dragging_ = false;
    QWidget::mouseReleaseEvent(event);
}
