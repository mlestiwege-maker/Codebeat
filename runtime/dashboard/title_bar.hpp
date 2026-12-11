#pragma once

#include <QWidget>

QT_BEGIN_NAMESPACE
class QLabel;
class QLineEdit;
class QPushButton;
class QToolButton;
class QMouseEvent;
QT_END_NAMESPACE

// The frameless window's custom title bar: logo, global command/search
// field, voice-status pill, notification/settings icons, account menu and
// the min/maximize/close window controls. Implements drag-to-move itself
// by moving window() directly on mouse drag over its empty background.
class TitleBar final : public QWidget {
    Q_OBJECT

public:
    explicit TitleBar(QWidget* parent = nullptr);

    QLineEdit* searchInput() const { return searchInput_; }
    void setOwnerName(const QString& name);
    QPushButton* voicePlayButton() const { return voicePlayButton_; }
    // The "VOICE ACTIVE\nListening for wake word..." pill text label —
    // this is what MainWindow::updateVoiceModeBadge() writes into.
    QLabel* voiceStatusLabel() const { return voiceStatusLabel_; }

signals:
    void minimizeClicked();
    void maximizeRestoreClicked();
    void closeClicked();
    void lockRequested();
    // The bell/insights/settings icon buttons — MainWindow decides what
    // each does (jump to Notifications, run a status check, open Settings).
    void bellClicked();
    void insightsClicked();
    void settingsClicked();

protected:
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    QLineEdit* searchInput_{nullptr};
    QPushButton* searchChip_{nullptr};
    QToolButton* accountBtn_{nullptr};
    QPushButton* voicePlayButton_{nullptr};
    QLabel* voiceStatusLabel_{nullptr};

    bool dragging_{false};
    QPoint dragStartGlobalPos_{};
    QPoint windowStartPos_{};
};
