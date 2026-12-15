#include "Scanner.h"

#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMutex>
#include <QTextCodec>
#include <QThreadPool>
#include <QtConcurrent/QtConcurrentMap>

Scanner::Scanner(const RuleEngine &engine, bool includeTests)
    : m_engine(engine), m_includeTests(includeTests)
{
}

QString Scanner::readText(const QString &path, qint64 maxBytes, bool *tooLarge)
{
    QFile f(path);
    if (tooLarge)
        *tooLarge = false;
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    if (maxBytes > 0 && f.size() > maxBytes) {
        if (tooLarge)
            *tooLarge = true;
        return QString();
    }
    const QByteArray data = f.readAll();
    // Skip binary files (e.g. compiled AXML manifests) quickly.
    const int probe = qMin(data.size(), 4096);
    for (int i = 0; i < probe; ++i) {
        if (data.at(i) == '\0')
            return QString();
    }
    QTextCodec::ConverterState state;
    QTextCodec *utf8 = QTextCodec::codecForName("UTF-8");
    const QString text = utf8->toUnicode(data.constData(), data.size(), &state);
    if (state.invalidChars > 0)
        return QString::fromLatin1(data);
    return text;
}

ScanSummary Scanner::scan(const QString &root, const std::atomic<bool> *cancel, ProgressFn progress) const
{
    QElapsedTimer timer;
    timer.start();
    ScanSummary summary;
    const QDir rootDir(root);

    // 1. Collect files.
    QStringList files;
    QStringList manifests;
    QDirIterator it(root, QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString abs = it.next();
        QString rel = rootDir.relativeFilePath(abs);
        if (m_engine.isIgnored(rel, m_includeTests))
            continue;
        if (!m_engine.isScannable(rel))
            continue;
        files << abs;
        if (it.fileName() == QLatin1String("AndroidManifest.xml"))
            manifests << abs;
        if (cancel && cancel->load())
            return summary;
    }

    // 2. Scan files in parallel.
    const qint64 maxBytes = qint64(m_engine.maxFileSizeKb()) * 1024;
    std::atomic<int> done(0);
    std::atomic<int> skipped(0);
    std::atomic<qint64> lines(0);
    const int total = files.size();
    QMutex progressMutex;
    const RuleEngine &engine = m_engine;

    std::function<FileScanResult(const QString &)> work =
        [&](const QString &abs) -> FileScanResult {
        FileScanResult r;
        if (cancel && cancel->load())
            return r;
        bool tooLarge = false;
        const QString content = readText(abs, maxBytes, &tooLarge);
        if (content.isEmpty()) {
            ++skipped;
        } else {
            lines += content.count(QLatin1Char('\n')) + 1;
            r = engine.scanFile(abs, rootDir.relativeFilePath(abs), content);
        }
        const int d = ++done;
        if (progress && (d % 25 == 0 || d == total)) {
            QMutexLocker lock(&progressMutex);
            progress(d, total, rootDir.relativeFilePath(abs));
        }
        return r;
    };
    const QList<FileScanResult> results = QtConcurrent::blockingMapped<QList<FileScanResult> >(files, work);
    if (cancel && cancel->load())
        return summary;

    // 3. Manifest analysis. Prefer the main manifest (src/main or decoded resources).
    QString primaryManifest;
    for (int i = 0; i < manifests.size(); ++i) {
        const QString rel = rootDir.relativeFilePath(manifests.at(i));
        if (rel.contains(QLatin1String("src/main/")) || rel.startsWith(QLatin1String("resources/"))
            || rel == QLatin1String("AndroidManifest.xml")) {
            if (primaryManifest.isEmpty() || rel.size() < rootDir.relativeFilePath(primaryManifest).size())
                primaryManifest = manifests.at(i);
        }
    }
    if (primaryManifest.isEmpty() && !manifests.isEmpty())
        primaryManifest = manifests.first();

    QVector<FileScanResult> all = results.toVector();
    ManifestAnalyzer analyzer;
    for (int i = 0; i < manifests.size(); ++i) {
        const QString rel = rootDir.relativeFilePath(manifests.at(i));
        ManifestAnalyzer::Info info;
        FileScanResult r;
        r.findings = analyzer.analyze(manifests.at(i), rel, &info);
        if (manifests.at(i) == primaryManifest) {
            summary.manifest = info;
            summary.manifestRelPath = rel;
        }
        all.append(r);
    }

    // 4. Merge, apply project-level rules anchored on the primary manifest.
    const QString anchorAbs = primaryManifest.isEmpty() ? root : primaryManifest;
    const QString anchorRel = primaryManifest.isEmpty() ? QStringLiteral(".") : rootDir.relativeFilePath(primaryManifest);
    if (primaryManifest.isEmpty()) {
        summary.warnings << QStringLiteral("No AndroidManifest.xml found: project-wide checks (pinning, root detection, "
                                           "obfuscation) are skipped.");
        // Without a manifest we cannot tell if this is an app at all, so drop project rules.
        RuleEngine dummy;
        Q_UNUSED(dummy);
    }
    FindingList merged = m_engine.finalize(all, anchorAbs, anchorRel,
                                           primaryManifest.isEmpty() ? 0 : summary.manifest.applicationLine);
    if (primaryManifest.isEmpty()) {
        FindingList filtered;
        for (int i = 0; i < merged.size(); ++i)
            if (!merged.at(i).snippet.startsWith(QLatin1String("(project-wide check")))
                filtered.append(merged.at(i));
        merged = filtered;
    }

    summary.findings = merged;
    summary.filesScanned = total - skipped.load();
    summary.filesSkipped = skipped.load();
    summary.linesScanned = lines.load();
    summary.durationMs = timer.elapsed();
    return summary;
}
