#pragma once

#include <QString>
#include <QWidget>

QT_BEGIN_NAMESPACE
class QLabel;
class QPlainTextEdit;
class QPushButton;
QT_END_NAMESPACE

// A real, minimal text editor: opens and saves actual files on disk
// (Ctrl+S or the Save button). Used for files opened from FilesPanel.
class EditorPanel final : public QWidget {
    Q_OBJECT

public:
    explicit EditorPanel(QWidget* parent = nullptr);

public slots:
    void openFile(const QString& absolutePath);
    void saveFile();

private:
    void setDirty(bool dirty);

    QString currentPath_;
    QLabel* pathLabel_{nullptr};
    QLabel* dirtyDot_{nullptr};
    QPushButton* saveBtn_{nullptr};
    QPlainTextEdit* editor_{nullptr};
    bool dirty_{false};
};
