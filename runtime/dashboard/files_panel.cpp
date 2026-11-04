#include "runtime/dashboard/files_panel.hpp"

#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QScrollArea>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

#include "runtime/dashboard/theme.hpp"

#include <sys/statvfs.h>

using namespace codebeat::dashboard::theme;

namespace {

QToolButton* miniIconButton(QWidget* parent, const QString& themeIcon, QStyle::StandardPixmap fallback) {
    auto* btn = new QToolButton(parent);
    btn->setIcon(themedIcon(themeIcon, fallback));
    btn->setFixedSize(22, 22);
    btn->setStyleSheet(
        "QToolButton { background-color: transparent; border: none; border-radius: 5px; }"
        "QToolButton:hover { background-color: #101a24; }");
    return btn;
}

QPushButton* makeRowButton(QWidget* parent, const QString& icon, QStyle::StandardPixmap fallback,
                            const QString& name, const QString& meta, const QString& when) {
    auto* btn = new QPushButton(parent);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setFlat(true);
    btn->setStyleSheet(
        QString("QPushButton { background-color: transparent; border: none; text-align: left; "
                "color: %1; font-family: 'Segoe UI'; font-size: 11px; padding: 3px 4px; border-radius: 4px; }"
                "QPushButton:hover { background-color: #101a24; }")
            .arg(kTextPrimary));

    auto* row = new QHBoxLayout(btn);
    row->setContentsMargins(4, 2, 4, 2);
    row->setSpacing(8);
    auto* iconLabel = new QLabel(btn);
    iconLabel->setPixmap(themedIcon(icon, fallback).pixmap(14, 14));
    row->addWidget(iconLabel);
    auto* nameLabel = new QLabel(name, btn);
    nameLabel->setStyleSheet(QString("color: %1; border: none; background: transparent;").arg(kTextPrimary));
    row->addWidget(nameLabel, 1);
    if (!meta.isEmpty()) {
        auto* metaLabel = new QLabel(meta, btn);
        metaLabel->setStyleSheet(mutedLabel() + " background: transparent;");
        row->addWidget(metaLabel);
    }
    auto* whenLabel = new QLabel(when, btn);
    whenLabel->setStyleSheet(mutedLabel() + " background: transparent;");
    row->addWidget(whenLabel);
    return btn;
}

}  // namespace

FilesPanel::FilesPanel(QWidget* parent) : QWidget(parent) {
    setStyleSheet(cardFrame());
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 8, 10, 8);
    layout->setSpacing(6);

    auto* header = new QHBoxLayout();
    auto* title = new QLabel("Files", this);
    title->setStyleSheet(panelTitleLabel());
    header->addWidget(title);
    header->addStretch();
    auto* refreshBtn = miniIconButton(this, "view-refresh", QStyle::SP_BrowserReload);
    auto* upBtn = miniIconButton(this, "go-up", QStyle::SP_ArrowUp);
    header->addWidget(refreshBtn);
    header->addWidget(upBtn);
    layout->addLayout(header);

    breadcrumb_ = new QLabel(this);
    breadcrumb_->setStyleSheet(mutedLabel());
    breadcrumb_->setWordWrap(true);
    layout->addWidget(breadcrumb_);

    auto* line = new QFrame(this);
    line->setFrameShape(QFrame::HLine);
    line->setStyleSheet(QString("background-color: %1; max-height: 1px; border: none;").arg(kBorder));
    layout->addWidget(line);

    auto* scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setStyleSheet("QScrollArea { background: transparent; border: none; }");

    auto* listWidget = new QWidget(scroll);
    listLayout_ = new QVBoxLayout(listWidget);
    listLayout_->setContentsMargins(0, 2, 0, 2);
    listLayout_->setSpacing(1);
    scroll->setWidget(listWidget);
    layout->addWidget(scroll, 1);

    auto* footerLine = new QFrame(this);
    footerLine->setFrameShape(QFrame::HLine);
    footerLine->setStyleSheet(QString("background-color: %1; max-height: 1px; border: none;").arg(kBorder));
    layout->addWidget(footerLine);

    footer1_ = new QLabel(this);
    footer1_->setStyleSheet(mutedLabel());
    layout->addWidget(footer1_);
    footer2_ = new QLabel(this);
    footer2_->setStyleSheet(mutedLabel());
    layout->addWidget(footer2_);

    QObject::connect(refreshBtn, &QToolButton::clicked, this, [this]() { refresh(); });
    QObject::connect(upBtn, &QToolButton::clicked, this, [this]() {
        QDir dir(currentPath_);
        if (dir.cdUp() && dir.absolutePath().startsWith(rootPath_)) {
            navigateTo(dir.absolutePath());
        } else if (currentPath_ != rootPath_) {
            navigateTo(rootPath_);
        }
    });

    // Rooted at the user's home directory rather than the Codebeat project
    // folder — a file browser that can only see one app's own source tree
    // isn't useful as a general file manager.
    setRootPath(QDir::homePath());
}

void FilesPanel::setRootPath(const QString& path) {
    rootPath_ = path;
    navigateTo(path);
}

void FilesPanel::navigateTo(const QString& absoluteDirPath) {
    currentPath_ = absoluteDirPath;
    refresh();
}

void FilesPanel::refresh() {
    while (auto* item = listLayout_->takeAt(0)) {
        if (auto* w = item->widget()) {
            w->deleteLater();
        }
        delete item;
    }

    QDir dir(currentPath_);
    QString shown = dir.absolutePath();
    if (shown.startsWith(rootPath_)) {
        shown = shown.mid(rootPath_.size());
        shown = shown.isEmpty() ? "/" : shown;
    }
    breadcrumb_->setText(shown);

    const auto entries = dir.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot,
                                            QDir::DirsFirst | QDir::Name | QDir::IgnoreCase);
    int folderCount = 0;
    int fileCount = 0;
    qint64 totalBytes = 0;

    for (const auto& info : entries) {
        const QString when = info.lastModified().toString("MMM d");
        if (info.isDir()) {
            ++folderCount;
            auto* row = makeRowButton(this, "folder", QStyle::SP_DirIcon, info.fileName(), "", when);
            const QString path = info.absoluteFilePath();
            QObject::connect(row, &QPushButton::clicked, this, [this, path]() { navigateTo(path); });
            listLayout_->addWidget(row);
        } else {
            ++fileCount;
            totalBytes += info.size();
            const QString sizeStr = QLocale().formattedDataSize(info.size(), 1);
            auto* row = makeRowButton(this, "text-x-generic", QStyle::SP_FileIcon, info.fileName(), sizeStr, when);
            const QString path = info.absoluteFilePath();
            QObject::connect(row, &QPushButton::clicked, this, [this, path]() { emit fileOpenRequested(path); });
            listLayout_->addWidget(row);
        }
    }
    listLayout_->addStretch();

    footer1_->setText(QString("%1 folders, %2 files (%3)")
                           .arg(folderCount)
                           .arg(fileCount)
                           .arg(QLocale().formattedDataSize(totalBytes, 1)));

    struct statvfs vfs {};
    if (statvfs(currentPath_.toLocal8Bit().constData(), &vfs) == 0) {
        const double freeGb =
            static_cast<double>(vfs.f_frsize) * static_cast<double>(vfs.f_bavail) / 1024.0 / 1024.0 / 1024.0;
        const double totalGb =
            static_cast<double>(vfs.f_frsize) * static_cast<double>(vfs.f_blocks) / 1024.0 / 1024.0 / 1024.0;
        footer2_->setText(QString("%1 GB free of %2 GB").arg(freeGb, 0, 'f', 0).arg(totalGb, 0, 'f', 0));
    }
}
