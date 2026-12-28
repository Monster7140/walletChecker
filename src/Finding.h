#ifndef FINDING_H
#define FINDING_H

#include <QString>
#include <QVariantMap>
#include <QVector>
#include <QMetaType>

namespace Severity {
enum Level { Critical = 0, High = 1, Medium = 2, Low = 3, Info = 4, Count = 5 };

inline QString toString(int s)
{
    switch (s) {
    case Critical: return QStringLiteral("Critical");
    case High:     return QStringLiteral("High");
    case Medium:   return QStringLiteral("Medium");
    case Low:      return QStringLiteral("Low");
    default:       return QStringLiteral("Info");
    }
}

inline int fromString(const QString &s)
{
    const QString l = s.trimmed().toLower();
    if (l == QLatin1String("critical")) return Critical;
    if (l == QLatin1String("high"))     return High;
    if (l == QLatin1String("medium"))   return Medium;
    if (l == QLatin1String("low"))      return Low;
    return Info;
}

inline QString color(int s)
{
    switch (s) {
    case Critical: return QStringLiteral("#E53935");
    case High:     return QStringLiteral("#FB8C00");
    case Medium:   return QStringLiteral("#FDD835");
    case Low:      return QStringLiteral("#42A5F5");
    default:       return QStringLiteral("#90A4AE");
    }
}
} // namespace Severity

struct Finding
{
    QString ruleId;
    QString title;
    int severity = Severity::Info;
    QString category;       // "Security" or "Quality"
    QString masvs;          // e.g. MASVS-CRYPTO-1
    QString cwe;            // e.g. CWE-327
    QString confidence;     // high / medium / low
    QString filePath;       // absolute
    QString relPath;        // relative to project root
    int line = 0;           // 1-based
    int column = 0;         // 1-based
    int endLine = 0;        // for multi-line matches
    QString snippet;        // offending line(s)
    QString description;
    QString recommendation;
    QString fixCode;        // reference secure implementation (language specific)
    QString fixedLine;      // auto-fix replacement for the offending line ("" = none)
    QString language;       // java / kotlin / xml / gradle / ...
    bool suppressed = false;
    bool likelyLibrary = false; // renamed third-party code in an obfuscated APK
    QString trace;          // data-flow path: source -> ... -> sink ("" for pattern matches)
    QString aiVerdict;      // "", TRUE_POSITIVE, FALSE_POSITIVE (set by local AI triage)

    QString key() const { return ruleId + QLatin1Char('|') + relPath + QLatin1Char('|') + QString::number(line); }

    QVariantMap toMap() const
    {
        QVariantMap m;
        m.insert(QStringLiteral("ruleId"), ruleId);
        m.insert(QStringLiteral("title"), title);
        m.insert(QStringLiteral("severity"), severity);
        m.insert(QStringLiteral("severityLabel"), Severity::toString(severity));
        m.insert(QStringLiteral("category"), category);
        m.insert(QStringLiteral("masvs"), masvs);
        m.insert(QStringLiteral("cwe"), cwe);
        m.insert(QStringLiteral("confidence"), confidence);
        m.insert(QStringLiteral("filePath"), filePath);
        m.insert(QStringLiteral("relPath"), relPath);
        m.insert(QStringLiteral("line"), line);
        m.insert(QStringLiteral("column"), column);
        m.insert(QStringLiteral("endLine"), endLine);
        m.insert(QStringLiteral("snippet"), snippet);
        m.insert(QStringLiteral("description"), description);
        m.insert(QStringLiteral("recommendation"), recommendation);
        m.insert(QStringLiteral("fixCode"), fixCode);
        m.insert(QStringLiteral("fixedLine"), fixedLine);
        m.insert(QStringLiteral("language"), language);
        m.insert(QStringLiteral("suppressed"), suppressed);
        m.insert(QStringLiteral("likelyLibrary"), likelyLibrary);
        m.insert(QStringLiteral("trace"), trace);
        m.insert(QStringLiteral("aiVerdict"), aiVerdict);
        return m;
    }
};

typedef QVector<Finding> FindingList;
Q_DECLARE_METATYPE(Finding)

#endif // FINDING_H
