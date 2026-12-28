#include "ReportExporter.h"

#include "CodeUtils.h"

#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QPageLayout>
#include <QPageSize>
#include <QPdfWriter>
#include <QSaveFile>
#include <QTextDocument>

namespace {

QString esc(const QString &s)
{
    return CodeUtils::htmlEscape(s, false).replace(QLatin1Char('\n'), QLatin1String("<br/>"));
}

QString codeBlock(const QString &code, const QString &bg, const QString &label = QString())
{
    QString lines;
    const QStringList l = code.split(QLatin1Char('\n'));
    for (int i = 0; i < l.size() && i < 80; ++i)
        lines += CodeUtils::htmlEscape(l.at(i), true) + QLatin1String("<br/>");
    if (l.size() > 80)
        lines += QStringLiteral("… (%1 more lines)").arg(l.size() - 80);
    return QStringLiteral("%1<table width=\"100%\" cellpadding=\"6\" cellspacing=\"0\" bgcolor=\"%2\" "
                          "style=\"border:1px solid #cfd8dc;\"><tr><td><span style=\"font-family:'Consolas','Courier New',monospace;"
                          "font-size:8pt;\">%3</span></td></tr></table>")
        .arg(label.isEmpty() ? QString() : QStringLiteral("<p style=\"margin:6px 0 2px 0;\"><b>%1</b></p>").arg(label), bg, lines);
}

} // namespace

QString ReportExporter::buildHtml(const ReportMeta &meta, const FindingList &findings,
                                  const QHash<QString, QString> &aiNotes)
{
    QVector<int> counts(Severity::Count, 0);
    int security = 0, quality = 0;
    QMap<QString, int> masvs;
    for (int i = 0; i < findings.size(); ++i) {
        counts[findings.at(i).severity]++;
        if (findings.at(i).category == QLatin1String("Security")) ++security; else ++quality;
        const QString area = findings.at(i).masvs.section(QLatin1Char('-'), 0, 1);
        if (!area.isEmpty())
            masvs[area]++;
    }

    QString h;
    h += QStringLiteral("<html><head><meta charset=\"utf-8\"/></head><body style=\"font-family:'Segoe UI',Arial,sans-serif;font-size:9.5pt;color:#212121;\">");
    // Header
    h += QStringLiteral("<table width=\"100%\" cellpadding=\"14\" cellspacing=\"0\" bgcolor=\"#1A237E\"><tr><td>"
                        "<span style=\"color:#ffffff;font-size:20pt;font-weight:bold;\">WalletChecker Security &amp; Quality Report</span><br/>"
                        "<span style=\"color:#C5CAE9;font-size:10pt;\">%1 &nbsp;·&nbsp; generated %2</span></td>"
                        "<td align=\"right\" width=\"140\"><span style=\"color:#ffffff;font-size:30pt;font-weight:bold;\">%3</span><br/>"
                        "<span style=\"color:#C5CAE9;\">%4</span></td></tr></table>")
             .arg(esc(meta.projectName), QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm")),
                  esc(meta.grade))
             .arg(meta.protection.packed ? QStringLiteral("no score: code hidden") : QStringLiteral("score %1/100").arg(meta.score));
    for (int i = 0; i < meta.warnings.size(); ++i)
        h += QStringLiteral("<table width=\"100%\" cellpadding=\"8\" cellspacing=\"0\" bgcolor=\"#FFF3E0\"><tr><td>%1</td></tr></table>").arg(esc(meta.warnings.at(i)));

    // Overview
    h += QStringLiteral("<h2 style=\"color:#1A237E;\">1. Overview</h2><table cellpadding=\"4\" cellspacing=\"0\" width=\"100%\">");
    QList<QPair<QString, QString> > rows;
    rows << qMakePair(QStringLiteral("Input"), QStringLiteral("%1 (%2)").arg(meta.sourcePath, meta.sourceKind));
    if (!meta.packageName.isEmpty())
        rows << qMakePair(QStringLiteral("Package"), meta.packageName);
    if (meta.minSdk >= 0 || meta.targetSdk >= 0)
        rows << qMakePair(QStringLiteral("SDK levels"), QStringLiteral("min %1 / target %2")
                                                             .arg(meta.minSdk >= 0 ? QString::number(meta.minSdk) : QStringLiteral("?"),
                                                                  meta.targetSdk >= 0 ? QString::number(meta.targetSdk) : QStringLiteral("?")));
    rows << qMakePair(QStringLiteral("Files scanned"), QStringLiteral("%1 files, %2 lines in %3 s")
                                                            .arg(meta.filesScanned).arg(meta.linesScanned)
                                                            .arg(meta.durationMs / 1000.0, 0, 'f', 1));
    rows << qMakePair(QStringLiteral("Rule set"), meta.rulesVersion);
    rows << qMakePair(QStringLiteral("AI model"), meta.modelName.isEmpty() ? QStringLiteral("not used") : meta.modelName);
    for (int i = 0; i < rows.size(); ++i)
        h += QStringLiteral("<tr><td width=\"25%\" bgcolor=\"#ECEFF1\"><b>%1</b></td><td>%2</td></tr>").arg(esc(rows.at(i).first), esc(rows.at(i).second));
    h += QStringLiteral("</table>");

    // Severity summary
    h += QStringLiteral("<h2 style=\"color:#1A237E;\">2. Summary</h2><table cellpadding=\"6\" cellspacing=\"2\" width=\"100%\"><tr>");
    for (int s = 0; s < Severity::Count; ++s)
        h += QStringLiteral("<td align=\"center\" bgcolor=\"%1\"><span style=\"color:%2;font-size:16pt;font-weight:bold;\">%3</span><br/>"
                            "<span style=\"color:%2;\">%4</span></td>")
                 .arg(Severity::color(s), s == Severity::Medium ? QStringLiteral("#212121") : QStringLiteral("#ffffff"))
                 .arg(counts.at(s)).arg(Severity::toString(s));
    h += QStringLiteral("</tr></table><p>%1 security findings, %2 code-quality findings.</p>").arg(security).arg(quality);
    if (!masvs.isEmpty()) {
        h += QStringLiteral("<table cellpadding=\"4\" cellspacing=\"0\" style=\"border:1px solid #cfd8dc;\"><tr bgcolor=\"#ECEFF1\"><td><b>MASVS area</b></td><td><b>Findings</b></td></tr>");
        for (QMap<QString, int>::const_iterator it = masvs.constBegin(); it != masvs.constEnd(); ++it)
            h += QStringLiteral("<tr><td>%1</td><td align=\"right\">%2</td></tr>").arg(esc(it.key())).arg(it.value());
        h += QStringLiteral("</table>");
    }

    // Table of findings
    h += QStringLiteral("<h2 style=\"color:#1A237E;\">3. Findings index</h2>"
                        "<table width=\"100%\" cellpadding=\"3\" cellspacing=\"0\" style=\"border:1px solid #cfd8dc;\">"
                        "<tr bgcolor=\"#ECEFF1\"><td><b>#</b></td><td><b>Severity</b></td><td><b>Finding</b></td><td><b>Location</b></td></tr>");
    for (int i = 0; i < findings.size(); ++i) {
        const Finding &f = findings.at(i);
        h += QStringLiteral("<tr><td>%1</td><td><span style=\"color:%2;font-weight:bold;\">%3</span></td><td>%4</td><td>%5:%6</td></tr>")
                 .arg(i + 1).arg(f.severity == Severity::Medium ? QStringLiteral("#F9A825") : Severity::color(f.severity),
                                 Severity::toString(f.severity), esc(f.title), esc(f.relPath))
                 .arg(f.line);
    }
    h += QStringLiteral("</table>");

    // Details
    h += QStringLiteral("<h2 style=\"color:#1A237E;\">4. Details and fixes</h2>");
    for (int i = 0; i < findings.size(); ++i) {
        const Finding &f = findings.at(i);
        h += QStringLiteral("<table width=\"100%\" cellpadding=\"6\" cellspacing=\"0\" bgcolor=\"#FAFAFA\" style=\"border-left:4px solid %1;\">"
                            "<tr><td><span style=\"font-size:11pt;font-weight:bold;\">%2. %3</span><br/>"
                            "<span style=\"color:%1;font-weight:bold;\">%4</span> &nbsp;·&nbsp; %5 &nbsp;·&nbsp; %6 &nbsp;·&nbsp; %7 &nbsp;·&nbsp; %8 &nbsp;·&nbsp; confidence %9</td></tr></table>")
                 .arg(f.severity == Severity::Medium ? QStringLiteral("#F9A825") : Severity::color(f.severity))
                 .arg(i + 1)
                 .arg(esc(f.title), Severity::toString(f.severity), esc(f.ruleId), esc(f.category),
                      esc(f.masvs), esc(f.cwe), esc(f.confidence));
        h += QStringLiteral("<p><b>Location:</b> %1, line %2%3</p>").arg(esc(f.relPath)).arg(f.line)
                 .arg(f.likelyLibrary ? QStringLiteral(" (likely library code)") : QString());
        if (!f.snippet.isEmpty())
            h += codeBlock(f.snippet, QStringLiteral("#FFEBEE"), QStringLiteral("Affected code"));
        if (!f.trace.isEmpty())
            h += QStringLiteral("<p><b>Data flow:</b> %1</p>").arg(esc(f.trace));
        h += QStringLiteral("<p><b>Why it matters:</b> %1</p>").arg(esc(f.description));
        h += QStringLiteral("<p><b>Recommendation:</b> %1</p>").arg(esc(f.recommendation));
        if (!f.fixedLine.isEmpty())
            h += codeBlock(f.fixedLine, QStringLiteral("#E8F5E9"), QStringLiteral("Suggested replacement for the affected line"));
        if (!f.fixCode.isEmpty())
            h += codeBlock(f.fixCode, QStringLiteral("#F1F8E9"), QStringLiteral("Secure reference implementation"));
        const QString ai = aiNotes.value(f.key());
        if (!ai.isEmpty())
            h += codeBlock(ai, QStringLiteral("#E3F2FD"), QStringLiteral("AI review (local model)"));
        h += QStringLiteral("<br/>");
    }
    h += QStringLiteral("<hr/><p style=\"color:#757575;font-size:8pt;\">Generated offline by WalletChecker %1. Static analysis cannot prove the "
                        "absence of vulnerabilities; findings marked medium/low confidence should be verified manually. "
                        "Mapping: OWASP MASVS v2, CWE.</p></body></html>").arg(esc(meta.appVersion));
    return h;
}

bool ReportExporter::exportPdf(const QString &path, const ReportMeta &meta, const FindingList &findings,
                               const QHash<QString, QString> &aiNotes, QString *error)
{
    QPdfWriter writer(path);
    writer.setPageSize(QPageSize(QPageSize::A4));
    writer.setPageMargins(QMarginsF(14, 14, 14, 14), QPageLayout::Millimeter);
    writer.setResolution(110);
    writer.setTitle(QStringLiteral("WalletChecker report - %1").arg(meta.projectName));
    writer.setCreator(QStringLiteral("WalletChecker"));

    QTextDocument doc;
    doc.setDocumentMargin(0);
    doc.setHtml(buildHtml(meta, findings, aiNotes));
    doc.setPageSize(QSizeF(writer.width(), writer.height()));
    doc.print(&writer);
    QFile check(path);
    if (!check.exists() || check.size() == 0) {
        if (error)
            *error = QStringLiteral("Could not write PDF to %1").arg(path);
        return false;
    }
    return true;
}

bool ReportExporter::exportHtml(const QString &path, const ReportMeta &meta, const FindingList &findings,
                                const QHash<QString, QString> &aiNotes, QString *error)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error) *error = f.errorString();
        return false;
    }
    f.write(buildHtml(meta, findings, aiNotes).toUtf8());
    if (!f.commit()) {
        if (error) *error = f.errorString();
        return false;
    }
    return true;
}

bool ReportExporter::exportJson(const QString &path, const ReportMeta &meta, const FindingList &findings,
                                const QHash<QString, QString> &aiNotes, QString *error)
{
    QJsonObject root;
    QJsonObject m;
    m[QStringLiteral("project")] = meta.projectName;
    m[QStringLiteral("sourceKind")] = meta.sourceKind;
    m[QStringLiteral("sourcePath")] = meta.sourcePath;
    m[QStringLiteral("package")] = meta.packageName;
    m[QStringLiteral("minSdk")] = meta.minSdk;
    m[QStringLiteral("targetSdk")] = meta.targetSdk;
    m[QStringLiteral("score")] = meta.protection.packed ? QJsonValue() : QJsonValue(meta.score);
    m[QStringLiteral("grade")] = meta.grade;
    m[QStringLiteral("filesScanned")] = meta.filesScanned;
    m[QStringLiteral("linesScanned")] = double(meta.linesScanned);
    m[QStringLiteral("durationMs")] = double(meta.durationMs);
    m[QStringLiteral("rulesVersion")] = meta.rulesVersion;
    m[QStringLiteral("generated")] = QDateTime::currentDateTime().toString(Qt::ISODate);
    const ProtectionInfo &p = meta.protection;
    QJsonObject prot;
    prot[QStringLiteral("level")] = p.level();
    prot[QStringLiteral("codeHidden")] = p.packed;
    prot[QStringLiteral("obfuscated")] = p.obfuscated;
    prot[QStringLiteral("encryptedStrings")] = p.encryptedStrings;
    prot[QStringLiteral("namesRestored")] = p.namesRestored;
    prot[QStringLiteral("product")] = p.product;
    prot[QStringLiteral("evidence")] = QJsonArray::fromStringList(p.evidence);
    m[QStringLiteral("protection")] = prot;
    m[QStringLiteral("warnings")] = QJsonArray::fromStringList(meta.warnings);
    root[QStringLiteral("meta")] = m;
    QJsonArray arr;
    for (int i = 0; i < findings.size(); ++i) {
        QJsonObject o = QJsonObject::fromVariantMap(findings.at(i).toMap());
        const QString ai = aiNotes.value(findings.at(i).key());
        if (!ai.isEmpty())
            o[QStringLiteral("aiReview")] = ai;
        arr << o;
    }
    root[QStringLiteral("findings")] = arr;
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (error) *error = f.errorString();
        return false;
    }
    f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!f.commit()) {
        if (error) *error = f.errorString();
        return false;
    }
    return true;
}
