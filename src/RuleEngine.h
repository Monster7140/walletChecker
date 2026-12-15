#ifndef RULEENGINE_H
#define RULEENGINE_H

#include "DataFlow.h"
#include "Finding.h"

#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QVector>

// One detection rule, loaded from rules/rules.json.
//
// scope = "line"    : `pattern` is matched line-by-line (or across the file when multiline=true)
// scope = "file"    : reported once per file when `fileRequires` matches and `fileExcludes` does not
//                     (anchored at the first match of `pattern`)
// scope = "project" : reported once per project when no scanned file matches `projectAbsent`
// "flow" (optional, any line rule): {"kinds":[...], "sink":regex, "args":[i], "maxArgs":n, "constant":bool}
//                     reports sink calls whose argument carries a taint kind or an embedded constant
struct Rule
{
    QString id;
    QString title;
    int severity = Severity::Medium;
    QString category;
    QString masvs;
    QString cwe;
    QString confidence;
    QString description;
    QString recommendation;
    QString scope;
    QStringList languages;          // java, kotlin, xml, gradle, js, html, properties, json
    QRegularExpression pathInclude;
    QRegularExpression pathExclude;
    QRegularExpression pattern;
    bool multiline = false;
    QRegularExpression exclude;     // line (or matched text) must NOT match
    QRegularExpression fileRequires;
    QRegularExpression fileExcludes;
    QRegularExpression projectRequires;
    QRegularExpression projectAbsent;
    int maxPerFile = 0;             // 0 = unlimited
    bool stripStrings = false;      // line rules: match against the line with string literal contents blanked
    QRegularExpression rawPattern;  // with stripStrings: extra pattern matched against the original line
    QRegularExpression contextRequires; // must match within +-contextLines of the hit
    QRegularExpression contextExcludes; // must not match within +-contextLines of the hit
    int contextLines = 0;
    QMap<QString, QString> fix;     // language -> secure reference code
    QRegularExpression autofixFind;
    QString autofixReplace;
    bool enabled = true;
    bool hasFlow = false;           // data-flow sink (see DataFlow.h), runs in addition to `pattern`
    FlowSink flow;

    QString fixFor(const QString &language) const;
};

// Per-file scan output, merged in finalize().
struct FileScanResult
{
    FindingList findings;
    QSet<int> projectAbsentHits;    // indexes of project rules whose `projectAbsent` matched this file
    QSet<int> projectRequiresHits;  // indexes of rules whose `projectRequires` matched this file
};

class RuleEngine
{
public:
    RuleEngine();

    bool loadFromFile(const QString &path, QString *error);
    bool loadFromJson(const QByteArray &json, QString *error);

    const QVector<Rule> &rules() const { return m_rules; }
    QStringList warnings() const { return m_warnings; }
    QStringList ignorePathPatterns() const { return m_ignorePaths; }
    int maxFileSizeKb() const { return m_maxFileSizeKb; }
    QString version() const { return m_version; }

    static QString languageForPath(const QString &path);
    bool isScannable(const QString &relPath) const;
    bool isIgnored(const QString &relPath, bool includeTests) const;

    // Thread-safe: may be called concurrently from worker threads.
    FileScanResult scanFile(const QString &absPath, const QString &relPath, const QString &content,
                            const ExternalTaints *external = 0) const;

    // Cross-file data flow: methods declared in the file and tainted arguments it passes to
    // methods declared elsewhere. Empty for non-Java/Kotlin files.
    FlowSummary summarizeFlow(const QString &relPath, const QString &content,
                              const ExternalTaints *external = 0) const;
    bool hasFlowRules() const;

    // Merge per-file results, apply project-level gates and project scope rules.
    FindingList finalize(const QVector<FileScanResult> &results,
                         const QString &anchorAbsPath, const QString &anchorRelPath,
                         int anchorLine) const;

private:
    QVector<Rule> m_rules;
    QStringList m_warnings;
    QStringList m_ignorePaths;
    QVector<QRegularExpression> m_ignoreRegex;
    QRegularExpression m_testPathRegex;
    FlowConfig m_flow;
    int m_maxFileSizeKb = 1536;
    QString m_version;

    void scanLineRule(const Rule &rule, const QString &absPath, const QString &relPath,
                      const QString &language, const QStringList &lines,
                      const QVector<bool> &commentLines, FindingList *out) const;
    void scanMultilineRule(const Rule &rule, const QString &absPath, const QString &relPath,
                           const QString &language, const QString &content,
                           const QVector<int> &lineStarts, const QStringList &lines,
                           FindingList *out) const;
    Finding makeFinding(const Rule &rule, const QString &absPath, const QString &relPath,
                        const QString &language, int line, int column,
                        const QString &snippet) const;
};

#endif // RULEENGINE_H
