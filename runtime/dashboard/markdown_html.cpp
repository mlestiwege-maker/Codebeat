#include "runtime/dashboard/markdown_html.hpp"

#include <QRegularExpression>
#include <QStringList>

namespace codebeat::dashboard::markdown {

namespace {

QString escapeHtml(const QString& s) {
    QString out = s;
    out.replace(QLatin1Char('&'), QStringLiteral("&amp;"));
    out.replace(QLatin1Char('<'), QStringLiteral("&lt;"));
    out.replace(QLatin1Char('>'), QStringLiteral("&gt;"));
    return out;
}

// Inline formatting on already-escaped text. Code spans are lifted out
// first so their contents are never mistaken for bold/italic markup.
QString inlineFormat(const QString& escaped) {
    QStringList codeSpans;
    QString work = escaped;
    {
        static const QRegularExpression codeRx(QStringLiteral("`([^`]+)`"));
        int guard = 0;
        while (true) {
            const auto m = codeRx.match(work);
            if (!m.hasMatch() || ++guard > 200) {
                break;
            }
            const QString token = QStringLiteral("\x01%1\x02").arg(codeSpans.size());
            codeSpans.append(QStringLiteral(
                                 "<span style=\"background-color:#16233a; color:#7dd3fc; "
                                 "font-family:Monospace; padding:0 4px;\">%1</span>")
                                 .arg(m.captured(1)));
            work.replace(m.capturedStart(), m.capturedLength(), token);
        }
    }

    static const QRegularExpression linkRx(QStringLiteral("\\[([^\\]]+)\\]\\(([^)\\s]+)\\)"));
    work.replace(linkRx, QStringLiteral("<a href=\"\\2\" style=\"color:#38bdf8;\">\\1</a>"));

    static const QRegularExpression boldRx(QStringLiteral("\\*\\*([^*]+)\\*\\*"));
    work.replace(boldRx, QStringLiteral("<b style=\"color:#ffffff;\">\\1</b>"));
    static const QRegularExpression boldRx2(QStringLiteral("__([^_]+)__"));
    work.replace(boldRx2, QStringLiteral("<b style=\"color:#ffffff;\">\\1</b>"));

    static const QRegularExpression italRx(QStringLiteral("\\*([^*]+)\\*"));
    work.replace(italRx, QStringLiteral("<i>\\1</i>"));
    static const QRegularExpression italRx2(QStringLiteral("_([^_]+)_"));
    work.replace(italRx2, QStringLiteral("<i>\\1</i>"));

    for (int i = 0; i < codeSpans.size(); ++i) {
        work.replace(QStringLiteral("\x01%1\x02").arg(i), codeSpans.at(i));
    }
    return work;
}

QString headingHtml(int level, const QString& content) {
    const QString size = level <= 1 ? QStringLiteral("19px") : (level == 2 ? QStringLiteral("17px") : QStringLiteral("15px"));
    const QString color = level <= 2 ? QStringLiteral("#7dd3fc") : QStringLiteral("#c4b5fd");
    return QStringLiteral("<div style=\"font-size:%1; font-weight:700; color:%2; margin-top:10px; margin-bottom:4px;\">%3</div>")
        .arg(size, color, content);
}

}  // namespace

QString toHtml(const QString& markdown) {
    QString normalized = markdown;
    normalized.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    const QStringList lines = normalized.split(QLatin1Char('\n'));

    QStringList out;
    QStringList paraLines;
    int listKind = 0;  // 1 = ul, 2 = ol
    bool inFence = false;
    QStringList fenceLines;

    auto closeList = [&]() {
        if (listKind == 1) {
            out.append(QStringLiteral("</ul>"));
        } else if (listKind == 2) {
            out.append(QStringLiteral("</ol>"));
        }
        listKind = 0;
    };
    auto flushPara = [&]() {
        if (!paraLines.isEmpty()) {
            out.append(QStringLiteral("<div style=\"margin-bottom:6px;\">%1</div>").arg(paraLines.join(QStringLiteral("<br>"))));
            paraLines.clear();
        }
    };
    auto flushFence = [&]() {
        QString body;
        for (const auto& l : fenceLines) {
            body += escapeHtml(l).replace(QLatin1Char(' '), QStringLiteral("&nbsp;")) + QStringLiteral("<br>");
        }
        out.append(QStringLiteral(
                       "<div style=\"background-color:#0b1220; border:1px solid #1e2a3a; border-radius:8px; "
                       "padding:10px 12px; margin:4px 0 8px 0; font-family:Monospace; font-size:12px; color:#a5d6ff;\">%1</div>")
                       .arg(body));
        fenceLines.clear();
    };

    static const QRegularExpression headingRx(QStringLiteral("^(#{1,6})\\s+(.*)$"));
    static const QRegularExpression ulRx(QStringLiteral("^\\s*[-*•]\\s+(.*)$"));
    static const QRegularExpression olRx(QStringLiteral("^\\s*\\d+[.)]\\s+(.*)$"));
    static const QRegularExpression quoteRx(QStringLiteral("^>\\s?(.*)$"));
    static const QRegularExpression hrRx(QStringLiteral("^\\s*(-{3,}|_{3,}|\\*{3,})\\s*$"));

    for (const auto& rawLine : lines) {
        const QString trimmed = rawLine.trimmed();

        if (trimmed.startsWith(QStringLiteral("```"))) {
            if (!inFence) {
                closeList();
                flushPara();
                inFence = true;
                fenceLines.clear();
            } else {
                flushFence();
                inFence = false;
            }
            continue;
        }
        if (inFence) {
            fenceLines.append(rawLine);
            continue;
        }

        if (trimmed.isEmpty()) {
            closeList();
            flushPara();
            continue;
        }

        if (const auto m = headingRx.match(trimmed); m.hasMatch()) {
            closeList();
            flushPara();
            out.append(headingHtml(m.captured(1).size(), inlineFormat(escapeHtml(m.captured(2)))));
            continue;
        }

        if (hrRx.match(trimmed).hasMatch()) {
            closeList();
            flushPara();
            out.append(QStringLiteral("<hr style=\"color:#1e2a3a;\">"));
            continue;
        }

        if (const auto m = quoteRx.match(trimmed); m.hasMatch()) {
            closeList();
            flushPara();
            out.append(QStringLiteral("<div style=\"border-left:3px solid #38bdf8; padding-left:10px; color:#a8c5e0; margin-bottom:6px;\">%1</div>")
                           .arg(inlineFormat(escapeHtml(m.captured(1)))));
            continue;
        }

        if (const auto m = ulRx.match(trimmed); m.hasMatch()) {
            flushPara();
            if (listKind != 1) {
                closeList();
                out.append(QStringLiteral("<ul style=\"margin-top:2px; margin-bottom:6px; margin-left:18px;\">"));
                listKind = 1;
            }
            out.append(QStringLiteral("<li>%1</li>").arg(inlineFormat(escapeHtml(m.captured(1)))));
            continue;
        }

        if (const auto m = olRx.match(trimmed); m.hasMatch()) {
            flushPara();
            if (listKind != 2) {
                closeList();
                out.append(QStringLiteral("<ol style=\"margin-top:2px; margin-bottom:6px; margin-left:18px;\">"));
                listKind = 2;
            }
            out.append(QStringLiteral("<li>%1</li>").arg(inlineFormat(escapeHtml(m.captured(1)))));
            continue;
        }

        closeList();
        paraLines.append(inlineFormat(escapeHtml(trimmed)));
    }

    closeList();
    flushPara();
    if (inFence) {
        flushFence();
    }

    return QStringLiteral("<div style=\"font-family:'Segoe UI'; font-size:13px; color:#d4e6f5; line-height:1.5;\">%1</div>")
        .arg(out.join(QString()));
}

}  // namespace codebeat::dashboard::markdown
