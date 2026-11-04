#pragma once

#include <QWidget>

QT_BEGIN_NAMESPACE
class QLineEdit;
class QToolButton;
QT_END_NAMESPACE

// A real embedded browser (Qt WebEngine) with an address bar and a
// "Summarize this page" action that feeds the page's visible text to the
// existing Ollama pipeline. Falls back to a static explanatory panel when
// WebEngine isn't available so the build never hard-fails on it.
class BrowserPanel final : public QWidget {
    Q_OBJECT

public:
    explicit BrowserPanel(QWidget* parent = nullptr);

    void navigateTo(const QString& urlOrQuery);
    // Searches for topic and, once the results page finishes loading,
    // automatically emits summarizeRequested with its extracted text —
    // the "research <topic>" command's search+read step.
    void researchTopic(const QString& topic);

signals:
    // Emitted with the page's plain-text content when the user asks to
    // summarize it; MainWindow wires this to the AI reply pipeline.
    void summarizeRequested(const QString& pageTitle, const QString& pageText);

private:
    QLineEdit* addressBar_{nullptr};
};
