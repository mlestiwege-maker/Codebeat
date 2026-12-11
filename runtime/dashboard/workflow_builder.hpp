#pragma once

#include <QList>
#include <QString>
#include <QWidget>

QT_BEGIN_NAMESPACE
class QComboBox;
class QLabel;
class QLineEdit;
class QVBoxLayout;
QT_END_NAMESPACE

// One user-defined automation: a trigger plus a single action.
// triggerType: manual | schedule_daily | file_watch | wake_phrase
// actionType:  open_app | speak | remind | run_command | open_url
// Params may contain "{file}" (replaced with the triggering file path).
struct CustomWorkflowDef {
    QString id;
    QString name;
    QString triggerType{QStringLiteral("manual")};
    QString triggerParam;
    QString actionType{QStringLiteral("speak")};
    QString actionParam;
    bool enabled{true};
};

// Visual builder for custom workflows, shown under the built-in toggles on
// the Automation page: a small form (name / trigger / action) plus the
// saved list with run/enable/delete controls. Execution lives in
// MainWindow (scheduler, file watcher, wake-phrase hook).
class WorkflowBuilderPanel final : public QWidget {
    Q_OBJECT

public:
    explicit WorkflowBuilderPanel(QWidget* parent = nullptr);

    void setWorkflows(const QList<CustomWorkflowDef>& defs);

signals:
    void saveRequested(const CustomWorkflowDef& def);
    void runRequested(const QString& id);
    void deleteRequested(const QString& id);
    void enabledToggled(const QString& id, bool enabled);

private:
    void rebuild();

    QList<CustomWorkflowDef> defs_;
    QLineEdit* nameEdit_{nullptr};
    QComboBox* triggerCombo_{nullptr};
    QLineEdit* triggerParamEdit_{nullptr};
    QComboBox* actionCombo_{nullptr};
    QLineEdit* actionParamEdit_{nullptr};
    QVBoxLayout* listLayout_{nullptr};
};
