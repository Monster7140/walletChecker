#ifndef REPORTEXPORTER_H
#define REPORTEXPORTER_H

#include "Finding.h"
#include "ProtectionDetector.h"

#include <QHash>
#include <QString>

struct ReportMeta
{
    QString projectName;
    QString sourceKind;
    QString sourcePath;
    QString packageName;
    int minSdk = -1;
    int targetSdk = -1;
    int score = 0;
    QString grade;
    int filesScanned = 0;
    qint64 linesScanned = 0;
    qint64 durationMs = 0;
    QString rulesVersion;
    QString modelName;
    QString appVersion;
    ProtectionInfo protection;
    QStringList warnings;
};

class ReportExporter
{
public:
    static QString buildHtml(const ReportMeta &meta, const FindingList &findings,
                             const QHash<QString, QString> &aiNotes);
    static bool exportPdf(const QString &path, const ReportMeta &meta, const FindingList &findings,
                          const QHash<QString, QString> &aiNotes, QString *error);
    static bool exportJson(const QString &path, const ReportMeta &meta, const FindingList &findings,
                           const QHash<QString, QString> &aiNotes, QString *error);
    static bool exportHtml(const QString &path, const ReportMeta &meta, const FindingList &findings,
                           const QHash<QString, QString> &aiNotes, QString *error);
};

#endif // REPORTEXPORTER_H
