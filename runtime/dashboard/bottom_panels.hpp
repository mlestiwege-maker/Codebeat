#pragma once

#include <QJsonArray>
#include <QList>
#include <QMap>
#include <QString>
#include <QWidget>

#include "ai/model_router.hpp"

QT_BEGIN_NAMESPACE
class QVBoxLayout;
class QLabel;
QT_END_NAMESPACE

// The bottom row of the dashboard: Quick Actions (each button reuses an
// existing runQuickAction()-style command — this is where the old HUD
// sidebar's shortcuts relocated to), Workflows (real, persisted toggle
// state + actually runs its action chain when clicked), and Plugins / AI
// Models (rendered from the app's real plugin_commands_ / model router
// config instead of static mockup rows).

class QuickActionsPanel final : public QWidget {
    Q_OBJECT

public:
    explicit QuickActionsPanel(QWidget* parent = nullptr);

signals:
    // Routed straight into MainWindow::runQuickAction(command).
    void quickActionTriggered(const QString& command);
    // "Voice Command" button — same action as the big mic circle.
    void voiceCommandRequested();
    // "Run Command" button — just focuses the title bar's search field.
    void runCommandRequested();
};

class WorkflowsPanel final : public QWidget {
    Q_OBJECT

public:
    explicit WorkflowsPanel(QWidget* parent = nullptr);

    bool isWorkflowEnabled(const QString& id) const { return enabled_.value(id, false); }

signals:
    // id is one of "start_coding" / "daily_check" / "backup_workspace" / "security_scan".
    void workflowTriggered(const QString& id);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void loadState();
    void saveState() const;

    QMap<QString, bool> enabled_;
    QMap<QObject*, QString> clickableRows_;
};

class PluginsPanel final : public QWidget {
    Q_OBJECT

public:
    explicit PluginsPanel(QWidget* parent = nullptr);

    // Real entries from MainWindow::pluginCommandsSnapshot().
    void setPlugins(const QJsonArray& commands);

signals:
    // A row's own trigger phrase — routed straight into MainWindow::runQuickAction().
    void pluginTriggered(const QString& trigger);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    QVBoxLayout* rowsLayout_{nullptr};
    QMap<QObject*, QString> clickableRows_;
};

// Mockup home bottom cards: Recent Projects (real directories by mtime),
// Current Task (live assistant state), Memory (real counts).
class RecentProjectsPanel final : public QWidget {
    Q_OBJECT

public:
    explicit RecentProjectsPanel(QWidget* parent = nullptr);
    void refreshProjects();

signals:
    void projectTriggered(const QString& path);

private:
    QVBoxLayout* rowsLayout_{nullptr};
};

class CurrentTaskPanel final : public QWidget {
    Q_OBJECT

public:
    explicit CurrentTaskPanel(QWidget* parent = nullptr);
    void setCurrentTask(const QString& title, const QString& subtitle);

private:
    QLabel* taskValue_{nullptr};
    QLabel* taskSub_{nullptr};
};

class MemoryCardPanel final : public QWidget {
    Q_OBJECT

public:
    explicit MemoryCardPanel(QWidget* parent = nullptr);
    void setMemoryInfo(int notes, int goals);

signals:
    void memoryCardClicked();

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    QLabel* notesLabel_{nullptr};
    QLabel* goalsLabel_{nullptr};
};

class ModelsPanel final : public QWidget {
    Q_OBJECT

public:
    explicit ModelsPanel(QWidget* parent = nullptr);

    // Real entries from MainWindow::aiModelEntries().
    void setModels(const QList<codebeat::ai::ModelRouter::ModelEntry>& entries);

private:
    QVBoxLayout* rowsLayout_{nullptr};
};
