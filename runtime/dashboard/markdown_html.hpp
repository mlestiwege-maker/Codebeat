#pragma once

#include <QString>

namespace codebeat::dashboard::markdown {

// Converts the subset of Markdown the local models emit (headings, bold/
// italic, inline + fenced code, lists, blockquotes, links, rules) into
// the HTML dialect QTextEdit renders, styled to the dashboard theme.
// Input is treated as plain text (always escaped first).
QString toHtml(const QString& markdown);

}  // namespace codebeat::dashboard::markdown
