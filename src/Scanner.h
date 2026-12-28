#ifndef SCANNER_H
#define SCANNER_H

#include "Finding.h"
#include "ManifestAnalyzer.h"
#include "ProtectionDetector.h"
#include "RuleEngine.h"

#include <QObject>
#include <QStringList>
#include <atomic>
#include <functional>

struct ScanSummary
{
    FindingList findings;
    int filesScanned = 0;
    int filesSkipped = 0;
    qint64 linesScanned = 0;
    qint64 durationMs = 0;
    QString manifestRelPath;
    ManifestAnalyzer::Info manifest;
    ProtectionInfo protection;
    QStringList warnings;
};

// Runs the rule engine and the manifest analyzer over a source tree (blocking; call from a worker thread).
class Scanner
{
public:
    typedef std::function<void(int done, int total, const QString &current)> ProgressFn;

    Scanner(const RuleEngine &engine, bool includeTests);

    // `packagePath`: the APK/AAB that `root` was decompiled from, empty for source projects.
    ScanSummary scan(const QString &root, const std::atomic<bool> *cancel, ProgressFn progress,
                     const QString &packagePath = QString(), bool namesRestored = false) const;

    static QString readText(const QString &path, qint64 maxBytes, bool *tooLarge = 0);

private:
    const RuleEngine &m_engine;
    bool m_includeTests;
};

#endif // SCANNER_H
