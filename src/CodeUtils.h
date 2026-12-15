#ifndef CODEUTILS_H
#define CODEUTILS_H

#include <QString>
#include <QStringList>
#include <QVariantList>

namespace CodeUtils {

// Returns Qt "StyledText" markup (dark editor palette) for one line of code.
QString highlightLine(const QString &line, const QString &language, bool *inBlockComment = 0);

QString htmlEscape(const QString &s, bool preserveSpaces);

// Line based diff (LCS). Each item: { type: " " | "-" | "+", text, oldLine, newLine }.
QVariantList diffLines(const QStringList &before, const QStringList &after);

// Extracts the first fenced code block (```lang ... ```) from a model answer.
QString extractCodeBlock(const QString &markdown);

// Leading whitespace of a line.
QString indentOf(const QString &line);

} // namespace CodeUtils

#endif // CODEUTILS_H
