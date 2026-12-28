#ifndef PROJECTIMPORTER_H
#define PROJECTIMPORTER_H

#include <QObject>
#include <QProcess>
#include <QString>
#include <atomic>

// Turns a user selection (source folder, ZIP of sources, or APK/AAB/XAPK) into a
// directory of readable source code. APKs are decompiled offline with the bundled jadx.
class ProjectImporter : public QObject
{
    Q_OBJECT
public:
    explicit ProjectImporter(QObject *parent = 0);
    ~ProjectImporter();

    void setJavaPath(const QString &p) { m_javaPath = p; }
    void setJadxJar(const QString &p) { m_jadxJar = p; }
    void setJavaHeap(const QString &h) { m_javaHeap = h; }
    // ProGuard/R8 mapping.txt of the scanned build; empty = look for one next to the APK.
    void setMappingFile(const QString &p) { m_mappingFile = p; }
    QString packagePath() const { return m_jadxApk; }   // decompiled APK/AAB, empty for source input
    bool mappingUsed() const { return m_mappingUsed; }

    void start(const QString &inputPath);
    void cancel();
    bool isRunning() const { return m_running; }

    static QString detectKind(const QString &path);   // folder | zip | apk | unknown
    static QString workspaceRoot();

signals:
    void progress(const QString &message, double fraction);   // fraction < 0 = indeterminate
    void finished(bool ok, const QString &sourceRoot, const QString &kind,
                  const QString &displayName, const QString &error);

private slots:
    void onJadxOutput();
    void onJadxFinished(int exitCode, QProcess::ExitStatus status);
    void onJadxError(QProcess::ProcessError error);

private:
    void handleZip(const QString &zipPath);
    void startJadx(const QString &apkPath, const QString &outDir, bool lowMemoryRetry);
    void fail(const QString &error);
    void succeed(const QString &root);
    static QString findMapping(const QString &apkPath);
    static QString findSourceRoot(const QString &dir);
    static QString findPackage(const QString &dir, const QStringList &suffixes);
    QString newWorkspace(const QString &baseName) const;

    QString m_input;
    QString m_kind;
    QString m_displayName;
    QString m_javaPath;
    QString m_jadxJar;
    QString m_javaHeap;
    QString m_mappingFile;
    bool m_mappingUsed = false;
    QString m_jadxOut;
    QString m_jadxApk;
    QString m_jadxLog;
    bool m_lowMemoryRetried = false;
    QProcess *m_proc = 0;
    bool m_running = false;
    std::atomic<bool> m_cancel;
};

#endif // PROJECTIMPORTER_H
