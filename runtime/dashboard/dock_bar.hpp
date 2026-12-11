#pragma once

#include <QString>
#include <QWidget>

QT_BEGIN_NAMESPACE
class QLabel;
class QTimer;
QT_END_NAMESPACE

// The bottom dock/taskbar from the mockup: Codebeat logo at left, centred
// app launcher icons, and status icons + live clock at right. Emits
// actionRequested(id) for MainWindow to route (page switches, app
// launches, voice capture, notifications).
class DockBar final : public QWidget {
    Q_OBJECT

public:
    explicit DockBar(QWidget* parent = nullptr);

signals:
    void actionRequested(const QString& id);

private:
    QLabel* clockLabel_{nullptr};
    QLabel* dateLabel_{nullptr};
    QTimer* clockTimer_{nullptr};

    void refreshClock();
};
