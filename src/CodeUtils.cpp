#include "CodeUtils.h"

#include <QRegularExpression>
#include <QSet>
#include <QVariantMap>
#include <QVector>

namespace {

const char *kKeyword = "#C586C0";
const char *kDecl = "#569CD6";
const char *kString = "#CE9178";
const char *kComment = "#6A9955";
const char *kNumber = "#B5CEA8";
const char *kAnnotation = "#DCDCAA";
const char *kType = "#4EC9B0";
const char *kAttr = "#9CDCFE";
const char *kPlain = "#D4D4D4";

const QSet<QString> &controlKeywords()
{
    static const QSet<QString> s = QSet<QString>()
        << QStringLiteral("if") << QStringLiteral("else") << QStringLiteral("for") << QStringLiteral("while")
        << QStringLiteral("do") << QStringLiteral("switch") << QStringLiteral("case") << QStringLiteral("default")
        << QStringLiteral("break") << QStringLiteral("continue") << QStringLiteral("return") << QStringLiteral("try")
        << QStringLiteral("catch") << QStringLiteral("finally") << QStringLiteral("throw") << QStringLiteral("throws")
        << QStringLiteral("when") << QStringLiteral("import") << QStringLiteral("package") << QStringLiteral("new")
        << QStringLiteral("in") << QStringLiteral("is") << QStringLiteral("as");
    return s;
}

const QSet<QString> &declKeywords()
{
    static const QSet<QString> s = QSet<QString>()
        << QStringLiteral("public") << QStringLiteral("private") << QStringLiteral("protected") << QStringLiteral("static")
        << QStringLiteral("final") << QStringLiteral("abstract") << QStringLiteral("class") << QStringLiteral("interface")
        << QStringLiteral("enum") << QStringLiteral("extends") << QStringLiteral("implements") << QStringLiteral("void")
        << QStringLiteral("int") << QStringLiteral("long") << QStringLiteral("short") << QStringLiteral("byte")
        << QStringLiteral("char") << QStringLiteral("boolean") << QStringLiteral("float") << QStringLiteral("double")
        << QStringLiteral("true") << QStringLiteral("false") << QStringLiteral("null") << QStringLiteral("this")
        << QStringLiteral("super") << QStringLiteral("synchronized") << QStringLiteral("volatile") << QStringLiteral("transient")
        << QStringLiteral("native") << QStringLiteral("fun") << QStringLiteral("val") << QStringLiteral("var")
        << QStringLiteral("object") << QStringLiteral("companion") << QStringLiteral("data") << QStringLiteral("sealed")
        << QStringLiteral("override") << QStringLiteral("open") << QStringLiteral("internal") << QStringLiteral("lateinit")
        << QStringLiteral("suspend") << QStringLiteral("const") << QStringLiteral("inline") << QStringLiteral("init")
        << QStringLiteral("let") << QStringLiteral("function") << QStringLiteral("instanceof");
    return s;
}

QString span(const QString &text, const char *color)
{
    return QStringLiteral("<font color=\"%1\">%2</font>").arg(QLatin1String(color), CodeUtils::htmlEscape(text, true));
}

QString highlightCLike(const QString &line, bool *inBlock)
{
    QString out;
    int i = 0;
    const int n = line.size();
    bool block = inBlock ? *inBlock : false;
    while (i < n) {
        if (block) {
            const int end = line.indexOf(QLatin1String("*/"), i);
            const int stop = end < 0 ? n : end + 2;
            out += span(line.mid(i, stop - i), kComment);
            i = stop;
            if (end >= 0)
                block = false;
            continue;
        }
        const QChar c = line.at(i);
        if (c == QLatin1Char('/') && i + 1 < n && line.at(i + 1) == QLatin1Char('/')) {
            out += span(line.mid(i), kComment);
            break;
        }
        if (c == QLatin1Char('/') && i + 1 < n && line.at(i + 1) == QLatin1Char('*')) {
            block = true;
            continue;
        }
        if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
            int j = i + 1;
            while (j < n && line.at(j) != c) {
                if (line.at(j) == QLatin1Char('\\'))
                    ++j;
                ++j;
            }
            j = qMin(n, j + 1);
            out += span(line.mid(i, j - i), kString);
            i = j;
            continue;
        }
        if (c == QLatin1Char('@') && i + 1 < n && line.at(i + 1).isLetter()) {
            int j = i + 1;
            while (j < n && (line.at(j).isLetterOrNumber() || line.at(j) == QLatin1Char('_') || line.at(j) == QLatin1Char('.')))
                ++j;
            out += span(line.mid(i, j - i), kAnnotation);
            i = j;
            continue;
        }
        if (c.isDigit()) {
            int j = i;
            while (j < n && (line.at(j).isLetterOrNumber() || line.at(j) == QLatin1Char('.') || line.at(j) == QLatin1Char('_')))
                ++j;
            out += span(line.mid(i, j - i), kNumber);
            i = j;
            continue;
        }
        if (c.isLetter() || c == QLatin1Char('_') || c == QLatin1Char('$')) {
            int j = i;
            while (j < n && (line.at(j).isLetterOrNumber() || line.at(j) == QLatin1Char('_') || line.at(j) == QLatin1Char('$')))
                ++j;
            const QString word = line.mid(i, j - i);
            if (controlKeywords().contains(word))
                out += span(word, kKeyword);
            else if (declKeywords().contains(word))
                out += span(word, kDecl);
            else if (word.at(0).isUpper())
                out += span(word, kType);
            else
                out += span(word, kPlain);
            i = j;
            continue;
        }
        out += span(QString(c), kPlain);
        ++i;
    }
    if (inBlock)
        *inBlock = block;
    return out;
}

QString highlightXml(const QString &line, bool *inBlock)
{
    QString out;
    int i = 0;
    const int n = line.size();
    bool block = inBlock ? *inBlock : false;
    while (i < n) {
        if (block) {
            const int end = line.indexOf(QLatin1String("-->"), i);
            const int stop = end < 0 ? n : end + 3;
            out += span(line.mid(i, stop - i), kComment);
            i = stop;
            if (end >= 0)
                block = false;
            continue;
        }
        if (line.midRef(i, 4) == QLatin1String("<!--")) {
            block = true;
            continue;
        }
        const QChar c = line.at(i);
        if (c == QLatin1Char('<')) {
            int j = i + 1;
            while (j < n && (line.at(j) == QLatin1Char('/') || line.at(j) == QLatin1Char('?') || line.at(j) == QLatin1Char('!')))
                ++j;
            while (j < n && !line.at(j).isSpace() && line.at(j) != QLatin1Char('>') && line.at(j) != QLatin1Char('/'))
                ++j;
            out += span(line.mid(i, j - i), kDecl);
            i = j;
            continue;
        }
        if (c == QLatin1Char('"')) {
            int j = line.indexOf(QLatin1Char('"'), i + 1);
            j = j < 0 ? n : j + 1;
            out += span(line.mid(i, j - i), kString);
            i = j;
            continue;
        }
        if (c.isLetter()) {
            int j = i;
            while (j < n && (line.at(j).isLetterOrNumber() || line.at(j) == QLatin1Char(':') || line.at(j) == QLatin1Char('_')
                             || line.at(j) == QLatin1Char('-') || line.at(j) == QLatin1Char('.')))
                ++j;
            const bool isAttr = j < n && line.at(j) == QLatin1Char('=');
            out += span(line.mid(i, j - i), isAttr ? kAttr : kPlain);
            i = j;
            continue;
        }
        out += span(QString(c), c == QLatin1Char('>') || c == QLatin1Char('/') ? kDecl : kPlain);
        ++i;
    }
    if (inBlock)
        *inBlock = block;
    return out;
}

} // namespace

QString CodeUtils::htmlEscape(const QString &s, bool preserveSpaces)
{
    QString out;
    out.reserve(s.size() + 16);
    for (int i = 0; i < s.size(); ++i) {
        const QChar c = s.at(i);
        switch (c.unicode()) {
        case '&': out += QLatin1String("&amp;"); break;
        case '<': out += QLatin1String("&lt;"); break;
        case '>': out += QLatin1String("&gt;"); break;
        case '"': out += QLatin1String("&quot;"); break;
        case ' ': out += preserveSpaces ? QLatin1String("&nbsp;") : QLatin1String(" "); break;
        case '\t': out += preserveSpaces ? QLatin1String("&nbsp;&nbsp;&nbsp;&nbsp;") : QLatin1String("    "); break;
        default: out += c;
        }
    }
    return out;
}

QString CodeUtils::highlightLine(const QString &line, const QString &language, bool *inBlockComment)
{
    QString l = line;
    if (l.size() > 1000)
        l = l.left(1000) + QStringLiteral(" …");
    if (language == QLatin1String("xml") || language == QLatin1String("html"))
        return highlightXml(l, inBlockComment);
    if (language == QLatin1String("java") || language == QLatin1String("kotlin")
        || language == QLatin1String("gradle") || language == QLatin1String("js") || language == QLatin1String("c"))
        return highlightCLike(l, inBlockComment);
    return span(l, kPlain);
}

QVariantList CodeUtils::diffLines(const QStringList &a, const QStringList &b)
{
    QVariantList out;
    const int n = a.size(), m = b.size();
    // Guard against pathological sizes: fall back to "replace all".
    if (qint64(n) * qint64(m) > 4000000) {
        for (int i = 0; i < n; ++i) {
            QVariantMap e; e[QStringLiteral("type")] = QStringLiteral("-"); e[QStringLiteral("text")] = a.at(i);
            e[QStringLiteral("oldLine")] = i + 1; e[QStringLiteral("newLine")] = 0; out << e;
        }
        for (int j = 0; j < m; ++j) {
            QVariantMap e; e[QStringLiteral("type")] = QStringLiteral("+"); e[QStringLiteral("text")] = b.at(j);
            e[QStringLiteral("oldLine")] = 0; e[QStringLiteral("newLine")] = j + 1; out << e;
        }
        return out;
    }
    QVector<QVector<int> > lcs(n + 1, QVector<int>(m + 1, 0));
    for (int i = n - 1; i >= 0; --i)
        for (int j = m - 1; j >= 0; --j)
            lcs[i][j] = a.at(i).trimmed() == b.at(j).trimmed() ? lcs[i + 1][j + 1] + 1
                                                               : qMax(lcs[i + 1][j], lcs[i][j + 1]);
    int i = 0, j = 0;
    while (i < n || j < m) {
        QVariantMap e;
        if (i < n && j < m && a.at(i).trimmed() == b.at(j).trimmed()) {
            e[QStringLiteral("type")] = QStringLiteral(" ");
            e[QStringLiteral("text")] = b.at(j);
            e[QStringLiteral("oldLine")] = i + 1;
            e[QStringLiteral("newLine")] = j + 1;
            ++i; ++j;
        } else if (j < m && (i >= n || lcs[i][j + 1] > lcs[i + 1][j])) {
            e[QStringLiteral("type")] = QStringLiteral("+");
            e[QStringLiteral("text")] = b.at(j);
            e[QStringLiteral("oldLine")] = 0;
            e[QStringLiteral("newLine")] = j + 1;
            ++j;
        } else {
            e[QStringLiteral("type")] = QStringLiteral("-");
            e[QStringLiteral("text")] = a.at(i);
            e[QStringLiteral("oldLine")] = i + 1;
            e[QStringLiteral("newLine")] = 0;
            ++i;
        }
        out << e;
    }
    return out;
}

QString CodeUtils::extractCodeBlock(const QString &markdown)
{
    static const QRegularExpression re(QStringLiteral("```[A-Za-z0-9_+-]*[ \\t]*\\r?\\n(.*?)```"),
                                       QRegularExpression::DotMatchesEverythingOption);
    const QRegularExpressionMatch m = re.match(markdown);
    if (m.hasMatch())
        return m.captured(1).trimmed().isEmpty() ? QString() : m.captured(1);
    // Unterminated block while streaming
    const int start = markdown.indexOf(QLatin1String("```"));
    if (start >= 0) {
        const int nl = markdown.indexOf(QLatin1Char('\n'), start);
        if (nl > 0)
            return markdown.mid(nl + 1);
    }
    return QString();
}

QString CodeUtils::indentOf(const QString &line)
{
    int i = 0;
    while (i < line.size() && line.at(i).isSpace())
        ++i;
    return line.left(i);
}
