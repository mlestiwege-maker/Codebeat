#pragma once

#include <QColor>
#include <QIcon>
#include <QString>
#include <QStyle>
#include <QWidget>
#include <QGraphicsDropShadowEffect>

namespace codebeat::dashboard::theme {

// Deep space background
inline const QString kBgApp = "#06090f";
inline const QString kBgPanel = "#0a0f18";
inline const QString kBgPanelAlt = "#0d1420";
inline const QString kBgCard = "#111826";
inline const QString kBgInset = "#151d2b";
inline const QString kBorder = "#1e2a3a";
inline const QString kBorderAccent = "#2a3d55";
inline const QString kTextPrimary = "#e8f0f8";
inline const QString kTextSecondary = "#8aa0b4";
inline const QString kTextMuted = "#5a6b7c";
inline const QString kAccentCyan = "#00e5ff";
inline const QString kAccentPurple = "#a78bfa";
inline const QString kAccentGreen = "#34d399";
inline const QString kAccentPink = "#f472b6";
inline const QString kAccentOrange = "#fbbf24";
inline const QString kAccentBlue = "#60a5fa";

// Card frame — clean, no glow
QString cardFrame(const QColor& borderColor = QColor(kBorder), int radius = 14);
// Panel frame for larger containers
QString panelFrame(const QColor& borderColor = QColor(kBorder), int radius = 16);
// Subtle neon accent border
QString neonAccentFrame(const QColor& neonColor, int radius = 14);
// Neon glow shadow
QString neonGlow(const QColor& color, int intensity = 12, int blur = 10);
// Card frame with neon-colored glowing border
QString neonCardFrame(const QColor& neonColor, int radius = 14);
// Applies a real (Qt-supported) neon glow via QGraphicsDropShadowEffect.
void applyNeonGlow(QWidget* widget, const QColor& color, int blur = 16, int xOffset = 0, int yOffset = 0);
// Section title
QString panelTitleLabel();
// Link label
QString panelLinkLabel(const QString& color = kAccentCyan);
// Pill badge
QString pillLabel(const QString& fg, const QString& bg, const QString& border);
// Muted caption
QString mutedLabel();
// Nav button
QString navButtonStyle(bool active);
// Themed icon
QIcon themedIcon(const QString& themeName, QStyle::StandardPixmap fallback);

// Navigation glyphs, drawn in-app instead of taken from the desktop icon
// theme. The system themes are not guaranteed to contain these names (and
// several of them render a plain document), which is how the AI Home row
// ended up showing a file glyph instead of a house.
enum class NavIcon {
    Home,
    Chat,
    Terminal,
    Folder,
    Monitor,
    Workflows,
    Plugin,
    Models,
    Automation,
    Security,
    Memory,
    Logs,
    Notification,
    Settings,
    Mic,
    Code,
    Globe,
    Book,
    FileOpen,
    Task,
};

// Draws a crisp outline glyph in the given colour.
QIcon navIcon(NavIcon kind, const QColor& color = QColor(kTextSecondary), int size = 18);

}  // namespace codebeat::dashboard::theme