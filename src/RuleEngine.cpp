#include "RuleEngine.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopedPointer>
#include <algorithm>

namespace {

QRegularExpression compile(const QJsonValue &v, const QString &ruleId, const char *field,
                           QStringList *warnings, bool dotAll = false)
{
    QString pattern;
    if (v.isArray()) {
        // An array of patterns is OR-ed together, which keeps long alternations readable in JSON.
        QStringList parts;
        const QJsonArray arr = v.toArray();
        for (int i = 0; i < arr.size(); ++i)
            parts << QStringLiteral("(?:%1)").arg(arr.at(i).toString());
        pattern = parts.join(QLatin1Char('|'));
    } else {
        pattern = v.toString();
    }
    if (pattern.isEmpty())
        return QRegularExpression();

    QRegularExpression::PatternOptions opts = QRegularExpression::NoPatternOption;
    if (dotAll)
        opts |= QRegularExpression::DotMatchesEverythingOption | QRegularExpression::MultilineOption;
    QRegularExpression re(pattern, opts);
    if (!re.isValid()) {
        warnings->append(QStringLiteral("Rule %1: invalid %2 regex (%3) at offset %4")
                             .arg(ruleId, QLatin1String(field), re.errorString())
                             .arg(re.patternErrorOffset()));
        return QRegularExpression();
    }
    re.optimize();
    return re;
}

inline bool hasPattern(const QRegularExpression &re)
{
    return !re.pattern().isEmpty() && re.isValid();
}

// Marks lines that are entirely comments so line rules do not fire on commented-out code.
QVector<bool> commentMask(const QStringList &lines, const QString &language)
{
    QVector<bool> mask(lines.size(), false);
    const bool cLike = language == QLatin1String("java") || language == QLatin1String("kotlin")
                       || language == QLatin1String("gradle") || language == QLatin1String("js")
                       || language == QLatin1String("c");
    const bool xmlLike = language == QLatin1String("xml") || language == QLatin1String("html");
    bool inBlock = false;
    for (int i = 0; i < lines.size(); ++i) {
        const QString t = lines.at(i).trimmed();
        if (cLike) {
            if (inBlock) {
                mask[i] = true;
                const int end = t.indexOf(QLatin1String("*/"));
                if (end >= 0) {
                    inBlock = false;
                    // code after the closing marker is still code
                    if (!t.mid(end + 2).trimmed().isEmpty())
                        mask[i] = false;
                }
                continue;
            }
            if (t.startsWith(QLatin1String("//")) || t.startsWith(QLatin1String("* "))
                || t == QLatin1String("*")) {
                mask[i] = true;
                continue;
            }
            if (t.startsWith(QLatin1String("/*"))) {
                mask[i] = true;
                if (t.indexOf(QLatin1String("*/"), 2) < 0)
                    inBlock = true;
                continue;
            }
        } else if (xmlLike) {
            if (inBlock) {
                mask[i] = true;
                if (t.contains(QLatin1String("-->")))
                    inBlock = false;
                continue;
            }
            if (t.startsWith(QLatin1String("<!--"))) {
                mask[i] = true;
                if (!t.contains(QLatin1String("-->")))
                    inBlock = true;
                continue;
            }
        } else if (language == QLatin1String("properties")) {
            if (t.startsWith(QLatin1Char('#')) || t.startsWith(QLatin1Char('!')))
                mask[i] = true;
        }
    }
    return mask;
}

// Blanks the contents of string and char literals so words inside messages do not match.
// Kotlin templates ($name, ${expr}) stay visible because they are code.
QString stripStringLiterals(const QString &line)
{
    QString out = line;
    QChar quote;
    int tmpl = 0;
    for (int i = 0; i < out.size(); ++i) {
        const QChar c = line.at(i);
        if (quote.isNull()) {
            if (tmpl > 0 && c == QLatin1Char('}')) {
                --tmpl;
                quote = QLatin1Char('"');
            } else if (c == QLatin1Char('"') || c == QLatin1Char('\'')) {
                quote = c;
            }
            continue;
        }
        if (c == QLatin1Char('\\')) {
            out[i] = QLatin1Char(' ');
            if (i + 1 < out.size())
                out[++i] = QLatin1Char(' ');
        } else if (c == quote) {
            quote = QChar();
        } else if (quote == QLatin1Char('"') && c == QLatin1Char('$') && i + 1 < line.size()
                   && line.at(i + 1) == QLatin1Char('{')) {
            ++tmpl;
            ++i;
            quote = QChar();
        } else if (quote == QLatin1Char('"') && c == QLatin1Char('$') && i + 1 < line.size()
                   && (line.at(i + 1).isLetter() || line.at(i + 1) == QLatin1Char('_'))) {
            ++i;
            while (i < line.size() && (line.at(i).isLetterOrNumber() || line.at(i) == QLatin1Char('_')))
                ++i;
            --i;
        } else {
            out[i] = QLatin1Char(' ');
        }
    }
    return out;
}

// Marks the bodies of Jetpack Compose @Preview functions: sample data shown only in the IDE.
void maskComposePreviews(const QStringList &lines, QVector<bool> *mask)
{
    static const QRegularExpression preview(QStringLiteral("^\\s*@(?:\\w+\\.)*(?:Preview|\\w+Preview\\w*)\\b"));
    for (int i = 0; i < lines.size(); ++i) {
        if (!preview.match(lines.at(i)).hasMatch())
            continue;
        int j = i;
        while (j < lines.size() && j < i + 6 && !lines.at(j).contains(QLatin1String("fun ")))
            ++j;
        if (j >= lines.size() || j >= i + 6)
            continue;
        int depth = 0;
        bool opened = false;
        int k = j;
        for (; k < lines.size(); ++k) {
            const QString &l = lines.at(k);
            for (int c = 0; c < l.size(); ++c) {
                if (l.at(c) == QLatin1Char('{')) { ++depth; opened = true; }
                else if (l.at(c) == QLatin1Char('}')) --depth;
            }
            (*mask)[k] = true;
            if (opened && depth <= 0)
                break;
        }
        for (int m = i; m < j; ++m)
            (*mask)[m] = true;
        i = k;
    }
}

} // namespace

QString Rule::fixFor(const QString &language) const
{
    if (fix.contains(language))
        return fix.value(language);
    if (language == QLatin1String("kotlin") && fix.contains(QStringLiteral("java")))
        return fix.value(QStringLiteral("java"));
    if (fix.contains(QStringLiteral("any")))
        return fix.value(QStringLiteral("any"));
    if (!fix.isEmpty())
        return fix.first();
    return QString();
}

RuleEngine::RuleEngine()
    : m_testPathRegex(QStringLiteral(
          "(^|/)src/[A-Za-z]*(?:[Tt]est|[Bb]enchmark)[A-Za-z]*/"     // test, androidTest, commonTest, jvmTest, androidUnitTest
          "|(^|/)(?:test|tests|androidTest|testing|benchmark)/"
          // sample / demo *modules* (a folder holding src/, res/ or a manifest), not Java packages
          "|(^|/)(?:sample|samples|demo|example|examples)(?:[-_][\\w-]*)?/(?=src/|res/|AndroidManifest\\.xml$|build\\.gradle)"
          "|[A-Za-z0-9]+(?:Test|Tests|Spec|TestCase)\\.(?:java|kt)$"
          "|(^|/)(?:test-?utils?|testing-?utils?|test-?fixtures?|fixtures?)/"))
{
}

bool RuleEngine::loadFromFile(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("Cannot open rules file %1: %2").arg(path, f.errorString());
        return false;
    }
    return loadFromJson(f.readAll(), error);
}

bool RuleEngine::loadFromJson(const QByteArray &json, QString *error)
{
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &pe);
    if (pe.error != QJsonParseError::NoError || !doc.isObject()) {
        if (error)
            *error = QStringLiteral("Rules JSON parse error: %1 at offset %2").arg(pe.errorString()).arg(pe.offset);
        return false;
    }
    const QJsonObject root = doc.object();
    m_rules.clear();
    m_warnings.clear();
    m_ignorePaths.clear();
    m_ignoreRegex.clear();
    m_version = root.value(QStringLiteral("version")).toString();

    const QJsonObject settings = root.value(QStringLiteral("settings")).toObject();
    m_maxFileSizeKb = settings.value(QStringLiteral("maxFileSizeKb")).toInt(1536);
    const QJsonArray ignore = settings.value(QStringLiteral("ignorePaths")).toArray();
    for (int i = 0; i < ignore.size(); ++i) {
        const QString p = ignore.at(i).toString();
        QRegularExpression re(p);
        if (re.isValid()) {
            re.optimize();
            m_ignorePaths << p;
            m_ignoreRegex << re;
        } else {
            m_warnings << QStringLiteral("Invalid ignorePaths regex: %1").arg(p);
        }
    }

    // data-flow configuration
    m_flow = FlowConfig();
    const QJsonObject flow = settings.value(QStringLiteral("flow")).toObject();
    const QJsonObject kinds = flow.value(QStringLiteral("kinds")).toObject();
    for (QJsonObject::const_iterator it = kinds.constBegin(); it != kinds.constEnd() && m_flow.kinds.size() < 30; ++it) {
        const QJsonObject k = it.value().toObject();
        FlowKind fk;
        fk.name = it.key();
        fk.sources = compile(k.value(QStringLiteral("sources")), fk.name, "flow.sources", &m_warnings);
        fk.sanitizers = compile(k.value(QStringLiteral("sanitizers")), fk.name, "flow.sanitizers", &m_warnings);
        fk.receiverPropagation = k.value(QStringLiteral("receiverPropagation")).toBool(true);
        fk.nameBased = k.value(QStringLiteral("nameBased")).toBool(false);
        m_flow.kinds.append(fk);
    }
    const QJsonArray params = flow.value(QStringLiteral("paramSources")).toArray();
    for (int i = 0; i < params.size(); ++i) {
        const QJsonObject p = params.at(i).toObject();
        FlowParamSource ps;
        ps.signature = compile(p.value(QStringLiteral("signature")), QStringLiteral("paramSources"), "signature", &m_warnings);
        ps.paramType = compile(p.value(QStringLiteral("paramType")), QStringLiteral("paramSources"), "paramType", &m_warnings);
        ps.fileRequires = compile(p.value(QStringLiteral("fileRequires")), QStringLiteral("paramSources"), "fileRequires", &m_warnings);
        ps.kind = p.value(QStringLiteral("kind")).toString();
        if (hasPattern(ps.signature) && m_flow.kindIndex(ps.kind) >= 0)
            m_flow.paramSources.append(ps);
        else
            m_warnings << QStringLiteral("flow.paramSources #%1 is invalid, skipped").arg(i);
    }

    const QJsonArray rules = root.value(QStringLiteral("rules")).toArray();
    QSet<QString> seen;
    for (int i = 0; i < rules.size(); ++i) {
        const QJsonObject o = rules.at(i).toObject();
        Rule r;
        r.id = o.value(QStringLiteral("id")).toString();
        if (r.id.isEmpty() || seen.contains(r.id)) {
            m_warnings << QStringLiteral("Rule #%1 has an empty or duplicate id, skipped").arg(i);
            continue;
        }
        seen.insert(r.id);
        r.title = o.value(QStringLiteral("title")).toString();
        r.severity = Severity::fromString(o.value(QStringLiteral("severity")).toString());
        r.category = o.value(QStringLiteral("category")).toString(QStringLiteral("Security"));
        r.masvs = o.value(QStringLiteral("masvs")).toString();
        r.cwe = o.value(QStringLiteral("cwe")).toString();
        r.confidence = o.value(QStringLiteral("confidence")).toString(QStringLiteral("high"));
        r.description = o.value(QStringLiteral("description")).toString();
        r.recommendation = o.value(QStringLiteral("recommendation")).toString();
        r.scope = o.value(QStringLiteral("scope")).toString(QStringLiteral("line"));
        r.enabled = o.value(QStringLiteral("enabled")).toBool(true);
        r.multiline = o.value(QStringLiteral("multiline")).toBool(false);
        r.maxPerFile = o.value(QStringLiteral("maxPerFile")).toInt(0);
        r.stripStrings = o.value(QStringLiteral("stripStrings")).toBool(false);
        r.contextLines = o.value(QStringLiteral("contextLines")).toInt(0);
        const QJsonArray langs = o.value(QStringLiteral("languages")).toArray();
        for (int j = 0; j < langs.size(); ++j)
            r.languages << langs.at(j).toString();

        r.pathInclude = compile(o.value(QStringLiteral("pathInclude")), r.id, "pathInclude", &m_warnings);
        r.pathExclude = compile(o.value(QStringLiteral("pathExclude")), r.id, "pathExclude", &m_warnings);
        r.pattern = compile(o.value(QStringLiteral("pattern")), r.id, "pattern", &m_warnings, r.multiline);
        r.exclude = compile(o.value(QStringLiteral("exclude")), r.id, "exclude", &m_warnings);
        r.fileRequires = compile(o.value(QStringLiteral("fileRequires")), r.id, "fileRequires", &m_warnings);
        r.fileExcludes = compile(o.value(QStringLiteral("fileExcludes")), r.id, "fileExcludes", &m_warnings);
        r.projectRequires = compile(o.value(QStringLiteral("projectRequires")), r.id, "projectRequires", &m_warnings);
        r.projectAbsent = compile(o.value(QStringLiteral("projectAbsent")), r.id, "projectAbsent", &m_warnings);
        r.rawPattern = compile(o.value(QStringLiteral("rawPattern")), r.id, "rawPattern", &m_warnings);
        r.contextRequires = compile(o.value(QStringLiteral("contextRequires")), r.id, "contextRequires", &m_warnings);
        r.contextExcludes = compile(o.value(QStringLiteral("contextExcludes")), r.id, "contextExcludes", &m_warnings);

        const QJsonObject fix = o.value(QStringLiteral("fix")).toObject();
        for (QJsonObject::const_iterator it = fix.constBegin(); it != fix.constEnd(); ++it)
            r.fix.insert(it.key(), it.value().toString());

        const QJsonObject autofix = o.value(QStringLiteral("autofix")).toObject();
        if (!autofix.isEmpty()) {
            r.autofixFind = compile(autofix.value(QStringLiteral("find")), r.id, "autofix.find", &m_warnings);
            r.autofixReplace = autofix.value(QStringLiteral("replace")).toString();
        }

        const QJsonObject fo = o.value(QStringLiteral("flow")).toObject();
        if (!fo.isEmpty()) {
            r.flow.call = compile(fo.value(QStringLiteral("sink")), r.id, "flow.sink", &m_warnings);
            const QJsonArray args = fo.value(QStringLiteral("args")).toArray();
            for (int j = 0; j < args.size(); ++j)
                r.flow.args << args.at(j).toInt();
            r.flow.maxArgs = fo.value(QStringLiteral("maxArgs")).toInt(-1);
            r.flow.constant = fo.value(QStringLiteral("constant")).toBool(false);
            const QJsonArray ks = fo.value(QStringLiteral("kinds")).toArray();
            for (int j = 0; j < ks.size(); ++j) {
                const int k = m_flow.kindIndex(ks.at(j).toString());
                if (k < 0)
                    m_warnings << QStringLiteral("Rule %1: unknown flow kind %2").arg(r.id, ks.at(j).toString());
                else
                    r.flow.kindMask |= (1u << k);
            }
            r.hasFlow = hasPattern(r.flow.call) && (r.flow.kindMask || r.flow.constant);
            if (!r.hasFlow)
                m_warnings << QStringLiteral("Rule %1: flow needs a valid sink and kinds/constant").arg(r.id);
        }

        if (r.scope == QLatin1String("project")) {
            if (!hasPattern(r.projectAbsent)) {
                m_warnings << QStringLiteral("Rule %1: project scope needs projectAbsent").arg(r.id);
                continue;
            }
        } else if (r.scope == QLatin1String("file")) {
            if (!hasPattern(r.fileRequires)) {
                m_warnings << QStringLiteral("Rule %1: file scope needs fileRequires").arg(r.id);
                continue;
            }
        } else if (!hasPattern(r.pattern) && !r.hasFlow) {
            m_warnings << QStringLiteral("Rule %1: missing/invalid pattern, skipped").arg(r.id);
            continue;
        }
        m_rules << r;
    }
    if (m_rules.isEmpty()) {
        if (error)
            *error = QStringLiteral("No valid rules were loaded");
        return false;
    }
    return true;
}

QString RuleEngine::languageForPath(const QString &path)
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QLatin1String("java")) return QStringLiteral("java");
    if (suffix == QLatin1String("kt") || suffix == QLatin1String("kts")) {
        if (path.endsWith(QLatin1String(".gradle.kts"), Qt::CaseInsensitive))
            return QStringLiteral("gradle");
        return QStringLiteral("kotlin");
    }
    if (suffix == QLatin1String("xml")) return QStringLiteral("xml");
    if (suffix == QLatin1String("gradle")) return QStringLiteral("gradle");
    if (suffix == QLatin1String("js") || suffix == QLatin1String("ts")) return QStringLiteral("js");
    if (suffix == QLatin1String("html") || suffix == QLatin1String("htm")) return QStringLiteral("html");
    if (suffix == QLatin1String("properties")) return QStringLiteral("properties");
    if (suffix == QLatin1String("json")) return QStringLiteral("json");
    if (suffix == QLatin1String("pro") || suffix == QLatin1String("cfg")) return QStringLiteral("proguard");
    if (suffix == QLatin1String("c") || suffix == QLatin1String("cc") || suffix == QLatin1String("cpp")
        || suffix == QLatin1String("cxx") || suffix == QLatin1String("h") || suffix == QLatin1String("hpp"))
        return QStringLiteral("c");
    return QString();
}

bool RuleEngine::isScannable(const QString &relPath) const
{
    return !languageForPath(relPath).isEmpty();
}

bool RuleEngine::isIgnored(const QString &relPath, bool includeTests) const
{
    for (int i = 0; i < m_ignoreRegex.size(); ++i) {
        if (m_ignoreRegex.at(i).match(relPath).hasMatch())
            return true;
    }
    if (!includeTests && m_testPathRegex.match(relPath).hasMatch())
        return true;
    return false;
}

Finding RuleEngine::makeFinding(const Rule &rule, const QString &absPath, const QString &relPath,
                                const QString &language, int line, int column,
                                const QString &snippet) const
{
    Finding f;
    f.ruleId = rule.id;
    f.title = rule.title;
    f.severity = rule.severity;
    f.category = rule.category;
    f.masvs = rule.masvs;
    f.cwe = rule.cwe;
    f.confidence = rule.confidence;
    f.filePath = absPath;
    f.relPath = relPath;
    f.line = line;
    f.endLine = line;
    f.column = column;
    f.snippet = snippet.length() > 400 ? snippet.left(400) + QStringLiteral(" …") : snippet;
    f.description = rule.description;
    f.recommendation = rule.recommendation;
    f.fixCode = rule.fixFor(language);
    f.language = language;
    if (hasPattern(rule.autofixFind) && !snippet.contains(QLatin1Char('\n'))) {
        QString fixed = snippet;
        fixed.replace(rule.autofixFind, rule.autofixReplace);
        if (fixed != snippet)
            f.fixedLine = fixed;
    }
    return f;
}

void RuleEngine::scanLineRule(const Rule &rule, const QString &absPath, const QString &relPath,
                              const QString &language, const QStringList &lines,
                              const QVector<bool> &commentLines, FindingList *out) const
{
    int hits = 0;
    for (int i = 0; i < lines.size(); ++i) {
        if (commentLines.at(i))
            continue;
        const QString &line = lines.at(i);
        if (line.size() > 4000)   // minified blobs: not meaningful to report per line
            continue;
        QRegularExpressionMatch m = rule.pattern.match(rule.stripStrings ? stripStringLiterals(line) : line);
        if (!m.hasMatch() && hasPattern(rule.rawPattern))
            m = rule.rawPattern.match(line);
        if (!m.hasMatch())
            continue;
        if (hasPattern(rule.exclude) && rule.exclude.match(line).hasMatch())
            continue;
        if (hasPattern(rule.contextRequires)) {
            const int from = qMax(0, i - rule.contextLines);
            const int to = qMin(lines.size() - 1, i + rule.contextLines);
            bool ok = false;
            for (int c = from; c <= to && !ok; ++c)
                ok = !commentLines.at(c) && rule.contextRequires.match(lines.at(c)).hasMatch();
            if (!ok)
                continue;
        }
        if (hasPattern(rule.contextExcludes)) {
            const int from = qMax(0, i - rule.contextLines);
            const int to = qMin(lines.size() - 1, i + rule.contextLines);
            bool hit = false;
            for (int c = from; c <= to && !hit; ++c)
                hit = !commentLines.at(c) && rule.contextExcludes.match(lines.at(c)).hasMatch();
            if (hit)
                continue;
        }
        out->append(makeFinding(rule, absPath, relPath, language, i + 1,
                                m.capturedStart() + 1, line));
        if (rule.maxPerFile > 0 && ++hits >= rule.maxPerFile)
            break;
    }
}

void RuleEngine::scanMultilineRule(const Rule &rule, const QString &absPath, const QString &relPath,
                                   const QString &language, const QString &content,
                                   const QVector<int> &lineStarts, const QStringList &lines,
                                   FindingList *out) const
{
    int hits = 0;
    QRegularExpressionMatchIterator it = rule.pattern.globalMatch(content);
    while (it.hasNext()) {
        const QRegularExpressionMatch m = it.next();
        const QString matched = m.captured(0);
        if (hasPattern(rule.exclude) && rule.exclude.match(matched).hasMatch())
            continue;
        const int start = m.capturedStart();
        const int end = qMax(start, m.capturedEnd() - 1);
        QVector<int>::const_iterator ls = std::upper_bound(lineStarts.constBegin(), lineStarts.constEnd(), start);
        QVector<int>::const_iterator le = std::upper_bound(lineStarts.constBegin(), lineStarts.constEnd(), end);
        const int lineIdx = int(ls - lineStarts.constBegin()) - 1;
        const int endIdx = int(le - lineStarts.constBegin()) - 1;
        QStringList snippetLines;
        for (int l = lineIdx; l <= endIdx && l < lines.size() && snippetLines.size() < 12; ++l)
            snippetLines << lines.at(l);
        Finding f = makeFinding(rule, absPath, relPath, language, lineIdx + 1,
                                start - lineStarts.at(lineIdx) + 1, snippetLines.join(QLatin1Char('\n')));
        f.endLine = endIdx + 1;
        out->append(f);
        if (rule.maxPerFile > 0 && ++hits >= rule.maxPerFile)
            break;
    }
}

bool RuleEngine::hasFlowRules() const
{
    if (m_flow.isEmpty())
        return false;
    for (int i = 0; i < m_rules.size(); ++i) {
        if (m_rules.at(i).enabled && m_rules.at(i).hasFlow)
            return true;
    }
    return false;
}

FlowSummary RuleEngine::summarizeFlow(const QString &relPath, const QString &content,
                                      const ExternalTaints *external) const
{
    const QString language = languageForPath(relPath);
    if (m_flow.isEmpty() || (language != QLatin1String("java") && language != QLatin1String("kotlin")))
        return FlowSummary();
    DataFlowModel model(m_flow, content, language == QLatin1String("kotlin"), external);
    return model.summary(QFileInfo(relPath).fileName());
}

FileScanResult RuleEngine::scanFile(const QString &absPath, const QString &relPath, const QString &content,
                                    const ExternalTaints *external) const
{
    FileScanResult result;
    const QString language = languageForPath(relPath);
    if (language.isEmpty())
        return result;

    // Split once, keep offsets for multi-line matches.
    QStringList lines = content.split(QLatin1Char('\n'));
    QVector<int> lineStarts;
    lineStarts.reserve(lines.size());
    int offset = 0;
    for (int i = 0; i < lines.size(); ++i) {
        lineStarts << offset;
        offset += lines.at(i).size() + 1;
        if (lines.at(i).endsWith(QLatin1Char('\r')))
            lines[i].chop(1);
    }
    QVector<bool> comments = commentMask(lines, language);
    if (language == QLatin1String("kotlin") && content.contains(QLatin1String("Preview")))
        maskComposePreviews(lines, &comments);
    const bool flowLanguage = language == QLatin1String("java") || language == QLatin1String("kotlin");
    QScopedPointer<DataFlowModel> flowModel;

    for (int r = 0; r < m_rules.size(); ++r) {
        const Rule &rule = m_rules.at(r);
        if (!rule.enabled)
            continue;
        if (!rule.languages.isEmpty() && !rule.languages.contains(language))
            continue;
        if (hasPattern(rule.pathInclude) && !rule.pathInclude.match(relPath).hasMatch())
            continue;
        if (hasPattern(rule.pathExclude) && rule.pathExclude.match(relPath).hasMatch())
            continue;

        if (hasPattern(rule.projectRequires) && rule.projectRequires.match(content).hasMatch())
            result.projectRequiresHits.insert(r);

        if (rule.scope == QLatin1String("project")) {
            if (rule.projectAbsent.match(content).hasMatch())
                result.projectAbsentHits.insert(r);
            continue;
        }

        if (hasPattern(rule.fileRequires) && !rule.fileRequires.match(content).hasMatch())
            continue;
        if (hasPattern(rule.fileExcludes) && rule.fileExcludes.match(content).hasMatch())
            continue;

        if (rule.scope == QLatin1String("file")) {
            int line = 1, col = 1;
            QString snippet = lines.isEmpty() ? QString() : lines.first();
            if (hasPattern(rule.pattern)) {
                const QRegularExpressionMatch m = rule.pattern.match(content);
                if (m.hasMatch()) {
                    const int start = m.capturedStart();
                    QVector<int>::const_iterator ls = std::upper_bound(lineStarts.constBegin(), lineStarts.constEnd(), start);
                    const int idx = int(ls - lineStarts.constBegin()) - 1;
                    line = idx + 1;
                    col = start - lineStarts.at(idx) + 1;
                    snippet = lines.at(idx);
                }
            }
            result.findings.append(makeFinding(rule, absPath, relPath, language, line, col, snippet));
            continue;
        }

        if (rule.hasFlow && flowLanguage && !m_flow.isEmpty()) {
            if (flowModel.isNull())
                flowModel.reset(new DataFlowModel(m_flow, content, language == QLatin1String("kotlin"), external));
            const QVector<FlowHit> hits = flowModel->findSinks(rule.flow);
            int n = 0;
            for (int h = 0; h < hits.size(); ++h) {
                const FlowHit &hit = hits.at(h);
                if (hit.line < 1 || hit.line > lines.size())
                    continue;
                const QString &text = lines.at(hit.line - 1);
                if (hasPattern(rule.exclude) && rule.exclude.match(text).hasMatch())
                    continue;
                Finding f = makeFinding(rule, absPath, relPath, language, hit.line, hit.column, text);
                f.trace = hit.trace;
                result.findings.append(f);
                if (rule.maxPerFile > 0 && ++n >= rule.maxPerFile)
                    break;
            }
        }
        if (!hasPattern(rule.pattern))
            continue;

        if (rule.multiline)
            scanMultilineRule(rule, absPath, relPath, language, content, lineStarts, lines, &result.findings);
        else
            scanLineRule(rule, absPath, relPath, language, lines, comments, &result.findings);
    }
    return result;
}

FindingList RuleEngine::finalize(const QVector<FileScanResult> &results,
                                 const QString &anchorAbsPath, const QString &anchorRelPath,
                                 int anchorLine) const
{
    QSet<int> absentHits;
    QSet<int> requiresHits;
    for (int i = 0; i < results.size(); ++i) {
        absentHits.unite(results.at(i).projectAbsentHits);
        requiresHits.unite(results.at(i).projectRequiresHits);
    }

    QSet<QString> gatedOut;
    for (int r = 0; r < m_rules.size(); ++r) {
        const Rule &rule = m_rules.at(r);
        if (hasPattern(rule.projectRequires) && !requiresHits.contains(r))
            gatedOut.insert(rule.id);
    }

    FindingList all;
    QSet<QString> keys;
    for (int i = 0; i < results.size(); ++i) {
        const FindingList &fl = results.at(i).findings;
        for (int j = 0; j < fl.size(); ++j) {
            const Finding &f = fl.at(j);
            if (gatedOut.contains(f.ruleId))
                continue;
            const QString k = f.key();
            if (keys.contains(k))
                continue;
            keys.insert(k);
            all.append(f);
        }
    }

    for (int r = 0; r < m_rules.size(); ++r) {
        const Rule &rule = m_rules.at(r);
        if (!rule.enabled || rule.scope != QLatin1String("project"))
            continue;
        if (absentHits.contains(r) || gatedOut.contains(rule.id))
            continue;
        Finding f = makeFinding(rule, anchorAbsPath, anchorRelPath,
                                languageForPath(anchorRelPath), anchorLine, 1,
                                QStringLiteral("(project-wide check: no matching implementation found in any scanned file)"));
        all.append(f);
    }

    std::stable_sort(all.begin(), all.end(), [](const Finding &a, const Finding &b) {
        if (a.severity != b.severity)
            return a.severity < b.severity;
        if (a.ruleId != b.ruleId)
            return a.ruleId < b.ruleId;
        if (a.relPath != b.relPath)
            return a.relPath < b.relPath;
        return a.line < b.line;
    });
    return all;
}
