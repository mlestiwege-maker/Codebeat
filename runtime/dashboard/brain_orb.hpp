#pragma once

#include <QColor>
#include <QString>
#include <QWidget>

QT_BEGIN_NAMESPACE
class QTimer;
QT_END_NAMESPACE

// The glowing brain orb at the centre of the AI Home hero: concentric
// rotating neon rings (cyan -> purple conical gradient, like the splash
// screen's hero) around the shared brain mark. The ring colour follows
// the assistant state (ready/listening/speaking/thinking) pushed in via
// setState() from MainWindow::updateAiHomeSurface().
class BrainOrb final : public QWidget {
    Q_OBJECT

public:
    explicit BrainOrb(QWidget* parent = nullptr);

    void setState(const QString& text, const QColor& color);
    // 0..1 — breathes the glow alpha; driven by MainWindow's pulse tick.
    void setPulse(qreal level);

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    QString stateText_{QStringLiteral("READY")};
    QColor stateColor_{0, 213, 255};
    qreal pulse_{0.5};
    int rotation_{0};
    QTimer* timer_{nullptr};
};
