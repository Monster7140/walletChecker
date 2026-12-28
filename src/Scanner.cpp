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

ScanSummary Scanner::scan(const QString &root, const std::atomic<bool> *cancel, ProgressFn progress,
                          const QString &packagePath, bool namesRestored) const
{
    QElapsedTimer timer;
    timer.start();
    ScanSummary summary;
    const QDir rootDir(root);

    // 1. Collect files.
    QStringList files;
    QStringList manifests;
    QStringList sourceFiles;        // decompiled classes, known libraries included
    QSet<QString> libraryFiles;
    QDirIterator it(root, QDir::Files | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString abs = it.next();
        QString rel = rootDir.relativeFilePath(abs);
        const bool ignored = m_engine.isIgnored(rel, m_includeTests);
        if (!packagePath.isEmpty() && rel.endsWith(QLatin1String(".java"))) {
            sourceFiles << rel;
            if (ignored)
                libraryFiles.insert(rel);
        }
        if (ignored)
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

    // 2a. Cross-file data flow: summarise which tainted values each file passes to methods
    //     declared in other files, then feed them in as parameter taints (two rounds = two hops).
    ExternalTaints external;
    if (engine.hasFlowRules()) {
        QStringList codeFiles;
        for (int i = 0; i < files.size(); ++i) {
            const QString lang = RuleEngine::languageForPath(files.at(i));
            if (lang == QLatin1String("java") || lang == QLatin1String("kotlin"))
                codeFiles << files.at(i);
        }
        for (int round = 0; round < 2 && !codeFiles.isEmpty(); ++round) {
            const ExternalTaints current = external;
            std::function<FlowSummary(const QString &)> summarize = [&](const QString &abs) -> FlowSummary {
                if (cancel && cancel->load())
                    return FlowSummary();
                const QString content = readText(abs, maxBytes);
                if (content.isEmpty())
                    return FlowSummary();
                return engine.summarizeFlow(rootDir.relativeFilePath(abs), content, &current);
            };
            const QList<FlowSummary> sums = QtConcurrent::blockingMapped<QList<FlowSummary> >(codeFiles, summarize);
            if (cancel && cancel->load())
                return summary;
            QHash<QString, int> declCount;
            for (int i = 0; i < sums.size(); ++i) {
                for (int j = 0; j < sums.at(i).declared.size(); ++j)
                    ++declCount[sums.at(i).declared.at(j)];
            }
            ExternalTaints next;
            for (int i = 0; i < sums.size(); ++i) {
                for (ExternalTaints::const_iterator it = sums.at(i).outgoing.constBegin();
                     it != sums.at(i).outgoing.constEnd(); ++it) {
                    // only bind when exactly one project file declares the method: avoids
                    // attaching taint to unrelated methods that share a common name
                    if (declCount.value(it.key()) != 1)
                        continue;
                    QVector<ParamTaint> &dst = next[it.key()];
                    for (int k = 0; k < it->size(); ++k) {
                        const ParamTaint &pt = it->at(k);
                        bool merged = false;
                        for (int d = 0; d < dst.size(); ++d) {
                            if (dst[d].arg != pt.arg)
                                continue;
                            for (QMap<int, QString>::const_iterator ti = pt.trace.constBegin(); ti != pt.trace.constEnd(); ++ti) {
                                if (!dst[d].trace.contains(ti.key()))
                                    dst[d].trace.insert(ti.key(), ti.value());
                            }
                            dst[d].kinds |= pt.kinds;
                            merged = true;
                        }
                        if (!merged)
                            dst.append(pt);
                    }
                }
            }
            external = next;
        }
    }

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
            r = engine.scanFile(abs, rootDir.relativeFilePath(abs), content, &external);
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
        if (manifests.at(i) != primaryManifest) {
            // Library-module and flavor-overlay manifests are merged into the app manifest: an
            // attribute that is merely absent there is decided by the primary manifest, so only
            // explicit settings are reported for them.
            FindingList kept;
            for (int k = 0; k < r.findings.size(); ++k) {
                const Finding &f = r.findings.at(k);
                if (f.ruleId == QLatin1String("MAN-NO-NSC")
                    || (f.ruleId == QLatin1String("MAN-ALLOW-BACKUP") && f.title.contains(QLatin1String("not set"))))
                    continue;
                kept.append(f);
            }
            r.findings = kept;
        }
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

    // 5. Protected APKs: say what could not be seen, and do not claim that something is absent.
    if (!packagePath.isEmpty()) {
        const QStringList &components = summary.manifest.components;
        summary.protection = ProtectionDetector::detect(packagePath, root, sourceFiles, components,
                                                       libraryFiles, namesRestored);
        summary.warnings << summary.protection.warnings();
        QSet<QString> renamedLibrary;
        if (summary.protection.obfuscated && !summary.protection.packed)
            renamedLibrary = ProtectionDetector::renamedLibraryFiles(root, sourceFiles, summary.manifest.packageName,
                                                                     components, libraryFiles);
        FindingList kept;
        int library = 0;
        for (int i = 0; i < merged.size(); ++i) {
            Finding f = merged.at(i);
            if (summary.protection.absenceUnreliable() && f.snippet.startsWith(QLatin1String("(project-wide check")))
                continue;
            if (renamedLibrary.contains(f.relPath)) {
                f.likelyLibrary = true;
                f.confidence = QStringLiteral("low");
                ++library;
            }
            kept.append(f);
        }
        merged = kept;
        if (library > 0)
            summary.warnings << QStringLiteral("%1 findings are probably in third-party libraries whose names were changed. They are marked "
                                               "\"likely library\" and do not lower the score.").arg(library);
    }

    summary.findings = merged;
    summary.filesScanned = total - skipped.load();
    summary.filesSkipped = skipped.load();
    summary.linesScanned = lines.load();
    summary.durationMs = timer.elapsed();
    return summary;
}
