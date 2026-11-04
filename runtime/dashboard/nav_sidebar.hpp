#pragma once

#include <QMap>
#include <QString>
#include <QWidget>

#include "runtime/dashboard/theme.hpp"

QT_BEGIN_NAMESPACE
class QPushButton;
QT_END_NAMESPACE

// Left navigation rail: app logo, the 14 section rows (Dashboard is the
// only one with a fully built-out view; the rest just change the active
// highlight — see MainWindow's nav wiring), and the bottom voice-status
// circle + mini icon row.
class NavSidebar final : public QWidget {
    Q_OBJECT

public:
    explicit NavSidebar(QWidget* parent = nullptr);

    void setActiveItem(const QString& id);
    // Replaces the badge text next to a nav item (e.g. unread notification
    // count); pass an empty string to clear it.
    void setBadge(const QString& id, const QString& badge);
    // The big circular mic button — MainWindow assigns this to voiceButton_
    // and wires it to the existing startVoiceCapture() slot.
    QPushButton* voiceCircleButton() const { return voiceCircleButton_; }

signals:
    void navItemSelected(const QString& id);
    void newChatRequested();
    void conversationSelected(const QString& group);

private:
    QMap<QString, QPushButton*> navButtons_;
    QMap<QString, QString> navLabels_;
    QMap<QString, codebeat::dashboard::theme::NavIcon> navIcons_;
    QPushButton* voiceCircleButton_{nullptr};
    QString activeItem_{"dashboard"};
};
