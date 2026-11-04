#pragma once

#if defined(CODEBEAT_HAS_QT) && __has_include(<QWidget>)
#include <QWidget>
#include <QString>

#include "runtime/dashboard/brain_icon.hpp"

QT_BEGIN_NAMESPACE
class QLabel;
class QLineEdit;
class QPushButton;
QT_END_NAMESPACE

class SplashScreen final : public QWidget {
    Q_OBJECT

public:
    explicit SplashScreen(QWidget* parent = nullptr);
    void prepareForAuth();

protected:
    void paintEvent(class QPaintEvent* event) override;

signals:
    void finished();

private:
    void setupAuthUi();
    [[nodiscard]] bool isValidAccessKey(const QString& text) const;
    void onAuthenticate();
    void onEnrollFace();
    void onBiometricAuthenticate();
    void updateStatus(const QString& status);
    bool faceOnlyMode() const;
    // Vertical layout is computed once from real font metrics (see
    // setupAuthUi()) so the hero text block and the card never overlap;
    // paintEvent() reuses these same numbers instead of guessing again.
    void computeLayout();
    // Shared brain-mark geometry (see runtime/dashboard/brain_icon.hpp) —
    // built once and just translated/scaled at paint time.
    codebeat::dashboard::brainicon::BrainPaths brain_paths_;
    int title_y_{0};
    int ai_label_y_{0};
    int subtitle_y_{0};
    int status_y_{0};
    int card_y_{0};
    QString status_text_{"Initializing Codebeat...   "};
    int animation_frame_{0};
    bool face_only_mode_{false};
    QLabel* prompt_label_{nullptr};
    QLabel* subtitle_label_{nullptr};
    QLineEdit* auth_input_{nullptr};
    QPushButton* unlock_button_{nullptr};
    QPushButton* face_auth_button_{nullptr};
    QPushButton* enroll_face_button_{nullptr};
    QPushButton* password_tab_btn_{nullptr};
    QPushButton* biometric_tab_btn_{nullptr};
    QLabel* feedback_label_{nullptr};
    bool external_standby_mode_{false};

    void showPasswordTab();
    void showBiometricTab();
};
#else
class SplashScreen final {
public:
    explicit SplashScreen(void* = nullptr) {}
    void show() {}
    void finish(QWidget* = nullptr) {}
};
#endif
