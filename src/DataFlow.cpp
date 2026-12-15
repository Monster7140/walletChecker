#include "DataFlow.h"

#include <algorithm>

namespace {

const int kMaxTrace = 220;

QString shorten(QString s, int max = 60)
{
    s = s.simplified();
    if (s.size() > max)
        s = s.left(max - 1) + QChar(0x2026);
    return s;
}

QString clip(const QString &trace)
{
    if (trace.size() <= kMaxTrace)
        return trace;
    return QChar(0x2026) + trace.right(kMaxTrace - 1);
}

bool isIdentStart(QChar c) { return c.isLetter() || c == QLatin1Char('_'); }
bool isIdentChar(QChar c) { return c.isLetterOrNumber() || c == QLatin1Char('_'); }

const QSet<QString> &keywords()
{
    static const QSet<QString> k = QSet<QString>()
        << QStringLiteral("if") << QStringLiteral("for") << QStringLiteral("while") << QStringLiteral("switch")
        << QStringLiteral("catch") << QStringLiteral("synchronized") << QStringLiteral("try") << QStringLiteral("else")
        << QStringLiteral("do") << QStringLiteral("return") << QStringLiteral("new") << QStringLiteral("when")
        << QStringLiteral("throw") << QStringLiteral("case") << QStringLiteral("break") << QStringLiteral("continue")
        << QStringLiteral("package") << QStringLiteral("import") << QStringLiteral("finally") << QStringLiteral("assert")
        << QStringLiteral("true") << QStringLiteral("false") << QStringLiteral("null") << QStringLiteral("this")
        << QStringLiteral("super") << QStringLiteral("instanceof") << QStringLiteral("is") << QStringLiteral("in")
        << QStringLiteral("as") << QStringLiteral("val") << QStringLiteral("var") << QStringLiteral("fun")
        << QStringLiteral("class") << QStringLiteral("object") << QStringLiteral("interface");
    return k;
}

// Splits "a, f(b, c), d" at top-level commas; returns [begin, end) ranges relative to text.
QVector<QPair<int, int> > splitTopLevel(const QString &text, int begin, int end, QChar sep)
{
    QVector<QPair<int, int> > out;
    int depth = 0;
    int start = begin;
    for (int i = begin; i < end; ++i) {
        const QChar c = text.at(i);
        if (c == QLatin1Char('(') || c == QLatin1Char('[') || c == QLatin1Char('{') || c == QLatin1Char('<'))
            ++depth;
        else if (c == QLatin1Char(')') || c == QLatin1Char(']') || c == QLatin1Char('}') || c == QLatin1Char('>'))
            depth = qMax(0, depth - 1);
        else if (c == sep && depth == 0) {
            out.append(qMakePair(start, i));
            start = i + 1;
        }
    }
    if (end > start || !out.isEmpty())
        out.append(qMakePair(start, end));
    return out;
}

QStringList camelWords(const QString &name)
{
    QStringList words;
    QString cur;
    for (int i = 0; i < name.size(); ++i) {
        const QChar c = name.at(i);
        if (c == QLatin1Char('_') || c.isDigit()) {
            if (!cur.isEmpty())
                words << cur.toLower();
            cur.clear();
            continue;
        }
        if (c.isUpper() && !cur.isEmpty() && (cur.at(cur.size() - 1).isLower()
                                              || (i + 1 < name.size() && name.at(i + 1).isLower()))) {
            words << cur.toLower();
            cur.clear();
        }
        cur += c;
    }
    if (!cur.isEmpty())
        words << cur.toLower();
    return words;
}

} // namespace

int FlowConfig::kindIndex(const QString &name) const
{
    for (int i = 0; i < kinds.size(); ++i) {
        if (kinds.at(i).name == name)
            return i;
    }
    return -1;
}

DataFlowModel::DataFlowModel(const FlowConfig &config, const QString &content, bool kotlin,
                             const ExternalTaints *external)
    : m_cfg(config), m_kotlin(kotlin), m_external(external)
{
    sanitize(content);
    m_lineStarts.append(0);
    for (int i = 0; i < m_code.size(); ++i) {
        if (m_code.at(i) == QLatin1Char('\n'))
            m_lineStarts.append(i + 1);
    }
    split();
    collect();
    propagate();
}

int DataFlowModel::lineOf(int offset) const
{
    QVector<int>::const_iterator it = std::upper_bound(m_lineStarts.constBegin(), m_lineStarts.constEnd(), offset);
    return int(it - m_lineStarts.constBegin());
}

// Produces m_code (comments blanked) and m_bare (strings blanked too). Both keep the exact
// length and line structure of the source so offsets map 1:1.
void DataFlowModel::sanitize(const QString &src)
{
    m_code = src;
    m_bare = src;
    enum State { Code, LineComment, BlockComment, Str, TripleStr, Chr };
    State st = Code;
    int templateDepth = 0; // inside ${ ... } of a Kotlin string
    const int n = src.size();
    for (int i = 0; i < n; ++i) {
        const QChar c = src.at(i);
        const QChar next = i + 1 < n ? src.at(i + 1) : QChar();
        switch (st) {
        case Code:
            if (c == QLatin1Char('/') && next == QLatin1Char('/')) {
                st = LineComment;
                m_code[i] = m_bare[i] = QLatin1Char(' ');
            } else if (c == QLatin1Char('/') && next == QLatin1Char('*')) {
                st = BlockComment;
                m_code[i] = m_bare[i] = QLatin1Char(' ');
            } else if (c == QLatin1Char('"')) {
                if (next == QLatin1Char('"') && i + 2 < n && src.at(i + 2) == QLatin1Char('"')) {
                    st = TripleStr;
                    i += 2;
                } else {
                    st = Str;
                }
            } else if (c == QLatin1Char('\'')) {
                st = Chr;
            } else if (templateDepth > 0 && c == QLatin1Char('}')) {
                // end of ${...}: back into the enclosing string
                --templateDepth;
                st = Str;
            }
            break;
        case LineComment:
            if (c == QLatin1Char('\n'))
                st = Code;
            else
                m_code[i] = m_bare[i] = QLatin1Char(' ');
            break;
        case BlockComment:
            if (c == QLatin1Char('*') && next == QLatin1Char('/')) {
                m_code[i] = m_bare[i] = QLatin1Char(' ');
                m_code[i + 1] = m_bare[i + 1] = QLatin1Char(' ');
                ++i;
                st = Code;
            } else if (c != QLatin1Char('\n')) {
                m_code[i] = m_bare[i] = QLatin1Char(' ');
            }
            break;
        case Str:
        case TripleStr:
            if (st == Str && c == QLatin1Char('\\')) {
                m_bare[i] = QLatin1Char(' ');
                if (i + 1 < n && src.at(i + 1) != QLatin1Char('\n'))
                    m_bare[++i] = QLatin1Char(' ');
            } else if (st == Str && c == QLatin1Char('"')) {
                st = Code;
            } else if (st == TripleStr && c == QLatin1Char('"') && next == QLatin1Char('"')
                       && i + 2 < n && src.at(i + 2) == QLatin1Char('"')) {
                i += 2;
                st = Code;
            } else if (m_kotlin && c == QLatin1Char('$') && next == QLatin1Char('{')) {
                // keep template code visible: "${user.pin}"
                ++templateDepth;
                ++i;
                st = Code;
            } else if (m_kotlin && c == QLatin1Char('$') && isIdentStart(next)) {
                ++i;
                while (i < n && isIdentChar(src.at(i)))
                    ++i;
                --i;
            } else if (c == QLatin1Char('\n')) {
                if (st == Str)
                    st = Code; // unterminated: recover
            } else {
                m_bare[i] = QLatin1Char(' ');
            }
            break;
        case Chr:
            if (c == QLatin1Char('\\')) {
                m_bare[i] = QLatin1Char(' ');
                if (i + 1 < n)
                    m_bare[++i] = QLatin1Char(' ');
            } else if (c == QLatin1Char('\'') || c == QLatin1Char('\n')) {
                st = Code;
            } else {
                m_bare[i] = QLatin1Char(' ');
            }
            break;
        }
    }
}

void DataFlowModel::split()
{
    static const QRegularExpression javaMethod(QStringLiteral(
        "^(?:@[\\w.]+(?:\\s*\\([^)]*\\))?\\s*)*"
        "(?:(?:public|private|protected|static|final|synchronized|abstract|native|default|strictfp)\\s+)*"
        "(?:<[^>]*>\\s*)?(?:[\\w.]+(?:\\s*<[^{}]*?>)?(?:\\s*\\[\\s*\\])*\\s+)?"
        "(\\w+)\\s*\\(([^()]*(?:\\([^()]*\\)[^()]*)*)\\)\\s*(?:throws\\s+[\\w.,\\s]+)?$"),
        QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression kotlinFun(QStringLiteral(
        "(?:^|\\s)fun\\s+(?:<[^>]*>\\s*)?(?:[\\w.]+\\.)?(\\w+)\\s*\\((.*)\\)(?:\\s*:\\s*[^=]+)?$"),
        QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression classHeader(QStringLiteral(
        "(?:^|\\s)(?:class|interface|object|enum)\\b|\\bnew\\s+[\\w.]+(?:<[^>]*>)?\\s*\\([^)]*\\)\\s*$|^companion\\b"));
    static const QRegularExpression firstWord(QStringLiteral("^\\s*(\\w+)"));
    static const QRegularExpression javaParamAnn(QStringLiteral("@[\\w.]+(?:\\s*\\([^)]*\\))?"));

    struct Frame { char type; int method; };   // type: 'c' class, 'm' method, 'b' block
    QVector<Frame> frames;
    QVector<char> braces;                     // 'e' expression brace, 'b' block brace
    int depth = 0;
    int start = 0;
    const int n = m_bare.size();

    m_locals.clear();
    auto currentMethod = [&frames]() -> int {
        for (int i = frames.size() - 1; i >= 0; --i) {
            if (frames.at(i).type == 'm')
                return frames.at(i).method;
            if (frames.at(i).type == 'c')
                return -1;
        }
        return -1;
    };
    auto enclosingMethod = [&frames]() -> int {
        for (int i = frames.size() - 1; i >= 0; --i) {
            if (frames.at(i).type == 'm')
                return frames.at(i).method;
        }
        return -1;
    };
    auto emitStmt = [&](int b, int e) {
        while (b < e && m_bare.at(b).isSpace())
            ++b;
        while (e > b && m_bare.at(e - 1).isSpace())
            --e;
        if (e <= b)
            return;
        Stmt s;
        s.begin = b;
        s.end = e;
        s.line = lineOf(b);
        s.method = currentMethod();
        m_stmts.append(s);
    };
    auto prevNonSpace = [&](int i) -> int {
        --i;
        while (i >= 0 && m_bare.at(i).isSpace())
            --i;
        return i;
    };

    for (int i = 0; i < n; ++i) {
        const QChar c = m_bare.at(i);
        if (c == QLatin1Char('(') || c == QLatin1Char('[')) {
            ++depth;
        } else if (c == QLatin1Char(')') || c == QLatin1Char(']')) {
            depth = qMax(0, depth - 1);
        } else if (c == QLatin1Char('{')) {
            bool expr = depth > 0;
            if (!expr) {
                const int p = prevNonSpace(i);
                if (p >= 0) {
                    const QChar pc = m_bare.at(p);
                    expr = pc == QLatin1Char('=') || pc == QLatin1Char(',') || pc == QLatin1Char('[')
                           || pc == QLatin1Char('(') || pc == QLatin1Char(']')
                           || (pc == QLatin1Char('{') && !braces.isEmpty() && braces.last() == 'e');
                    // "->" ends a lambda header: the brace is a block of statements
                    if (pc == QLatin1Char('>') && p > 0 && m_bare.at(p - 1) == QLatin1Char('-'))
                        expr = false;
                }
            }
            if (expr) {
                ++depth;
                braces.append('e');
                continue;
            }
            // block brace: the text before it is a header
            int hb = start, he = i;
            while (hb < he && m_bare.at(hb).isSpace())
                ++hb;
            while (he > hb && m_bare.at(he - 1).isSpace())
                --he;
            const QString header = m_bare.mid(hb, he - hb);
            Frame f;
            f.type = 'b';
            f.method = -1;
            const QRegularExpressionMatch fw = firstWord.match(header);
            const QString w = fw.hasMatch() ? fw.captured(1) : QString();
            QRegularExpressionMatch mm;
            bool isMethod = false;
            if (!keywords().contains(w) || w == QLatin1String("fun")) {
                mm = m_kotlin ? kotlinFun.match(header) : javaMethod.match(header);
                if (!mm.hasMatch() && m_kotlin)
                    mm = javaMethod.match(header);
                isMethod = mm.hasMatch() && !keywords().contains(mm.captured(1));
            }
            if (isMethod) {
                Method m;
                m.name = mm.captured(1);
                m.parent = enclosingMethod();
                m.header = m_code.mid(hb, he - hb);
                const QString params = mm.captured(2);
                const QVector<QPair<int, int> > parts = splitTopLevel(params, 0, params.size(), QLatin1Char(','));
                for (int p = 0; p < parts.size(); ++p) {
                    QString t = params.mid(parts.at(p).first, parts.at(p).second - parts.at(p).first);
                    t.remove(javaParamAnn);
                    t = t.trimmed();
                    if (t.isEmpty())
                        continue;
                    QString name, type;
                    const int colon = t.indexOf(QLatin1Char(':'));
                    if (colon > 0 && (m_kotlin || !t.contains(QLatin1Char(' ')))) {
                        name = t.left(colon).trimmed();
                        name.remove(QRegularExpression(QStringLiteral("^(?:(?:val|var|vararg|private|override|noinline|crossinline)\\s+)+")));
                        type = t.mid(colon + 1);
                        const int eq = type.indexOf(QLatin1Char('='));
                        if (eq >= 0)
                            type = type.left(eq);
                        type = type.trimmed();
                        type.remove(QLatin1Char('?'));
                    } else {
                        t.remove(QRegularExpression(QStringLiteral("\\bfinal\\s+")));
                        const int sp = t.lastIndexOf(QRegularExpression(QStringLiteral("[\\s.]")));
                        if (sp < 0)
                            continue;
                        name = t.mid(sp + 1).trimmed();
                        type = t.left(sp).trimmed();
                        if (type.endsWith(QLatin1String("..")))
                            type.chop(2);
                    }
                    if (!name.isEmpty() && isIdentStart(name.at(0))) {
                        m.params << name;
                        m.types << type;
                    }
                }
                m_methods.append(m);
                QSet<QString> ps;
                for (int pi = 0; pi < m.params.size(); ++pi)
                    ps.insert(m.params.at(pi));
                m_locals.append(ps);
                f.type = 'm';
                f.method = m_methods.size() - 1;
            } else if (classHeader.match(header).hasMatch() && w != QLatin1String("if")) {
                f.type = 'c';
            } else if (w == QLatin1String("init") || w == QLatin1String("static") || header.isEmpty()) {
                // initializer blocks behave like methods without parameters
                f.type = currentMethod() >= 0 ? 'b' : 'm';
                if (f.type == 'm') {
                    Method m;
                    m.name = w;
                    m.parent = enclosingMethod();
                    m_methods.append(m);
                    m_locals.append(QSet<QString>());
                    f.method = m_methods.size() - 1;
                }
            }
            if (!isMethod && f.type != 'c')
                emitStmt(start, i); // e.g. "if (x)" or "for (String s : list)" headers carry code
            frames.append(f);
            braces.append('b');
            start = i + 1;
        } else if (c == QLatin1Char('}')) {
            if (!braces.isEmpty() && braces.last() == 'e') {
                braces.removeLast();
                depth = qMax(0, depth - 1);
                continue;
            }
            emitStmt(start, i);
            if (!braces.isEmpty())
                braces.removeLast();
            if (!frames.isEmpty())
                frames.removeLast();
            start = i + 1;
            depth = 0;
        } else if (c == QLatin1Char(';') && depth == 0) {
            emitStmt(start, i);
            start = i + 1;
        } else if (c == QLatin1Char('\n') && depth == 0 && m_kotlin) {
            const int p = prevNonSpace(i);
            int q = i + 1;
            while (q < n && m_bare.at(q).isSpace())
                ++q;
            bool cont = false;
            if (p >= start && p >= 0) {
                const QChar pc = m_bare.at(p);
                cont = QStringLiteral("=+-*/,.(&|?:<>!").contains(pc);
                if (pc == QLatin1Char('>') && p > 0 && m_bare.at(p - 1) == QLatin1Char('-'))
                    cont = false; // lambda arrow at end of line: body follows
            }
            if (!cont && q < n) {
                const QChar qc = m_bare.at(q);
                cont = qc == QLatin1Char('.') || qc == QLatin1Char('?') || qc == QLatin1Char(':')
                       || qc == QLatin1Char('&') || qc == QLatin1Char('|') || qc == QLatin1Char('+')
                       || qc == QLatin1Char('*') || qc == QLatin1Char('/')
                       || (qc == QLatin1Char('=') && q + 1 < n && m_bare.at(q + 1) != QLatin1Char('='));
            }
            if (!cont) {
                emitStmt(start, i);
                start = i + 1;
            }
        }
    }
    emitStmt(start, n);
}

QString DataFlowModel::keyFor(const QString &name, int method) const
{
    int m = method;
    while (m >= 0 && m < m_methods.size()) {
        if (m_locals.at(m).contains(name))
            return QString::number(m) + QLatin1Char(':') + name;
        m = m_methods.at(m).parent;
    }
    return QStringLiteral("f:") + name;
}

QString DataFlowModel::nameOfKey(const QString &key) const
{
    const int c = key.indexOf(QLatin1Char(':'));
    return c >= 0 ? key.mid(c + 1) : key;
}

void DataFlowModel::addDef(const QString &key, int stmt, int begin, int end, int method, bool receiver)
{
    Def d;
    d.stmt = stmt;
    d.code = m_code.mid(begin, end - begin);
    d.bare = m_bare.mid(begin, end - begin);
    d.method = method;
    d.receiver = receiver;
    static const QRegularExpression literalOnly(QStringLiteral("^\\s*(?:\"(?:[^\"\\\\]|\\\\.)*\"\\s*\\+?\\s*)+$|^\\s*(?:null|true|false|-?\\d[\\w.]*)\\s*$"));
    d.literalOnly = literalOnly.match(d.code).hasMatch();
    m_defs[key].append(d);
}

void DataFlowModel::collect()
{
    static const QRegularExpression javaDecl(QStringLiteral(
        "^(?:@[\\w.]+(?:\\([^)]*\\))?\\s*)*(?:(?:public|private|protected|static|final|transient|volatile)\\s+)*"
        "([\\w.]+(?:\\s*<[^=;]*?>)?(?:\\s*\\[\\s*\\])*)\\s+(\\w+)\\s*(?:\\[\\s*\\])?\\s*=(?!=)\\s*"),
        QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression javaDeclNoInit(QStringLiteral(
        "^(?:(?:public|private|protected|static|final|transient|volatile)\\s+)*"
        "([\\w.]+(?:\\s*<[^=;]*?>)?(?:\\s*\\[\\s*\\])*)\\s+(\\w+)\\s*$"));
    static const QRegularExpression kotlinDecl(QStringLiteral(
        "^(?:@[\\w.:]+(?:\\([^)]*\\))?\\s*)*(?:(?:private|public|protected|internal|override|lateinit|const|open|final)\\s+)*"
        "(?:val|var)\\s+(\\w+)\\s*(?::\\s*([^=]+?))?\\s*(?:=(?!=)\\s*|$)"),
        QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression plainAssign(QStringLiteral(
        "^(?:this\\.)?(\\w+)\\s*(\\[[^\\]]*\\]\\s*)?(?:\\+=|=(?!=))\\s*"));
    static const QRegularExpression forEach(QStringLiteral(
        "^for\\s*\\(\\s*(?:(?:final\\s+)?[\\w.<>\\[\\]?, ]+\\s+)?(\\w+)\\s*(?::|\\bin\\b)\\s*(.+)\\)$"),
        QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression receiverCall(QStringLiteral(
        "(?<![\\w.])(\\w+)\\s*\\??\\.\\s*(?:put\\w*|add\\w*|append|insert|setData\\w*|setAction|write\\w*|print\\w*|update|set\\w*Extra\\w*)\\s*\\("));
    static const QRegularExpression fill(QStringLiteral(
        "\\.(?:nextBytes|readFully|read|fill|generateSeed)\\s*\\(\\s*(\\w+)\\s*[,)]|System\\.arraycopy\\s*\\([^,]+,[^,]+,\\s*(\\w+)\\s*,"));
    static const QRegularExpression callRe(QStringLiteral("(?<![\\w])(\\w+)\\s*\\("));

    QHash<QString, QVector<int> > methodsByName;
    for (int m = 0; m < m_methods.size(); ++m)
        methodsByName[m_methods.at(m).name].append(m);

    for (int si = 0; si < m_stmts.size(); ++si) {
        const Stmt &s = m_stmts.at(si);
        const QString bare = m_bare.mid(s.begin, s.end - s.begin);
        const QString first = bare.section(QRegularExpression(QStringLiteral("\\W")), 0, 0, QString::SectionSkipEmpty);
        bool handled = false;

        QRegularExpressionMatch m;
        if (m_kotlin && (m = kotlinDecl.match(bare)).hasMatch()) {
            const QString name = m.captured(1);
            if (s.method >= 0)
                m_locals[s.method].insert(name);
            const QString key = keyFor(name, s.method);
            if (m.capturedEnd(0) < bare.size())
                addDef(key, si, s.begin + m.capturedEnd(0), s.end, s.method, false);
            handled = true;
        } else if (!m_kotlin && !keywords().contains(first) && (m = javaDecl.match(bare)).hasMatch()
                   && !keywords().contains(m.captured(1))) {
            const QString name = m.captured(2);
            if (s.method >= 0)
                m_locals[s.method].insert(name);
            addDef(keyFor(name, s.method), si, s.begin + m.capturedEnd(0), s.end, s.method, false);
            handled = true;
        } else if (!m_kotlin && !keywords().contains(first) && (m = javaDeclNoInit.match(bare)).hasMatch()
                   && !keywords().contains(m.captured(1))) {
            if (s.method >= 0)
                m_locals[s.method].insert(m.captured(2));
            handled = true;
        }
        if (!handled && (m = plainAssign.match(bare)).hasMatch() && !keywords().contains(m.captured(1))) {
            const QString key = keyFor(m.captured(1), s.method);
            if (!m.captured(2).isEmpty())
                m_filled.insert(key); // element assignment: arr[i] = ...
            addDef(key, si, s.begin + m.capturedEnd(0), s.end, s.method, !m.captured(2).isEmpty());
            handled = true;
        }
        if (!handled && (m = forEach.match(bare)).hasMatch()) {
            const QString name = m.captured(1);
            if (s.method >= 0)
                m_locals[s.method].insert(name);
            addDef(keyFor(name, s.method), si, s.begin + m.capturedStart(2), s.begin + m.capturedEnd(2), s.method, true);
        }

        // receiver mutation: sb.append(x), intent.putExtra("k", x), values.put("c", x)
        QRegularExpressionMatchIterator rit = receiverCall.globalMatch(bare);
        while (rit.hasNext()) {
            const QRegularExpressionMatch rm = rit.next();
            const int open = s.begin + rm.capturedEnd(0) - 1;
            const QVector<QPair<int, int> > args = callArgs(open, s.end);
            if (args.isEmpty())
                continue;
            addDef(keyFor(rm.captured(1), s.method), si, args.first().first, args.last().second, s.method, true);
        }

        QRegularExpressionMatchIterator fit = fill.globalMatch(bare);
        while (fit.hasNext()) {
            const QRegularExpressionMatch fm = fit.next();
            const QString name = fm.captured(1).isEmpty() ? fm.captured(2) : fm.captured(1);
            m_filled.insert(keyFor(name, s.method));
        }

        // same-file calls bind arguments to parameters
        QRegularExpressionMatchIterator cit = callRe.globalMatch(bare);
        while (cit.hasNext()) {
            const QRegularExpressionMatch cm = cit.next();
            const QVector<int> targets = methodsByName.value(cm.captured(1));
            if (targets.isEmpty())
                continue;
            const int open = s.begin + cm.capturedEnd(0) - 1;
            const QVector<QPair<int, int> > args = callArgs(open, s.end);
            for (int t = 0; t < targets.size(); ++t) {
                const Method &tm = m_methods.at(targets.at(t));
                if (tm.params.size() != args.size() || args.isEmpty())
                    continue;
                // skip the declaration itself
                if (!tm.header.isEmpty() && s.begin <= open && m_code.mid(s.begin, s.end - s.begin) == tm.header)
                    continue;
                for (int a = 0; a < args.size(); ++a)
                    addDef(QString::number(targets.at(t)) + QLatin1Char(':') + tm.params.at(a), si,
                           args.at(a).first, args.at(a).second, s.method, false);
            }
        }
    }
}

QVector<QPair<int, int> > DataFlowModel::callArgs(int openParen, int limit) const
{
    QVector<QPair<int, int> > out;
    if (openParen < 0 || openParen >= m_bare.size() || m_bare.at(openParen) != QLatin1Char('('))
        return out;
    int depth = 0;
    int close = -1;
    const int end = qMin(m_bare.size(), qMax(limit, openParen + 1) + 2000);
    for (int i = openParen; i < end; ++i) {
        const QChar c = m_bare.at(i);
        if (c == QLatin1Char('(') || c == QLatin1Char('[') || c == QLatin1Char('{'))
            ++depth;
        else if (c == QLatin1Char(')') || c == QLatin1Char(']') || c == QLatin1Char('}')) {
            if (--depth == 0) {
                close = i;
                break;
            }
        }
    }
    if (close < 0)
        return out;
    // split on top-level commas (angle brackets are ignored here: they are comparisons in expressions)
    int d = 0;
    int start = openParen + 1;
    for (int i = openParen + 1; i < close; ++i) {
        const QChar c = m_bare.at(i);
        if (c == QLatin1Char('(') || c == QLatin1Char('[') || c == QLatin1Char('{'))
            ++d;
        else if (c == QLatin1Char(')') || c == QLatin1Char(']') || c == QLatin1Char('}'))
            --d;
        else if (c == QLatin1Char(',') && d == 0) {
            out.append(qMakePair(start, i));
            start = i + 1;
        }
    }
    if (!m_bare.mid(start, close - start).trimmed().isEmpty() || !out.isEmpty())
        out.append(qMakePair(start, close));
    return out;
}

bool DataFlowModel::isSensitiveName(const QString &name) const
{
    if (name.size() < 2 || name == name.toUpper())
        return false; // CONSTANT_NAMES hold key names, not secrets
    static const QSet<QString> strong = QSet<QString>()
        << QStringLiteral("password") << QStringLiteral("passwd") << QStringLiteral("passcode")
        << QStringLiteral("pwd") << QStringLiteral("pin") << QStringLiteral("pincode") << QStringLiteral("cvv")
        << QStringLiteral("cvc") << QStringLiteral("otp") << QStringLiteral("secret") << QStringLiteral("ssn")
        << QStringLiteral("iban") << QStringLiteral("mnemonic") << QStringLiteral("seed") << QStringLiteral("passphrase");
    static const QSet<QString> tokenQualifiers = QSet<QString>()
        << QStringLiteral("access") << QStringLiteral("auth") << QStringLiteral("refresh") << QStringLiteral("session")
        << QStringLiteral("bearer") << QStringLiteral("jwt") << QStringLiteral("id") << QStringLiteral("api")
        << QStringLiteral("csrf") << QStringLiteral("card") << QStringLiteral("payment");
    static const QSet<QString> negative = QSet<QString>()
        << QStringLiteral("encrypted") << QStringLiteral("enc") << QStringLiteral("cipher") << QStringLiteral("hash")
        << QStringLiteral("hashed") << QStringLiteral("digest") << QStringLiteral("hmac") << QStringLiteral("salt")
        << QStringLiteral("mask") << QStringLiteral("masked") << QStringLiteral("hint") << QStringLiteral("label")
        << QStringLiteral("field") << QStringLiteral("view") << QStringLiteral("edit") << QStringLiteral("input")
        << QStringLiteral("layout") << QStringLiteral("til") << QStringLiteral("url") << QStringLiteral("uri")
        << QStringLiteral("path") << QStringLiteral("type") << QStringLiteral("length") << QStringLiteral("size")
        << QStringLiteral("count") << QStringLiteral("enabled") << QStringLiteral("visible") << QStringLiteral("required")
        << QStringLiteral("valid") << QStringLiteral("error") << QStringLiteral("dialog") << QStringLiteral("button")
        << QStringLiteral("regex") << QStringLiteral("pattern") << QStringLiteral("header") << QStringLiteral("manager")
        << QStringLiteral("repository") << QStringLiteral("service") << QStringLiteral("provider") << QStringLiteral("store")
        << QStringLiteral("storage") << QStringLiteral("dao") << QStringLiteral("api") << QStringLiteral("client")
        << QStringLiteral("listener") << QStringLiteral("callback") << QStringLiteral("request") << QStringLiteral("response")
        << QStringLiteral("state") << QStringLiteral("screen") << QStringLiteral("fragment") << QStringLiteral("activity")
        << QStringLiteral("adapter") << QStringLiteral("util") << QStringLiteral("utils") << QStringLiteral("helper")
        << QStringLiteral("verified") << QStringLiteral("changed") << QStringLiteral("expired") << QStringLiteral("expiry")
        << QStringLiteral("expires") << QStringLiteral("attempts") << QStringLiteral("retry") << QStringLiteral("policy")
        << QStringLiteral("min") << QStringLiteral("max") << QStringLiteral("timeout") << QStringLiteral("validator")
        << QStringLiteral("formatter") << QStringLiteral("watcher") << QStringLiteral("keyboard") << QStringLiteral("toggle")
        << QStringLiteral("visibility") << QStringLiteral("shown") << QStringLiteral("focus") << QStringLiteral("color")
        << QStringLiteral("icon") << QStringLiteral("image") << QStringLiteral("title") << QStringLiteral("message")
        << QStringLiteral("msg") << QStringLiteral("description") << QStringLiteral("format") << QStringLiteral("is")
        << QStringLiteral("has") << QStringLiteral("should") << QStringLiteral("can") << QStringLiteral("show")
        << QStringLiteral("key") << QStringLiteral("alias") << QStringLiteral("name") << QStringLiteral("pinned")
        << QStringLiteral("pinning") << QStringLiteral("spinner") << QStringLiteral("status") << QStringLiteral("mode")
        << QStringLiteral("strength") << QStringLiteral("confirm") << QStringLiteral("forgot") << QStringLiteral("reset")
        << QStringLiteral("phrase") << QStringLiteral("words") << QStringLiteral("backup") << QStringLiteral("hidden")
        << QStringLiteral("event") << QStringLiteral("action") << QStringLiteral("intent") << QStringLiteral("dto")
        << QStringLiteral("entity") << QStringLiteral("model") << QStringLiteral("binding") << QStringLiteral("text") ;
    const QStringList words = camelWords(name);
    bool hit = false;
    for (int i = 0; i < words.size(); ++i) {
        const QString &w = words.at(i);
        if (negative.contains(w) && !(w == QLatin1String("text") && words.size() == 1))
            return false;
        if (strong.contains(w))
            hit = true;
        else if (w == QLatin1String("token") && i > 0 && tokenQualifiers.contains(words.at(i - 1)))
            // a bare "token" is too often a crypto-currency token object in wallet apps
            hit = true;
        else if (w == QLatin1String("pass") && i == words.size() - 1)
            // pass, newPass, userPass; passThrough or passCount are not secrets
            hit = true;
        else if (w == QLatin1String("card") && i + 1 < words.size()
                 && (words.at(i + 1) == QLatin1String("number") || words.at(i + 1) == QLatin1String("no")
                     || words.at(i + 1) == QLatin1String("num")))
            hit = true;
    }
    // "text" alone is never sensitive; "passwordText" is (the negative list excludes "text"
    // only when it stands for a widget suffix such as passwordTextView, handled by "view")
    if (!hit)
        return false;
    return true;
}

DataFlowModel::Taint DataFlowModel::evalTaint(const QString &code, const QString &bare, int method, int line) const
{
    static const QRegularExpression ident(QStringLiteral("(?<![\\w.])(?:this\\.)?([A-Za-z_]\\w*)(?!\\w)(?!\\s*\\()"));
    Taint t;
    for (int k = 0; k < m_cfg.kinds.size(); ++k) {
        const FlowKind &fk = m_cfg.kinds.at(k);
        if (fk.sources.pattern().isEmpty())
            continue;
        const QRegularExpressionMatch sm = fk.sources.match(code);
        if (sm.hasMatch()) {
            t.kinds |= (1u << k);
            t.trace.insert(k, QStringLiteral("`%1` (line %2)").arg(shorten(sm.captured(0), 48)).arg(line));
        }
    }
    QRegularExpressionMatchIterator it = ident.globalMatch(bare);
    QSet<QString> seen;
    while (it.hasNext()) {
        const QString name = it.next().captured(1);
        if (seen.contains(name) || keywords().contains(name))
            continue;
        seen.insert(name);
        const QString key = keyFor(name, method);
        QHash<QString, Taint>::const_iterator ti = m_taint.constFind(key);
        if (ti == m_taint.constEnd() || ti->kinds == 0)
            continue;
        for (int k = 0; k < m_cfg.kinds.size(); ++k) {
            const quint32 bit = 1u << k;
            if ((ti->kinds & bit) && !(t.kinds & bit)) {
                t.kinds |= bit;
                t.trace.insert(k, ti->trace.value(k));
            }
        }
    }
    for (int k = 0; k < m_cfg.kinds.size(); ++k) {
        const FlowKind &fk = m_cfg.kinds.at(k);
        if ((t.kinds & (1u << k)) && !fk.sanitizers.pattern().isEmpty() && fk.sanitizers.match(code).hasMatch()) {
            t.kinds &= ~(1u << k);
            t.trace.remove(k);
        }
    }
    return t;
}

void DataFlowModel::propagate()
{
    // 1. entry-point parameters (onReceive(Intent), ContentProvider.query(selection), @JavascriptInterface ...)
    const QString whole = m_code;
    for (int p = 0; p < m_cfg.paramSources.size(); ++p) {
        const FlowParamSource &ps = m_cfg.paramSources.at(p);
        const int k = m_cfg.kindIndex(ps.kind);
        if (k < 0)
            continue;
        if (!ps.fileRequires.pattern().isEmpty() && !ps.fileRequires.match(whole).hasMatch())
            continue;
        for (int m = 0; m < m_methods.size(); ++m) {
            const Method &me = m_methods.at(m);
            if (me.header.isEmpty() || !ps.signature.match(me.header).hasMatch())
                continue;
            for (int a = 0; a < me.params.size(); ++a) {
                if (!ps.paramType.pattern().isEmpty() && !ps.paramType.match(me.types.at(a)).hasMatch())
                    continue;
                Taint &t = m_taint[QString::number(m) + QLatin1Char(':') + me.params.at(a)];
                t.kinds |= (1u << k);
                t.trace.insert(k, QStringLiteral("parameter `%1` of %2()").arg(me.params.at(a), me.name));
            }
        }
    }

    // 1b. parameters that receive tainted arguments from other files
    if (m_external && !m_external->isEmpty()) {
        for (int m = 0; m < m_methods.size(); ++m) {
            const Method &me = m_methods.at(m);
            if (me.header.isEmpty())
                continue;
            ExternalTaints::const_iterator ei = m_external->constFind(me.name + QLatin1Char('/') + QString::number(me.params.size()));
            if (ei == m_external->constEnd())
                continue;
            for (int i = 0; i < ei->size(); ++i) {
                const ParamTaint &pt = ei->at(i);
                if (pt.arg < 0 || pt.arg >= me.params.size())
                    continue;
                Taint &t = m_taint[QString::number(m) + QLatin1Char(':') + me.params.at(pt.arg)];
                for (QMap<int, QString>::const_iterator ti = pt.trace.constBegin(); ti != pt.trace.constEnd(); ++ti) {
                    if (t.kinds & (1u << ti.key()))
                        continue;
                    t.kinds |= (1u << ti.key());
                    t.trace.insert(ti.key(), clip(ti.value() + QStringLiteral(" \u2192 parameter `%1` of %2()").arg(me.params.at(pt.arg), me.name)));
                }
            }
        }
    }

    // 2. name-based kinds (a variable called `password` holds a password)
    for (int k = 0; k < m_cfg.kinds.size(); ++k) {
        if (!m_cfg.kinds.at(k).nameBased)
            continue;
        const quint32 bit = 1u << k;
        for (QHash<QString, QVector<Def> >::const_iterator it = m_defs.constBegin(); it != m_defs.constEnd(); ++it) {
            const QString name = nameOfKey(it.key());
            if (!isSensitiveName(name))
                continue;
            bool data = false;
            int line = 0;
            for (int d = 0; d < it->size(); ++d) {
                const FlowKind &fk = m_cfg.kinds.at(k);
                // `val pin = Pin(level, x)` builds an object, it does not hold the secret itself
                static const QRegularExpression ctor(QStringLiteral("^\\s*(?:new\\s+)?(?!String\\b|StringBuilder\\b|CharArray\\b)[A-Z]\\w*\\s*(?:<[^>]*>)?\\s*\\("));
                if (ctor.match(it->at(d).code).hasMatch())
                    continue;
                if (!it->at(d).literalOnly && !it->at(d).receiver
                    && (fk.sanitizers.pattern().isEmpty() || !fk.sanitizers.match(it->at(d).code).hasMatch())) {
                    data = true;
                    line = m_stmts.at(it->at(d).stmt).line;
                    break;
                }
            }
            if (!data)
                continue;
            Taint &t = m_taint[it.key()];
            t.kinds |= bit;
            t.trace.insert(k, QStringLiteral("`%1` (line %2)").arg(name).arg(line));
        }
        for (int m = 0; m < m_methods.size(); ++m) {
            const Method &me = m_methods.at(m);
            for (int a = 0; a < me.params.size(); ++a) {
                const QString ty = me.types.at(a);
                if (!isSensitiveName(me.params.at(a)) || ty.contains(QLatin1String("oolean")))
                    continue;
                Taint &t = m_taint[QString::number(m) + QLatin1Char(':') + me.params.at(a)];
                t.kinds |= bit;
                t.trace.insert(k, QStringLiteral("parameter `%1` of %2()").arg(me.params.at(a), me.name));
            }
        }
    }

    // 3. fixpoint over definitions
    for (int pass = 0; pass < 8; ++pass) {
        bool changed = false;
        for (QHash<QString, QVector<Def> >::const_iterator it = m_defs.constBegin(); it != m_defs.constEnd(); ++it) {
            const QString name = nameOfKey(it.key());
            for (int d = 0; d < it->size(); ++d) {
                const Def &def = it->at(d);
                const int line = m_stmts.at(def.stmt).line;
                const Taint v = evalTaint(def.code, def.bare, def.method, line);
                if (!v.kinds)
                    continue;
                Taint &cur = m_taint[it.key()];
                for (int k = 0; k < m_cfg.kinds.size(); ++k) {
                    const quint32 bit = 1u << k;
                    if (!(v.kinds & bit) || (cur.kinds & bit))
                        continue;
                    if (def.receiver && !m_cfg.kinds.at(k).receiverPropagation)
                        continue;
                    cur.kinds |= bit;
                    cur.trace.insert(k, clip(v.trace.value(k) + QStringLiteral(" → `%1` (line %2)").arg(name).arg(line)));
                    changed = true;
                }
            }
        }
        if (!changed)
            break;
    }
}

bool DataFlowModel::isConstKey(const QString &key, QString *trace, int depth) const
{
    const int state = m_constState.value(key, -1);
    if (state == 1) {
        *trace = m_constTrace.value(key);
        return true;
    }
    if (state == 0 || state == 2 || depth > 12)
        return false;
    if (m_filled.contains(key)) {
        m_constState.insert(key, 2);
        return false;
    }
    const QVector<Def> defs = m_defs.value(key);
    m_constState.insert(key, 0);
    QString firstTrace;
    int count = 0;
    for (int d = 0; d < defs.size(); ++d) {
        const Def &def = defs.at(d);
        if (def.receiver)
            continue;
        // x = x (self binding from a recursive or same-named call) is neutral
        if (def.bare.trimmed() == nameOfKey(key) && keyFor(nameOfKey(key), def.method) == key)
            continue;
        QString t;
        if (!isConstExpr(def.code, def.method, &t, depth + 1)) {
            m_constState.insert(key, 2);
            return false;
        }
        if (firstTrace.isEmpty())
            firstTrace = clip(t + QStringLiteral(" → `%1` (line %2)").arg(nameOfKey(key)).arg(m_stmts.at(def.stmt).line));
        ++count;
    }
    if (count == 0) {
        m_constState.insert(key, 2);
        return false;
    }
    m_constState.insert(key, 1);
    m_constTrace.insert(key, firstTrace);
    *trace = firstTrace;
    return true;
}

bool DataFlowModel::isConstExpr(const QString &codeIn, int method, QString *trace, int depth) const
{
    static const QRegularExpression suffix(QStringLiteral(
        "\\s*\\??\\.\\s*(?:getBytes|toByteArray|toCharArray|trim|encodeToByteArray|toString|decodeHex|hexToByteArray|clone|copyOf)\\s*\\([^()]*(?:\\([^()]*\\))?[^()]*\\)\\s*$"));
    static const QRegularExpression wrap(QStringLiteral(
        "^(?:new\\s+String|String|Base64\\.decode|Base64\\.getDecoder\\(\\)\\.decode|Hex\\.decodeHex|Hex\\.decode|"
        "\\w*[hH]ex\\w*(?:To|2)(?:Byte|Bytes)\\w*|\\w*fromHex\\w*|Arrays\\.copyOf)\\s*\\("));
    static const QRegularExpression strLit(QStringLiteral("^\"(?:[^\"\\\\$]|\\\\.)*\"$"));
    static const QRegularExpression byteInit(QStringLiteral(
        "^(?:new\\s+(?:byte|char|int)\\s*\\[\\s*\\]\\s*)?\\{[\\s\\w,()+\\-'\\\\]*\\}$|^(?:byteArrayOf|charArrayOf|intArrayOf)\\s*\\([\\s\\w,()+\\-.']*\\)$"));
    static const QRegularExpression zeroArray(QStringLiteral(
        "^new\\s+byte\\s*\\[\\s*[\\w.]+\\s*\\]$|^ByteArray\\s*\\(\\s*[\\w.]+\\s*\\)$"));
    static const QRegularExpression embedded(QStringLiteral(
        "^(?:[\\w.]+\\s*\\.\\s*)?(?:getResources\\(\\)\\s*\\.\\s*|resources\\s*\\.\\s*)?getString\\s*\\(\\s*R\\.string\\.\\w+\\s*\\)$|^BuildConfig\\.\\w+$"));
    static const QRegularExpression identOnly(QStringLiteral("^(?:this\\.)?([A-Za-z_]\\w*)$"));

    if (depth > 12)
        return false;
    QString code = codeIn.trimmed();
    for (int guard = 0; guard < 8; ++guard) {
        const QString before = code;
        if (code.startsWith(QLatin1Char('(')) && code.endsWith(QLatin1Char(')'))) {
            code = code.mid(1, code.size() - 2).trimmed();
        }
        const QRegularExpressionMatch sm = suffix.match(code);
        if (sm.hasMatch())
            code = code.left(sm.capturedStart()).trimmed();
        const QRegularExpressionMatch wm = wrap.match(code);
        if (wm.hasMatch() && code.endsWith(QLatin1Char(')'))) {
            const QString inner = code.mid(wm.capturedEnd(), code.size() - wm.capturedEnd() - 1);
            const QVector<QPair<int, int> > parts = splitTopLevel(inner, 0, inner.size(), QLatin1Char(','));
            if (!parts.isEmpty())
                code = inner.mid(parts.first().first, parts.first().second - parts.first().first).trimmed();
        }
        if (code == before)
            break;
    }
    if (code.isEmpty())
        return false;
    if (strLit.match(code).hasMatch()) {
        if (code.size() < 4)
            return false; // "" or "a": not a key
        *trace = QStringLiteral("literal %1").arg(shorten(code, 40));
        return true;
    }
    if (byteInit.match(code).hasMatch()) {
        *trace = QStringLiteral("array literal %1").arg(shorten(code, 40));
        return true;
    }
    if (zeroArray.match(code).hasMatch()) {
        *trace = QStringLiteral("zero-filled `%1`").arg(shorten(code, 30));
        return true;
    }
    if (embedded.match(code).hasMatch()) {
        *trace = QStringLiteral("value embedded in the APK `%1`").arg(shorten(code, 40));
        return true;
    }
    // concatenation of constants
    if (code.contains(QLatin1Char('+'))) {
        const QVector<QPair<int, int> > parts = splitTopLevel(code, 0, code.size(), QLatin1Char('+'));
        if (parts.size() > 1) {
            QString first;
            for (int i = 0; i < parts.size(); ++i) {
                QString t;
                if (!isConstExpr(code.mid(parts.at(i).first, parts.at(i).second - parts.at(i).first), method, &t, depth + 1))
                    return false;
                if (first.isEmpty())
                    first = t;
            }
            *trace = first;
            return true;
        }
    }
    const QRegularExpressionMatch im = identOnly.match(code);
    if (im.hasMatch() && !keywords().contains(im.captured(1)))
        return isConstKey(keyFor(im.captured(1), method), trace, depth + 1);
    return false;
}

QVector<FlowHit> DataFlowModel::findSinks(const FlowSink &sink) const
{
    QVector<FlowHit> hits;
    if (sink.call.pattern().isEmpty())
        return hits;
    QSet<int> seenLines;
    for (int si = 0; si < m_stmts.size(); ++si) {
        const Stmt &s = m_stmts.at(si);
        const QString bare = m_bare.mid(s.begin, s.end - s.begin);
        QRegularExpressionMatchIterator it = sink.call.globalMatch(bare);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            const int open = s.begin + m.capturedEnd(0) - 1;
            const QVector<QPair<int, int> > args = callArgs(open, s.end);
            if (args.isEmpty())
                continue;
            if (sink.maxArgs >= 0 && args.size() > sink.maxArgs)
                continue;
            const int line = lineOf(s.begin + m.capturedStart(0));
            if (seenLines.contains(line))
                continue;
            QList<int> idx = sink.args;
            if (idx.isEmpty()) {
                for (int a = 0; a < args.size(); ++a)
                    idx << a;
            }
            QString trace;
            for (int ii = 0; ii < idx.size() && trace.isEmpty(); ++ii) {
                const int a = idx.at(ii);
                if (a < 0 || a >= args.size())
                    continue;
                const int b = args.at(a).first, e = args.at(a).second;
                const QString code = m_code.mid(b, e - b);
                const QString argBare = m_bare.mid(b, e - b);
                const QString sinkName = shorten(m.captured(0), 40);
                if (sink.constant) {
                    QString t;
                    // a literal written directly in the call is left to the line rules
                    if (isConstExpr(code, s.method, &t, 0) && t.contains(QChar(0x2192)))
                        trace = clip(t + QStringLiteral(" → %1 (line %2)").arg(sinkName).arg(line));
                }
                if (trace.isEmpty() && sink.kindMask) {
                    const Taint v = evalTaint(code, argBare, s.method, line);
                    for (int k = 0; k < m_cfg.kinds.size(); ++k) {
                        if ((v.kinds & sink.kindMask & (1u << k))) {
                            trace = clip(v.trace.value(k) + QStringLiteral(" → %1 (line %2)").arg(sinkName).arg(line));
                            break;
                        }
                    }
                }
            }
            if (trace.isEmpty())
                continue;
            FlowHit h;
            h.line = line;
            h.column = s.begin + m.capturedStart(0) - m_lineStarts.at(line - 1) + 1;
            h.trace = trace;
            hits.append(h);
            seenLines.insert(line);
        }
    }
    return hits;
}

FlowSummary DataFlowModel::summary(const QString &fileTag) const
{
    static const QRegularExpression callRe(QStringLiteral("(?<![\\w])([a-z_]\\w{3,})\\s*\\("));
    FlowSummary out;
    QSet<QString> local;
    for (int m = 0; m < m_methods.size(); ++m) {
        if (m_methods.at(m).header.isEmpty())
            continue;
        const QString sig = m_methods.at(m).name + QLatin1Char('/') + QString::number(m_methods.at(m).params.size());
        local.insert(sig);
    }
    out.declared = local.values();
    for (int si = 0; si < m_stmts.size(); ++si) {
        const Stmt &s = m_stmts.at(si);
        const QString bare = m_bare.mid(s.begin, s.end - s.begin);
        QRegularExpressionMatchIterator it = callRe.globalMatch(bare);
        while (it.hasNext()) {
            const QRegularExpressionMatch m = it.next();
            const QString name = m.captured(1);
            if (keywords().contains(name))
                continue;
            const int open = s.begin + m.capturedEnd(0) - 1;
            const QVector<QPair<int, int> > args = callArgs(open, s.end);
            if (args.isEmpty())
                continue;
            const QString sig = name + QLatin1Char('/') + QString::number(args.size());
            if (local.contains(sig))
                continue;
            for (int a = 0; a < args.size(); ++a) {
                const int b = args.at(a).first, e = args.at(a).second;
                const Taint v = evalTaint(m_code.mid(b, e - b), m_bare.mid(b, e - b), s.method, s.line);
                if (!v.kinds)
                    continue;
                ParamTaint pt;
                pt.arg = a;
                pt.kinds = v.kinds;
                for (QMap<int, QString>::const_iterator ti = v.trace.constBegin(); ti != v.trace.constEnd(); ++ti)
                    pt.trace.insert(ti.key(), clip(ti.value() + QStringLiteral(" \u2192 %1() in %2:%3").arg(name, fileTag).arg(s.line)));
                out.outgoing[sig].append(pt);
            }
        }
    }
    return out;
}
