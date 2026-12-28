#include "ProjectImporter.h"

#include "ToolLocator.h"
#include "ZipExtractor.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QThread>
#include <QtConcurrent/QtConcurrentRun>

ProjectImporter::ProjectImporter(QObject *parent)
    : QObject(parent), m_javaHeap(QStringLiteral("4g")), m_cancel(false)
{
}

ProjectImporter::~ProjectImporter()
{
    if (m_proc) {
        m_proc->kill();
        m_proc->waitForFinished(3000);
    }
}

QString ProjectImporter::detectKind(const QString &path)
{
    QFileInfo fi(path);
    if (fi.isDir())
        return QStringLiteral("folder");
    const QString s = fi.suffix().toLower();
    if (s == QLatin1String("apk") || s == QLatin1String("aab") || s == QLatin1String("xapk")
        || s == QLatin1String("apks") || s == QLatin1String("apkm"))
        return s == QLatin1String("apk") || s == QLatin1String("aab") ? QStringLiteral("apk") : QStringLiteral("zip");
    if (s == QLatin1String("zip") || s == QLatin1String("jar"))
        return QStringLiteral("zip");
    return QStringLiteral("unknown");
}

QString ProjectImporter::workspaceRoot()
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    if (base.isEmpty())
        base = QDir::tempPath() + QStringLiteral("/WalletChecker");
    return base + QStringLiteral("/workspaces");
}

QString ProjectImporter::newWorkspace(const QString &baseName) const
{
    QString safe = baseName;
    safe.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._-]")), QStringLiteral("_"));
    const QString dir = workspaceRoot() + QLatin1Char('/') + safe + QLatin1Char('-')
                        + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    QDir().mkpath(dir);
    return dir;
}

void ProjectImporter::start(const QString &inputPath)
{
    if (m_running)
        return;
    m_cancel = false;
    m_running = true;
    m_lowMemoryRetried = false;
    m_jadxApk.clear();
    m_mappingUsed = false;
    m_input = QDir::cleanPath(inputPath);
    m_kind = detectKind(m_input);
    m_displayName = QFileInfo(m_input).fileName();

    if (m_kind == QLatin1String("folder")) {
        emit progress(QStringLiteral("Using source folder %1").arg(m_input), 1.0);
        // A folder may itself contain only an APK (e.g. a download folder).
        const QString root = findSourceRoot(m_input);
        if (root.isEmpty()) {
            const QString apk = findPackage(m_input, QStringList() << QStringLiteral("*.apk") << QStringLiteral("*.aab"));
            if (!apk.isEmpty()) {
                m_kind = QStringLiteral("apk");
                startJadx(apk, newWorkspace(QFileInfo(apk).completeBaseName()) + QStringLiteral("/decompiled"), false);
                return;
            }
        }
        succeed(root.isEmpty() ? m_input : root);
    } else if (m_kind == QLatin1String("zip")) {
        handleZip(m_input);
    } else if (m_kind == QLatin1String("apk")) {
        startJadx(m_input, newWorkspace(QFileInfo(m_input).completeBaseName()) + QStringLiteral("/decompiled"), false);
    } else {
        fail(QStringLiteral("Unsupported input. Choose a source folder, a .zip of the project, or an .apk/.aab/.xapk file."));
    }
}

void ProjectImporter::cancel()
{
    m_cancel = true;
    if (m_proc)
        m_proc->kill();
}

void ProjectImporter::handleZip(const QString &zipPath)
{
    const QString ws = newWorkspace(QFileInfo(zipPath).completeBaseName());
    const QString dest = ws + QStringLiteral("/extracted");
    emit progress(QStringLiteral("Extracting %1 …").arg(QFileInfo(zipPath).fileName()), -1);

    struct Result { bool ok; QString error; QStringList skipped; };
    std::atomic<bool> *cancelFlag = &m_cancel;
    QFutureWatcher<Result> *w = new QFutureWatcher<Result>(this);
    connect(w, &QFutureWatcher<Result>::finished, this, [this, w, dest, ws]() {
        const Result r = w->result();
        w->deleteLater();
        if (!r.ok) {
            fail(r.error);
            return;
        }
        if (!r.skipped.isEmpty())
            emit progress(QStringLiteral("Skipped %1 unsafe archive entries (path traversal / write errors)")
                              .arg(r.skipped.size()), 1.0);
        const QString root = findSourceRoot(dest);
        if (root.isEmpty()) {
            // XAPK / APKS bundles or a zip that just contains an APK.
            const QString apk = findPackage(dest, QStringList() << QStringLiteral("base.apk")
                                                                << QStringLiteral("*.apk") << QStringLiteral("*.aab"));
            if (!apk.isEmpty()) {
                m_kind = QStringLiteral("apk");
                startJadx(apk, ws + QStringLiteral("/decompiled"), false);
                return;
            }
        }
        succeed(root.isEmpty() ? dest : root);
    });
    w->setFuture(QtConcurrent::run([zipPath, dest, cancelFlag]() {
        Result r;
        r.ok = ZipExtractor::extract(zipPath, dest, &r.error, &r.skipped, cancelFlag);
        return r;
    }));
}

// app-release.apk: app-release.mapping.txt, app-release-mapping.txt, then mapping.txt in the same folder.
QString ProjectImporter::findMapping(const QString &apkPath)
{
    const QFileInfo apk(apkPath);
    const QStringList names = QStringList() << apk.completeBaseName() + QStringLiteral(".mapping.txt")
                                            << apk.completeBaseName() + QStringLiteral("-mapping.txt")
                                            << QStringLiteral("mapping.txt");
    for (int i = 0; i < names.size(); ++i) {
        const QString path = apk.absoluteDir().absoluteFilePath(names.at(i));
        if (QFileInfo(path).isFile())
            return path;
    }
    return QString();
}

void ProjectImporter::startJadx(const QString &apkPath, const QString &outDir, bool lowMemoryRetry)
{
    const QString java = ToolLocator::findJava(m_javaPath);
    const QString jar = ToolLocator::findJadxJar(m_jadxJar);
    if (java.isEmpty()) {
        fail(QStringLiteral("Java runtime not found. Run tools/fetch_tools.ps1 once (it installs a portable JRE into "
                            "tools/jre), or set the Java path in Settings."));
        return;
    }
    if (jar.isEmpty()) {
        fail(QStringLiteral("jadx decompiler not found. Run tools/fetch_tools.ps1 once (it installs jadx into tools/jadx), "
                            "or set the jadx jar path in Settings."));
        return;
    }
    m_jadxOut = outDir;
    m_jadxApk = apkPath;
    m_jadxLog.clear();
    QDir().mkpath(outDir);

    const QString heap = lowMemoryRetry ? QStringLiteral("1g") : m_javaHeap;
    const int threads = qMax(1, QThread::idealThreadCount() - 1);
    QStringList args;
    args << QStringLiteral("-Xmx%1").arg(heap)
         << QStringLiteral("-cp") << jar << QStringLiteral("jadx.cli.JadxCLI")
         << QStringLiteral("-d") << outDir
         << QStringLiteral("-j") << QString::number(threads)
         << QStringLiteral("--show-bad-code")
         << QStringLiteral("--log-level") << QStringLiteral("progress");
    const QString mapping = m_mappingFile.isEmpty() ? findMapping(apkPath) : m_mappingFile;
    m_mappingUsed = !mapping.isEmpty();
    if (m_mappingUsed) {
        args << QStringLiteral("--mappings-path") << mapping
             << QStringLiteral("-Prename-mappings.format=PROGUARD_FILE")
             << QStringLiteral("-Prename-mappings.invert=yes");
        emit progress(QStringLiteral("Restoring original names from %1").arg(mapping), -1);
    }
    args << apkPath;

    if (m_proc)
        m_proc->deleteLater();
    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::MergedChannels);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QFileInfo javaInfo(java);
    env.insert(QStringLiteral("JAVA_HOME"), QFileInfo(javaInfo.absolutePath()).absolutePath());
    m_proc->setProcessEnvironment(env);
    connect(m_proc, &QProcess::readyRead, this, &ProjectImporter::onJadxOutput);
    connect(m_proc, static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished),
            this, &ProjectImporter::onJadxFinished);
    connect(m_proc, &QProcess::errorOccurred, this, &ProjectImporter::onJadxError);
    emit progress(QStringLiteral("Decompiling %1 with jadx (offline) …").arg(QFileInfo(apkPath).fileName()), 0.0);
    m_proc->start(java, args);
}

void ProjectImporter::onJadxOutput()
{
    static const QRegularExpression pct(QStringLiteral("(\\d{1,3})%"));
    const QString out = QString::fromLocal8Bit(m_proc->readAll());
    m_jadxLog += out;
    if (m_jadxLog.size() > 200000)
        m_jadxLog = m_jadxLog.right(100000);
    const QStringList lines = out.split(QRegularExpression(QStringLiteral("[\r\n]")), QString::SkipEmptyParts);
    if (lines.isEmpty())
        return;
    const QString last = lines.last().trimmed();
    QRegularExpressionMatch m;
    double frac = -1;
    QRegularExpressionMatchIterator it = pct.globalMatch(out);
    while (it.hasNext())
        m = it.next();
    if (m.hasMatch())
        frac = qBound(0, m.captured(1).toInt(), 100) / 100.0;
    emit progress(QStringLiteral("jadx: %1").arg(last.left(160)), frac);
}

void ProjectImporter::onJadxFinished(int exitCode, QProcess::ExitStatus status)
{
    if (m_cancel) {
        fail(QStringLiteral("Cancelled"));
        return;
    }
    const bool oom = m_jadxLog.contains(QLatin1String("OutOfMemoryError"))
                     || m_jadxLog.contains(QLatin1String("Could not reserve enough space"));
    if (oom && !m_lowMemoryRetried && m_javaHeap != QLatin1String("1g")) {
        m_lowMemoryRetried = true;
        emit progress(QStringLiteral("jadx ran out of memory, retrying with a 1 GB heap …"), -1);
        startJadx(m_jadxApk, m_jadxOut, true);
        return;
    }
    // jadx returns non-zero when some methods fail to decompile; the output is still usable.
    QDir src(m_jadxOut + QStringLiteral("/sources"));
    const bool haveSources = src.exists() && !src.entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty();
    if (!haveSources) {
        fail(QStringLiteral("jadx failed (exit %1%2). Last output:\n%3")
                 .arg(exitCode)
                 .arg(status == QProcess::CrashExit ? QStringLiteral(", crashed") : QString())
                 .arg(m_jadxLog.right(1500)));
        return;
    }
    if (exitCode != 0)
        emit progress(QStringLiteral("jadx finished with warnings (some methods could not be decompiled; "
                                     "they are shown as raw code)"), 1.0);
    succeed(m_jadxOut);
}

void ProjectImporter::onJadxError(QProcess::ProcessError error)
{
    if (error == QProcess::FailedToStart)
        fail(QStringLiteral("Could not start Java (%1). Check the Java path in Settings.").arg(m_proc->program()));
}

void ProjectImporter::fail(const QString &error)
{
    if (!m_running)
        return;
    m_running = false;
    emit finished(false, QString(), m_kind, m_displayName, error);
}

void ProjectImporter::succeed(const QString &root)
{
    if (!m_running)
        return;
    m_running = false;
    emit finished(true, root, m_kind, m_displayName, QString());
}

// Descends through single-directory wrappers (e.g. "MyApp-main/") to the real project root.
QString ProjectImporter::findSourceRoot(const QString &dir)
{
    QDirIterator it(dir, QStringList() << QStringLiteral("*.java") << QStringLiteral("*.kt")
                                       << QStringLiteral("AndroidManifest.xml") << QStringLiteral("*.gradle")
                                       << QStringLiteral("*.gradle.kts"),
                    QDir::Files, QDirIterator::Subdirectories);
    if (!it.hasNext())
        return QString();
    QString current = dir;
    for (int depth = 0; depth < 4; ++depth) {
        QDir d(current);
        const QStringList entries = d.entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);
        if (entries.size() == 1 && QFileInfo(d.absoluteFilePath(entries.first())).isDir())
            current = d.absoluteFilePath(entries.first());
        else
            break;
    }
    return current;
}

QString ProjectImporter::findPackage(const QString &dir, const QStringList &patterns)
{
    for (int p = 0; p < patterns.size(); ++p) {
        QDirIterator it(dir, QStringList() << patterns.at(p), QDir::Files, QDirIterator::Subdirectories);
        QString best;
        qint64 bestSize = -1;
        while (it.hasNext()) {
            it.next();
            // split APKs: prefer base.apk, otherwise the largest one
            if (it.fileInfo().size() > bestSize) {
                bestSize = it.fileInfo().size();
                best = it.filePath();
            }
        }
        if (!best.isEmpty())
            return best;
    }
    return QString();
}
