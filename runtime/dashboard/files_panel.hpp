#pragma once

#include <QString>
#include <QWidget>

QT_BEGIN_NAMESPACE
class QLabel;
class QVBoxLayout;
QT_END_NAMESPACE

// Real file/folder browser rooted at the user's home directory — click a
// folder to navigate into it, click a file to open it (emits
// fileOpenRequested so MainWindow can load it into the Editor tab).
class FilesPanel final : public QWidget {
    Q_OBJECT

public:
    explicit FilesPanel(QWidget* parent = nullptr);

    void setRootPath(const QString& path);

signals:
    void fileOpenRequested(const QString& absolutePath);

private:
    void refresh();
    void navigateTo(const QString& absoluteDirPath);

    QString rootPath_;
    QString currentPath_;
    QLabel* breadcrumb_{nullptr};
    QVBoxLayout* listLayout_{nullptr};
    QLabel* footer1_{nullptr};
    QLabel* footer2_{nullptr};
};
