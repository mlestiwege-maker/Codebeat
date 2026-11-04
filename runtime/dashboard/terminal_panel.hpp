#pragma once

#include <QString>
#include <QWidget>

// Wraps a real embedded shell (QTermWidget, from libqtermwidget-dev) behind
// a small tab-strip header matching the mockup ("bash ×", "+"). Falls back to
// a static explanatory label when the dependency isn't available so the
// build never hard-fails on it.
class TerminalPanel final : public QWidget {
    Q_OBJECT

public:
    explicit TerminalPanel(QWidget* parent = nullptr);

    // True when a real shell is embedded (libqtermwidget was available).
    bool hasShell() const;

    // Move the keyboard focus into the shell so keystrokes are executed.
    void focusTerminal();

    // Type a command into the shell and press Enter.
    void runCommand(const QString& command);

protected:
    void showEvent(QShowEvent* event) override;

private:
    QWidget* console_{nullptr};
};
