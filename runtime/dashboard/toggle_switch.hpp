#pragma once

#include <QAbstractButton>

// A checkable pill-style on/off switch, purely visual (no backend wired
// up to it — the Workflows panel it lives in is a static mockup).
class ToggleSwitch final : public QAbstractButton {
    Q_OBJECT

public:
    explicit ToggleSwitch(QWidget* parent = nullptr);

    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent* event) override;
};
