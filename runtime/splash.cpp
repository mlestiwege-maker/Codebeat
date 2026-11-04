#include "runtime/splash.hpp"

#if defined(CODEBEAT_HAS_QT) && __has_include(<QWidget>)
#include <QAction>
#include <QApplication>
#include <QFont>
#include <QFontMetrics>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPainterPath>
#include <QCoreApplication>
#include <QDir>
#include <QInputDialog>
#include <QProcess>
#include <QPushButton>
#include <QScreen>
#include <QStyle>
#include <QTimer>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <vector>

bool SplashScreen::faceOnlyMode() const {
    return qEnvironmentVariableIntValue("CODEBEAT_FACE_ONLY") != 0;
}

SplashScreen::SplashScreen(QWidget* parent) : QWidget(parent) {
    setWindowFlags(Qt::SplashScreen | Qt::FramelessWindowHint);
    setFixedSize(1040, 1020);
    computeLayout();
    brain_paths_ = codebeat::dashboard::brainicon::buildBrainPaths();

    // Center on screen
    auto* screen = QApplication::primaryScreen();
    auto geom = screen->availableGeometry();
    move(geom.center() - rect().center());

    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this]() {
        animation_frame_ = (animation_frame_ + 1) % 4;
        update();
    });
    timer->start(200);

    setupAuthUi();
}

void SplashScreen::prepareForAuth() {
    updateStatus("Initializing Codebeat...   ");
    if (auth_input_ != nullptr) {
        auth_input_->clear();
        auth_input_->setFocus();
    }
    if (feedback_label_ != nullptr) {
        feedback_label_->clear();
    }

    if (face_only_mode_) {
        QTimer::singleShot(350, this, [this]() { onBiometricAuthenticate(); });
    }
}

void SplashScreen::computeLayout() {
    // Walk down from the bottom of the hero ring through each text line
    // using its *real* font metrics, so nothing overlaps regardless of
    // platform font substitution.
    constexpr int kHeroCenterY = 172;
    constexpr int kRingOuterRadius = 112;

    int y = kHeroCenterY + kRingOuterRadius + 30;

    const QFontMetrics titleFm(QFont("Segoe UI, Calibri", 42, QFont::Black));
    title_y_ = y;
    y += titleFm.height() + 4;

    QFont aiFont("Segoe UI, Calibri", 13, QFont::Normal);
    aiFont.setLetterSpacing(QFont::AbsoluteSpacing, 3.0);
    const QFontMetrics aiFm(aiFont);
    ai_label_y_ = y;
    y += aiFm.height() + 2;

    const QFontMetrics subFm(QFont("Segoe UI, Calibri", 10, QFont::Normal));
    subtitle_y_ = y;
    y += subFm.height() + 8;

    const QFontMetrics statusFm(QFont("Segoe UI, Calibri", 10, QFont::Normal));
    status_y_ = y;
    y += statusFm.height() + 24;

    card_y_ = y;
}

void SplashScreen::setupAuthUi() {
    face_only_mode_ = faceOnlyMode();
    external_standby_mode_ = qEnvironmentVariableIntValue("CODEBEAT_EXTERNAL_STANDBY") != 0;

    // Card geometry — everything below is positioned relative to this so the
    // whole auth panel reads as one glowing glass card (see paintEvent()).
    constexpr int kCardX = 270;
    constexpr int kCardW = 500;
    constexpr int kCardH = 384;
    const int kCardY = card_y_;
    constexpr int kPad = 28;
    constexpr int kContentX = kCardX + kPad;
    constexpr int kContentW = kCardW - 2 * kPad;

    const auto os_user = qEnvironmentVariable("USER", "operator");

    prompt_label_ = new QLabel(face_only_mode_ ? "Face Unlock Only" : "Welcome Back", this);
    prompt_label_->setAlignment(Qt::AlignCenter);
    prompt_label_->setStyleSheet(
        "QLabel { color: #f2fbff; font-family: 'Segoe UI', 'Calibri'; font-size: 19px; "
        "font-weight: 800; background: transparent; }");
    prompt_label_->setGeometry(kContentX, kCardY + 22, kContentW, 28);

    subtitle_label_ = new QLabel(
        face_only_mode_
            ? ("Face unlock only for " + os_user)
            : external_standby_mode_ ? ("Background standby is armed for " + os_user)
                                      : ("Unlock your Codebeat AI Assistant, " + os_user),
        this);
    subtitle_label_->setAlignment(Qt::AlignCenter);
    subtitle_label_->setWordWrap(true);
    subtitle_label_->setStyleSheet(
        "QLabel { color: #9fc3d8; font-family: 'Segoe UI', 'Calibri'; font-size: 11px; "
        "background: transparent; }");
    subtitle_label_->setGeometry(kContentX, kCardY + 50, kContentW, 20);

    // --- Password / Biometric tab toggle ---
    const int tabY = kCardY + 82;
    const int tabH = 40;
    const int tabHalfW = (kContentW - 10) / 2;

    auto tabStyle = [](bool active) {
        return active ? QString("QPushButton {"
                                 "  background-color: rgba(0, 180, 255, 40);"
                                 "  color: #eaffff;"
                                 "  border: 1.5px solid #00d5ff;"
                                 "  border-radius: 9px;"
                                 "  font-family: 'Segoe UI', 'Calibri';"
                                 "  font-size: 12px;"
                                 "  font-weight: 700;"
                                 "}")
                      : QString("QPushButton {"
                                "  background-color: rgba(255, 255, 255, 10);"
                                "  color: #7d95a8;"
                                "  border: 1px solid #223347;"
                                "  border-radius: 9px;"
                                "  font-family: 'Segoe UI', 'Calibri';"
                                "  font-size: 12px;"
                                "  font-weight: 600;"
                                "}");
    };

    password_tab_btn_ = new QPushButton("🔒  Password", this);
    password_tab_btn_->setCursor(Qt::PointingHandCursor);
    password_tab_btn_->setGeometry(kContentX, tabY, tabHalfW, tabH);
    password_tab_btn_->setStyleSheet(tabStyle(true));

    biometric_tab_btn_ = new QPushButton("🖐  Biometric", this);
    biometric_tab_btn_->setCursor(Qt::PointingHandCursor);
    biometric_tab_btn_->setGeometry(kContentX + tabHalfW + 10, tabY, tabHalfW, tabH);
    biometric_tab_btn_->setStyleSheet(tabStyle(false));

    connect(password_tab_btn_, &QPushButton::clicked, this, [this]() { showPasswordTab(); });
    connect(biometric_tab_btn_, &QPushButton::clicked, this, [this]() { showBiometricTab(); });

    if (face_only_mode_) {
        password_tab_btn_->hide();
        biometric_tab_btn_->hide();
    }

    // --- Password field with a leading lock icon and a trailing show/hide toggle ---
    auth_input_ = new QLineEdit(this);
    auth_input_->setPlaceholderText("Enter your passkey or wake word...");
    auth_input_->setEchoMode(QLineEdit::Password);
    auth_input_->setGeometry(kContentX, kCardY + 136, kContentW, 46);
    auth_input_->setStyleSheet(
        "QLineEdit {"
        "  background-color: rgba(10, 16, 35, 235);"
        "  color: #a8eeff;"
        "  border: 2px solid #2d4f7c;"
        "  border-radius: 10px;"
        "  font-family: 'Segoe UI', 'Calibri';"
        "  font-size: 13px;"
        "  padding: 0 10px;"
        "}"
        "QLineEdit:focus {"
        "  border: 2px solid #00d5ff;"
        "}"
    );
    auto* lockAction = auth_input_->addAction(
        style()->standardIcon(QStyle::SP_VistaShield), QLineEdit::LeadingPosition);
    Q_UNUSED(lockAction);
    auto* visibilityAction = auth_input_->addAction(
        style()->standardIcon(QStyle::SP_DialogYesButton), QLineEdit::TrailingPosition);
    connect(visibilityAction, &QAction::triggered, this, [this, visibilityAction]() {
        const bool nowVisible = auth_input_->echoMode() == QLineEdit::Normal;
        auth_input_->setEchoMode(nowVisible ? QLineEdit::Password : QLineEdit::Normal);
        visibilityAction->setIcon(style()->standardIcon(
            nowVisible ? QStyle::SP_DialogYesButton : QStyle::SP_DialogNoButton));
    });

    unlock_button_ = new QPushButton("→  Unlock Codebeat", this);
    unlock_button_->setCursor(Qt::PointingHandCursor);
    unlock_button_->setGeometry(kContentX, kCardY + 190, kContentW, 46);
    unlock_button_->setStyleSheet(
        "QPushButton {"
        "  background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #00c2ff, stop:1 #8a3ffc);"
        "  color: #ffffff;"
        "  border: none;"
        "  border-radius: 10px;"
        "  font-family: 'Segoe UI', 'Calibri';"
        "  font-size: 13px;"
        "  font-weight: 700;"
        "  letter-spacing: 0.5px;"
        "}"
        "QPushButton:hover {"
        "  background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #33d1ff, stop:1 #9c5cff);"
        "}"
        "QPushButton:pressed {"
        "  background: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #0090b3, stop:1 #6a1fd0);"
        "}"
    );

    // --- "Scan Face" card (icon + two-line label), the OR-divider option ---
    face_auth_button_ = new QPushButton("◎   Scan Face\nUse your camera to unlock", this);
    face_auth_button_->setCursor(Qt::PointingHandCursor);
    face_auth_button_->setGeometry(kContentX, kCardY + 258, kContentW, 58);
    face_auth_button_->setStyleSheet(
        "QPushButton {"
        "  background-color: rgba(0, 213, 255, 20);"
        "  color: #eaffff;"
        "  border: 1px solid #2d6f8c;"
        "  border-radius: 10px;"
        "  font-family: 'Segoe UI', 'Calibri';"
        "  font-size: 12px;"
        "  font-weight: 700;"
        "  text-align: left;"
        "  padding-left: 14px;"
        "}"
        "QPushButton:hover {"
        "  background-color: rgba(0, 213, 255, 45);"
        "  border: 1px solid #00d5ff;"
        "}"
        "QPushButton:pressed {"
        "  background-color: rgba(0, 213, 255, 70);"
        "}"
    );

    if (face_only_mode_) {
        face_auth_button_->setGeometry(kContentX, kCardY + 136, kContentW, 46);
        face_auth_button_->setText("◎   Face Unlock — scanning now...");
    }

    // --- Footer links: a decorative help hint + the real "Enroll Face" action ---
    auto* helpLabel = new QLabel("⚙  Need help?", this);
    helpLabel->setStyleSheet(
        "QLabel { color: #5f7c92; font-family: 'Segoe UI', 'Calibri'; font-size: 10px; "
        "background: transparent; }");
    helpLabel->setGeometry(kContentX, kCardY + 330, 140, 20);

    enroll_face_button_ = new QPushButton("🛡  Enroll Face", this);
    enroll_face_button_->setCursor(Qt::PointingHandCursor);
    enroll_face_button_->setFlat(true);
    enroll_face_button_->setStyleSheet(
        "QPushButton { color: #5f7c92; background: transparent; border: none; "
        "font-family: 'Segoe UI', 'Calibri'; font-size: 10px; text-align: right; }"
        "QPushButton:hover { color: #8befff; }");
    enroll_face_button_->setGeometry(kContentX + kContentW - 140, kCardY + 330, 140, 20);

    feedback_label_ = new QLabel(this);
    feedback_label_->setAlignment(Qt::AlignCenter);
    feedback_label_->setWordWrap(true);
    feedback_label_->setStyleSheet(
        "QLabel {"
        " color: #ff86b6;"
        " font-family: 'Segoe UI', 'Calibri';"
        " font-size: 11px;"
        " background: transparent;"
        "}"
    );
    feedback_label_->setGeometry(kCardX - 40, kCardY + kCardH + 10, kCardW + 80, 34);
    if (external_standby_mode_) {
        feedback_label_->setStyleSheet(
            "QLabel { color: #8befff; font-family: 'Segoe UI', 'Calibri'; font-size: 11px; background: transparent; }"
        );
        feedback_label_->setText("Always-on voice standby will start after unlock and show live health in the GUI.");
    }

    connect(unlock_button_, &QPushButton::clicked, this, [this]() { onAuthenticate(); });
    connect(face_auth_button_, &QPushButton::clicked, this, [this]() { onBiometricAuthenticate(); });
    connect(enroll_face_button_, &QPushButton::clicked, this, [this]() { onEnrollFace(); });
    connect(auth_input_, &QLineEdit::returnPressed, this, [this]() { onAuthenticate(); });
    auth_input_->setFocus();

    if (face_only_mode_) {
        feedback_label_->setStyleSheet(
            "QLabel { color: #8befff; font-family: 'Segoe UI', 'Calibri'; font-size: 11px; background: transparent; }"
        );
        feedback_label_->setText("Face-only mode enabled. Scanning your face now...");
        QTimer::singleShot(450, this, [this]() { onBiometricAuthenticate(); });
    } else {
        showPasswordTab();
    }
}

void SplashScreen::showPasswordTab() {
    if (auth_input_ == nullptr || face_only_mode_) {
        return;
    }
    auth_input_->show();
    unlock_button_->show();
    face_auth_button_->setGeometry(face_auth_button_->x(), unlock_button_->y() + unlock_button_->height() + 22,
                                    face_auth_button_->width(), 58);
    face_auth_button_->setText("◎   Scan Face\nUse your camera to unlock");

    password_tab_btn_->setStyleSheet(
        "QPushButton { background-color: rgba(0, 180, 255, 40); color: #eaffff; border: 1.5px solid #00d5ff; "
        "border-radius: 9px; font-family: 'Segoe UI', 'Calibri'; font-size: 12px; font-weight: 700; }");
    biometric_tab_btn_->setStyleSheet(
        "QPushButton { background-color: rgba(255, 255, 255, 10); color: #7d95a8; border: 1px solid #223347; "
        "border-radius: 9px; font-family: 'Segoe UI', 'Calibri'; font-size: 12px; font-weight: 600; }");
    auth_input_->setFocus();
    update();
}

void SplashScreen::showBiometricTab() {
    if (auth_input_ == nullptr || face_only_mode_) {
        return;
    }
    auth_input_->hide();
    unlock_button_->hide();
    face_auth_button_->setGeometry(auth_input_->x(), auth_input_->y(), auth_input_->width(), 96);
    face_auth_button_->setText("◎   Scan Face\nUse your camera to unlock");

    password_tab_btn_->setStyleSheet(
        "QPushButton { background-color: rgba(255, 255, 255, 10); color: #7d95a8; border: 1px solid #223347; "
        "border-radius: 9px; font-family: 'Segoe UI', 'Calibri'; font-size: 12px; font-weight: 600; }");
    biometric_tab_btn_->setStyleSheet(
        "QPushButton { background-color: rgba(0, 180, 255, 40); color: #eaffff; border: 1.5px solid #00d5ff; "
        "border-radius: 9px; font-family: 'Segoe UI', 'Calibri'; font-size: 12px; font-weight: 700; }");
    update();
}

bool SplashScreen::isValidAccessKey(const QString& text) const {
    const auto token = text.trimmed();
    if (token.isEmpty()) {
        return false;
    }

    const QString appDir = QCoreApplication::applicationDirPath();
    QDir d(appDir);
    d.cdUp();
    const QString envPath = d.absoluteFilePath(".env");

    QFile f(envPath);
    QString configuredPasskey;
    if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        while (!f.atEnd()) {
            const auto line = QString::fromUtf8(f.readLine()).trimmed();
            if (line.startsWith("CODEBEAT_CRITICAL_PASSKEY=")) {
                configuredPasskey = line.mid(24).trimmed();
                break;
            }
        }
        f.close();
    }

    if (!configuredPasskey.isEmpty()) {
        return token == configuredPasskey;
    }

    const auto lowerToken = token.toLower();
    if (lowerToken == "code10111011" ||
        lowerToken == "code1011011" ||
        lowerToken == "codebeat" ||
        lowerToken == "open codebeat" ||
        lowerToken == "activate" ||
        lowerToken == "activate codebeat") {
        return true;
    }

    return false;
}

void SplashScreen::onAuthenticate() {
    if (face_only_mode_) {
        feedback_label_->setStyleSheet(
            "QLabel { color: #ffcc66; font-family: 'Segoe UI', 'Calibri'; font-size: 11px; background: transparent; }"
        );
        feedback_label_->setText("Face-only mode is enabled. Use Face Unlock or Enroll Face.");
        return;
    }

    const auto entered = auth_input_->text();
    if (isValidAccessKey(entered)) {
        updateStatus("Access granted • entering system...");
        feedback_label_->setStyleSheet(
            "QLabel { color: #7bffba; font-family: 'Segoe UI', 'Calibri'; font-size: 11px; background: transparent; }"
        );
        feedback_label_->setText("Access granted");
        emit finished();
        return;
    }

    feedback_label_->setStyleSheet(
        "QLabel { color: #ff86b6; font-family: 'Segoe UI', 'Calibri'; font-size: 11px; background: transparent; }"
    );
    feedback_label_->setText("Invalid wake word/passkey. Try again.");
    auth_input_->selectAll();
    auth_input_->setFocus();
}

void SplashScreen::onBiometricAuthenticate() {
    updateStatus("Biometric scan in progress...");

    const QString appDir = QCoreApplication::applicationDirPath();
    QDir d(appDir);
    d.cdUp(); // from build_gui -> project root
    const QString scriptPath = d.absoluteFilePath("face_auth.sh");

    // Linux face auth hook:
    // 1) howdy test if available
    // 2) OpenCV python fallback
    QProcess proc;
    proc.start(scriptPath, {});
    const bool done = proc.waitForFinished(18000);

    if (done && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0) {
        updateStatus("Biometric authentication successful • entering system...");
        feedback_label_->setStyleSheet(
            "QLabel { color: #7bffba; font-family: 'Segoe UI', 'Calibri'; font-size: 11px; background: transparent; }"
        );
        feedback_label_->setText("Biometric ID confirmed");
        emit finished();
        return;
    }

    const auto err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
    QString shortErr = err.isEmpty() ? QString("Face authentication unavailable/failed") : err;
    if (shortErr.contains("No enrolled owner face profile found", Qt::CaseInsensitive)) {
        shortErr = "No face profile yet. Run ./face_auth.sh --enroll, then try Face Auth again.";
    } else {
        const auto lines = shortErr.split('\n', Qt::SkipEmptyParts);
        if (!lines.isEmpty()) {
            shortErr = lines.back().trimmed();
        }
    }

    updateStatus("Biometric check unavailable or failed");
    feedback_label_->setStyleSheet(
        "QLabel { color: #ffcc66; font-family: 'Segoe UI', 'Calibri'; font-size: 11px; background: transparent; }"
    );
    feedback_label_->setText(shortErr + (face_only_mode_ ? " • re-enroll or fix camera" : " • use passkey unlock"));
    auth_input_->setFocus();
}

void SplashScreen::onEnrollFace() {
    bool ok = false;
    const QString pass = QInputDialog::getText(
        this,
        "Authorize Face Enrollment",
        "Enter passkey to enroll face:",
        QLineEdit::Password,
        QString(),
        &ok);

    if (!ok) {
        return;
    }

    if (!isValidAccessKey(pass)) {
        feedback_label_->setStyleSheet(
            "QLabel { color: #ff86b6; font-family: 'Segoe UI', 'Calibri'; font-size: 11px; background: transparent; }"
        );
        feedback_label_->setText("Invalid passkey. Face enrollment denied.");
        return;
    }

    updateStatus("Face enrollment started... look at camera");

    const QString appDir = QCoreApplication::applicationDirPath();
    QDir d(appDir);
    d.cdUp();
    const QString scriptPath = d.absoluteFilePath("face_auth.sh");

    QProcess proc;
    proc.start(scriptPath, {"--enroll"});
    const bool done = proc.waitForFinished(45000);

    if (done && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0) {
        updateStatus("Face enrollment complete. You can now use Face Auth.");
        feedback_label_->setStyleSheet(
            "QLabel { color: #7bffba; font-family: 'Segoe UI', 'Calibri'; font-size: 11px; background: transparent; }"
        );
        feedback_label_->setText("Enrollment complete. Click Face Auth to unlock.");
        return;
    }

    const auto err = QString::fromUtf8(proc.readAllStandardError()).trimmed();
    QString shortErr = err.isEmpty() ? QString("Face enrollment failed") : err;
    const auto lines = shortErr.split('\n', Qt::SkipEmptyParts);
    if (!lines.isEmpty()) {
        shortErr = lines.back().trimmed();
    }

    if (shortErr.contains("already enrolled", Qt::CaseInsensitive) || proc.exitCode() == 15) {
        shortErr = "Face enrollment limit reached (2/2). Face unlock is active; no more enrollment.";
    }

    updateStatus("Face enrollment unavailable or failed");
    feedback_label_->setStyleSheet(
        "QLabel { color: #ffcc66; font-family: 'Segoe UI', 'Calibri'; font-size: 11px; background: transparent; }"
    );
    feedback_label_->setText(shortErr + " • you can still use passkey unlock");
}

void SplashScreen::updateStatus(const QString& status) {
    status_text_ = status;
    update();
}

void SplashScreen::paintEvent(QPaintEvent* /*event*/) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const float pulse = 0.5f + 0.5f * std::sin(animation_frame_ * 0.5f);
    const QPoint heroCenter(width() / 2, 172);

    // --- Deep space background: near-black with a soft glow well behind the hero ---
    QRadialGradient bg(heroCenter, width() * 0.8);
    bg.setColorAt(0.0, QColor(34, 24, 70));
    bg.setColorAt(0.35, QColor(18, 16, 44));
    bg.setColorAt(0.7, QColor(8, 8, 22));
    bg.setColorAt(1.0, QColor(2, 2, 8));
    p.fillRect(rect(), bg);

    // A tall, very soft violet nebula wash behind everything for extra depth.
    QLinearGradient nebula(0, 0, width(), height());
    nebula.setColorAt(0.0, QColor(60, 30, 110, 50));
    nebula.setColorAt(0.5, QColor(20, 40, 100, 20));
    nebula.setColorAt(1.0, QColor(10, 10, 30, 0));
    p.fillRect(rect(), nebula);

    // A faint scattered starfield for depth (deterministic, not animated).
    p.setPen(Qt::NoPen);
    for (int i = 0; i < 110; ++i) {
        // Cheap deterministic pseudo-random spread so it doesn't reshuffle every frame.
        const int sx = (i * 137 + 29) % width();
        const int sy = (i * 251 + 71) % (height() - 140);
        const int size = 1 + (i % 3 == 0 ? 1 : 0);
        p.setBrush(QColor(200, 220, 255, 40 + (i % 5) * 20));
        p.drawEllipse(QPoint(sx, sy), size, size);
    }

    // --- Distant planet, top-right ---
    {
        const QPoint planetCenter(width() - 90, 150);
        QRadialGradient planetGrad(planetCenter - QPoint(22, 22), 95);
        planetGrad.setColorAt(0.0, QColor(120, 150, 210, 220));
        planetGrad.setColorAt(0.5, QColor(60, 80, 150, 200));
        planetGrad.setColorAt(1.0, QColor(15, 15, 40, 0));
        p.setBrush(planetGrad);
        p.setPen(Qt::NoPen);
        p.drawEllipse(planetCenter, 80, 80);
    }

    // --- City-light silhouettes hugging the left/right edges ---
    auto drawSkyline = [&](bool onLeft) {
        const int baseY = height() - 60;
        int x = onLeft ? -20 : width() - 190;
        for (int i = 0; i < 9; ++i) {
            const int bw = 14 + (i % 3) * 9;
            const int bh = 90 + ((i * 71 + (onLeft ? 13 : 41)) % 340);
            const QRect tower(x, baseY - bh, bw, bh);
            const QColor accent = (i % 2 == 0) ? QColor(0, 213, 255) : QColor(170, 100, 255);

            p.setPen(Qt::NoPen);
            p.setBrush(QColor(5, 7, 16, 235));
            p.drawRect(tower);

            // A tall thin glowing accent line up one edge of some towers —
            // the neon "laser stripe" look from the reference skyline.
            if (i % 3 != 2) {
                QLinearGradient stripe(tower.x(), tower.y(), tower.x(), tower.bottom());
                stripe.setColorAt(0.0, QColor(accent.red(), accent.green(), accent.blue(), 210));
                stripe.setColorAt(1.0, QColor(accent.red(), accent.green(), accent.blue(), 40));
                p.setBrush(stripe);
                p.drawRect(tower.x() + (onLeft ? bw - 2 : 0), tower.y(), 2, bh);
            }

            // A scatter of glowing windows.
            p.setBrush(QColor(accent.red(), accent.green(), accent.blue(), 150));
            for (int wRow = 0; wRow < bh / 22; ++wRow) {
                p.drawRect(tower.x() + 4 + (wRow % 2) * (bw / 2), tower.y() + 10 + wRow * 22, 3, 3);
            }
            x += bw + 7;
        }
    };
    drawSkyline(true);
    drawSkyline(false);

    // --- Bright cross-beam of light through the hero (vertical + horizontal) ---
    {
        // Wide soft glow pass first, then a crisp bright core on top — the
        // combination is what makes it read as a light beam vs. a line.
        QLinearGradient vGlow(heroCenter.x(), 0, heroCenter.x(), height());
        vGlow.setColorAt(0.0, QColor(150, 210, 255, 0));
        vGlow.setColorAt(0.18, QColor(190, 225, 255, static_cast<int>(60 * pulse)));
        vGlow.setColorAt(0.5, QColor(150, 210, 255, 0));
        p.fillRect(QRectF(heroCenter.x() - 9, 0, 18, height() * 0.6), vGlow);

        QLinearGradient vCore(heroCenter.x(), 0, heroCenter.x(), height());
        vCore.setColorAt(0.0, QColor(210, 235, 255, 0));
        vCore.setColorAt(0.18, QColor(230, 245, 255, static_cast<int>(180 * pulse)));
        vCore.setColorAt(0.5, QColor(210, 235, 255, 0));
        p.fillRect(QRectF(heroCenter.x() - 1.3, 0, 2.6, height() * 0.6), vCore);

        QLinearGradient hGlow(0, heroCenter.y(), width(), heroCenter.y());
        hGlow.setColorAt(0.0, QColor(150, 210, 255, 0));
        hGlow.setColorAt(0.5, QColor(190, 225, 255, static_cast<int>(55 * pulse)));
        hGlow.setColorAt(1.0, QColor(150, 210, 255, 0));
        p.fillRect(QRectF(0, heroCenter.y() - 7, width(), 14), hGlow);

        QLinearGradient hCore(0, heroCenter.y(), width(), heroCenter.y());
        hCore.setColorAt(0.0, QColor(210, 235, 255, 0));
        hCore.setColorAt(0.5, QColor(230, 245, 255, static_cast<int>(130 * pulse)));
        hCore.setColorAt(1.0, QColor(210, 235, 255, 0));
        p.fillRect(QRectF(0, heroCenter.y() - 1.1, width(), 2.2), hCore);
    }

    // Reusable stylized outline-brain renderer: left hemisphere cyan, right
    // hemisphere purple, cached paths just translated/scaled — see
    // buildBrainPath(). Used for both the small top-left mark and the hero.
    auto drawBrain = [&](const QPoint& center, qreal scale, qreal alpha) {
        p.save();
        p.translate(center);
        p.scale(scale, scale);
        p.setBrush(Qt::NoBrush);

        const QColor leftColor(80, 190, 255);
        const QColor rightColor(170, 120, 255);

        // Cheap bloom: a couple of wider, fainter passes behind the crisp
        // outline so the brain actually glows instead of reading as a flat
        // wireframe scribble.
        for (int i = 3; i >= 1; --i) {
            const qreal w = (2.2 + i * 2.6) / scale;
            const int a = static_cast<int>((26 - i * 4) * alpha);
            QPen glowL(leftColor, w);
            glowL.setColor(QColor(leftColor.red(), leftColor.green(), leftColor.blue(), a));
            glowL.setJoinStyle(Qt::RoundJoin);
            p.setPen(glowL);
            p.drawPath(brain_paths_.left);
            QPen glowR(rightColor, w);
            glowR.setColor(QColor(rightColor.red(), rightColor.green(), rightColor.blue(), a));
            glowR.setJoinStyle(Qt::RoundJoin);
            p.setPen(glowR);
            p.drawPath(brain_paths_.right);
        }

        QPen leftPen(QColor(leftColor.red(), leftColor.green(), leftColor.blue(), static_cast<int>(255 * alpha)),
                     2.4 / scale);
        leftPen.setJoinStyle(Qt::RoundJoin);
        p.setPen(leftPen);
        p.drawPath(brain_paths_.left);
        QPen rightPen(
            QColor(rightColor.red(), rightColor.green(), rightColor.blue(), static_cast<int>(255 * alpha)),
            2.4 / scale);
        rightPen.setJoinStyle(Qt::RoundJoin);
        p.setPen(rightPen);
        p.drawPath(brain_paths_.right);

        QPen foldPenL(QColor(leftColor.red(), leftColor.green(), leftColor.blue(), static_cast<int>(150 * alpha)),
                      1.3 / scale);
        p.setPen(foldPenL);
        p.drawPath(brain_paths_.leftFolds);
        QPen foldPenR(
            QColor(rightColor.red(), rightColor.green(), rightColor.blue(), static_cast<int>(150 * alpha)),
            1.3 / scale);
        p.setPen(foldPenR);
        p.drawPath(brain_paths_.rightFolds);

        QPen dividePen(QColor(235, 245, 255, static_cast<int>(220 * alpha)), 1.8 / scale);
        p.setPen(dividePen);
        p.drawLine(QPointF(0, -0.44), QPointF(0, 0.46));
        p.restore();
    };

    // --- Top bar: small brand lockup (left) + mood tagline (right) ---
    drawBrain(QPoint(40, 34), 15.0, 1.0);
    p.setPen(QColor(235, 245, 255, 230));
    p.setFont(QFont("Segoe UI, Calibri", 13, QFont::Bold));
    p.drawText(QRect(58, 22, 240, 22), Qt::AlignLeft | Qt::AlignVCenter, "CODEBEAT");
    p.setFont(QFont("Segoe UI, Calibri", 8, QFont::Normal));
    p.setPen(QColor(120, 170, 210, 170));
    p.drawText(QRect(58, 42, 240, 16), Qt::AlignLeft | Qt::AlignVCenter, "AI ASSISTANT");

    p.setFont(QFont("Segoe UI, Calibri", 9, QFont::Normal));
    p.setPen(QColor(130, 190, 220, 150));
    p.drawText(QRect(width() - 430, 28, 400, 20), Qt::AlignRight | Qt::AlignVCenter,
               "THINK  •  BUILD  •  AUTOMATE  •  TOGETHER");

    // --- Hero: pulsing HUD rings around a glowing outline-brain glyph ---
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(140, 90, 255, static_cast<int>(55 * pulse)));
    p.drawEllipse(heroCenter, 165, 165);
    p.setBrush(QColor(0, 190, 255, static_cast<int>(75 * pulse)));
    p.drawEllipse(heroCenter, 118, 118);
    p.setBrush(QColor(0, 220, 255, static_cast<int>(100 * pulse)));
    p.drawEllipse(heroCenter, 70, 70);
    p.setBrush(QColor(120, 235, 255, static_cast<int>(90 * pulse)));
    p.drawEllipse(heroCenter, 34, 34);

    // Two concentric HUD rings, slowly rotating cyan -> purple, each with a
    // soft bloom stack behind the crisp line so they actually read as glowing
    // neon rather than flat drafting lines.
    auto drawGlowRing = [&](int radius, qreal rotationDeg, qreal baseWidth, int baseAlpha) {
        QConicalGradient grad(heroCenter, rotationDeg);
        grad.setColorAt(0.0, QColor(0, 213, 255, baseAlpha));
        grad.setColorAt(0.5, QColor(150, 100, 255, baseAlpha));
        grad.setColorAt(1.0, QColor(0, 213, 255, baseAlpha));
        p.setBrush(Qt::NoBrush);
        for (int i = 3; i >= 1; --i) {
            QPen glow(QBrush(grad), baseWidth + i * 3.0);
            p.setOpacity((0.18 - i * 0.04) * (0.6 + 0.4 * pulse));
            p.setPen(glow);
            p.drawEllipse(heroCenter, radius, radius);
        }
        p.setOpacity(1.0);
        p.setPen(QPen(QBrush(grad), baseWidth));
        p.drawEllipse(heroCenter, radius, radius);
    };
    drawGlowRing(112, animation_frame_ * 12.0, 2.6, 235);
    drawGlowRing(150, -animation_frame_ * 8.0, 1.6, 150);

    drawBrain(heroCenter, 98.0, 1.0);

    // --- Wordmark + subtitle stack (positions computed once in computeLayout()) ---
    QFont logo_font("Segoe UI, Calibri", 42, QFont::Black);
    p.setFont(logo_font);
    QLinearGradient text_grad(width() / 2.0 - 200, 0, width() / 2.0 + 200, 0);
    text_grad.setColorAt(0.0, QColor(120, 220, 255));
    text_grad.setColorAt(0.55, QColor(160, 170, 255));
    text_grad.setColorAt(1.0, QColor(180, 120, 255));
    p.setPen(QPen(QBrush(text_grad), 1));
    p.drawText(rect().adjusted(0, title_y_, 0, 0), Qt::AlignHCenter | Qt::AlignTop, "CODEBEAT");

    QFont aiFont("Segoe UI, Calibri", 13, QFont::Normal);
    aiFont.setLetterSpacing(QFont::AbsoluteSpacing, 3.0);
    p.setFont(aiFont);
    p.setPen(QColor(210, 235, 255, 210));
    p.drawText(rect().adjusted(0, ai_label_y_, 0, 0), Qt::AlignHCenter | Qt::AlignTop, "A I   A S S I S T A N T");

    p.setFont(QFont("Segoe UI, Calibri", 10, QFont::Normal));
    p.setPen(QColor(140, 190, 210, 165));
    p.drawText(rect().adjusted(0, subtitle_y_, 0, 0), Qt::AlignHCenter | Qt::AlignTop,
               "From-Scratch C++ Neural AI");

    // --- Status line (Initializing.../Access granted/etc, above the card) ---
    p.setFont(QFont("Segoe UI, Calibri", 10, QFont::Normal));
    p.setPen(QColor(150, 200, 220, 200));
    p.drawText(rect().adjusted(0, status_y_, 0, 0), Qt::AlignHCenter | Qt::AlignTop, status_text_);

    // --- Glass card behind the auth widgets ---
    constexpr int kCardX = 270;
    constexpr int kCardW = 500;
    const int kCardY = card_y_;
    constexpr int cardH = 384;
    const QRectF cardRect(kCardX, kCardY, kCardW, cardH);

    // Soft outer glow, then the card fill + border.
    for (int i = 6; i >= 1; --i) {
        QPainterPath glowPath;
        glowPath.addRoundedRect(cardRect.adjusted(-i * 3, -i * 3, i * 3, i * 3), 20 + i, 20 + i);
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(0, 190, 255, (7 - i) * 6));
        p.drawPath(glowPath);
    }
    QPainterPath cardPath;
    cardPath.addRoundedRect(cardRect, 18, 18);
    p.setBrush(QColor(8, 12, 28, 225));
    QLinearGradient borderGrad(cardRect.topLeft(), cardRect.bottomRight());
    borderGrad.setColorAt(0.0, QColor(0, 213, 255, 200));
    borderGrad.setColorAt(1.0, QColor(140, 90, 255, 200));
    p.setPen(QPen(QBrush(borderGrad), 1.6));
    p.drawPath(cardPath);

    // "OR" divider between the primary unlock button and the Scan Face card.
    const int dividerY = kCardY + 247;
    QLinearGradient dividerGradL(kCardX + 26, dividerY, kCardX + 190, dividerY);
    dividerGradL.setColorAt(0.0, QColor(80, 140, 200, 0));
    dividerGradL.setColorAt(1.0, QColor(80, 140, 200, 140));
    p.setPen(QPen(QBrush(dividerGradL), 1));
    p.drawLine(kCardX + 26, dividerY, kCardX + 190, dividerY);
    QLinearGradient dividerGradR(kCardX + kCardW - 190, dividerY, kCardX + kCardW - 26, dividerY);
    dividerGradR.setColorAt(0.0, QColor(80, 140, 200, 140));
    dividerGradR.setColorAt(1.0, QColor(80, 140, 200, 0));
    p.setPen(QPen(QBrush(dividerGradR), 1));
    p.drawLine(kCardX + kCardW - 190, dividerY, kCardX + kCardW - 26, dividerY);
    p.setPen(QColor(130, 180, 210, 190));
    p.setFont(QFont("Segoe UI, Calibri", 9, QFont::Normal));
    p.drawText(QRect(kCardX + kCardW / 2 - 20, dividerY - 9, 40, 18), Qt::AlignCenter, "OR");

    // --- Distant mountain ridge along the very bottom edge ---
    {
        QPainterPath ridge;
        ridge.moveTo(0, height());
        const int ridgeBaseY = height() - 60;
        for (int x = 0; x <= width(); x += 40) {
            const int bump = (x * 37) % 70;
            ridge.lineTo(x, ridgeBaseY - bump);
        }
        ridge.lineTo(width(), height());
        ridge.closeSubpath();
        p.setPen(Qt::NoPen);
        p.setBrush(QColor(8, 10, 22, 235));
        p.drawPath(ridge);
    }

    // --- Glowing circular platform the card appears to float above ---
    const QPoint padCenter(width() / 2, kCardY + cardH + 96);

    // Broad soft glow wash first (the "light pooling on the floor" effect).
    QRadialGradient padGlow(padCenter, 320, padCenter);
    padGlow.setColorAt(0.0, QColor(0, 213, 255, static_cast<int>(95 * pulse)));
    padGlow.setColorAt(0.45, QColor(140, 90, 255, static_cast<int>(45 * pulse)));
    padGlow.setColorAt(1.0, QColor(0, 0, 0, 0));
    p.setPen(Qt::NoPen);
    p.setBrush(padGlow);
    p.save();
    p.translate(padCenter);
    p.scale(1.0, 0.22);
    p.translate(-padCenter);
    p.drawEllipse(padCenter, 320, 320);
    p.restore();

    // Several bright concentric rings on the pad.
    for (int r = 260; r >= 40; r -= 40) {
        const int alpha = static_cast<int>((60 - r / 6) * pulse) + 40;
        p.setPen(QPen(QColor(0, 213, 255, std::clamp(alpha, 20, 180)), 2.0));
        p.setBrush(Qt::NoBrush);
        p.save();
        p.translate(padCenter);
        p.scale(1.0, 0.22);
        p.translate(-padCenter);
        p.drawEllipse(padCenter, r, r);
        p.restore();
    }

    // Radiating light spokes, like the reference's landing-pad floor lines.
    p.setPen(QPen(QColor(150, 210, 255, static_cast<int>(90 * pulse)), 1.4));
    for (int i = 0; i < 12; ++i) {
        const qreal angle = i * (3.14159265358979323846 / 6.0);
        const qreal ex = std::cos(angle);
        const qreal ey = std::sin(angle) * 0.22;
        p.drawLine(QPointF(padCenter.x() + ex * 40, padCenter.y() + ey * 40),
                   QPointF(padCenter.x() + ex * 280, padCenter.y() + ey * 280));
    }

    // A bright cross-beam accent on the platform, echoing the hero's beams.
    p.setPen(QPen(QColor(220, 240, 255, static_cast<int>(200 * pulse)), 2.4));
    p.drawLine(padCenter.x(), padCenter.y() - 18, padCenter.x(), padCenter.y() + 18);
    p.drawLine(padCenter.x() - 90, padCenter.y(), padCenter.x() + 90, padCenter.y());

    // --- One quiet line of real system status, instead of competing boxes ---
    p.setFont(QFont("Segoe UI, Calibri", 9, QFont::Normal));
    p.setPen(QColor(110, 150, 180, 160));
    const QString statusLine =
        QString("ML Engine  •  Safety Active  •  Tokenizer Ready  •  %1")
            .arg(external_standby_mode_ ? "Standby Armed" : "Local Mode");
    p.drawText(QRect(0, height() - 30, width(), 20), Qt::AlignHCenter | Qt::AlignVCenter, statusLine);
}

#endif
