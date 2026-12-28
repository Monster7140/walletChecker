#ifndef ANALYSISCONTROLLER_H
#define ANALYSISCONTROLLER_H

#include "FindingsModel.h"
#include "ReportExporter.h"
#include "RuleEngine.h"
#include "Scanner.h"

#include <QFutureWatcher>
#include <QHash>
#include <QObject>
#include <QStringList>
#include <QVariantMap>
#include <atomic>

class LlmClient;
class ProjectImporter;

class AnalysisController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(FindingsModel *findings READ findings CONSTANT)
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(QString phase READ phase NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY progressChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QStringList log READ log NOTIFY progressChanged)
    Q_PROPERTY(bool hasResults READ hasResults NOTIFY resultsChanged)
    Q_PROPERTY(QString projectName READ projectName NOTIFY resultsChanged)
    Q_PROPERTY(QString sourceKind READ sourceKind NOTIFY resultsChanged)
    Q_PROPERTY(QString sourcePath READ sourcePath NOTIFY resultsChanged)
    Q_PROPERTY(QString projectRoot READ projectRoot NOTIFY resultsChanged)
    Q_PROPERTY(QVariantMap summary READ summary NOTIFY resultsChanged)
    Q_PROPERTY(QStringList warnings READ warnings NOTIFY resultsChanged)
    Q_PROPERTY(QStringList recentProjects READ recentProjects NOTIFY recentChanged)
    Q_PROPERTY(int rulesCount READ rulesCount NOTIFY rulesChanged)
    Q_PROPERTY(QString rulesVersion READ rulesVersion NOTIFY rulesChanged)
    Q_PROPERTY(QString rulesPath READ rulesPath NOTIFY rulesChanged)
    Q_PROPERTY(bool includeTests READ includeTests WRITE setIncludeTests NOTIFY settingsChanged)
    Q_PROPERTY(QString javaHeap READ javaHeap WRITE setJavaHeap NOTIFY settingsChanged)
    Q_PROPERTY(QString javaPath READ javaPath WRITE setJavaPath NOTIFY settingsChanged)
    Q_PROPERTY(QString jadxJar READ jadxJar WRITE setJadxJar NOTIFY settingsChanged)
    Q_PROPERTY(QString detectedJava READ detectedJava NOTIFY settingsChanged)
    Q_PROPERTY(QString detectedJadx READ detectedJadx NOTIFY settingsChanged)
    Q_PROPERTY(bool triageRunning READ triageRunning NOTIFY triageChanged)
    Q_PROPERTY(int triageDone READ triageDone NOTIFY triageChanged)
    Q_PROPERTY(int triageTotal READ triageTotal NOTIFY triageChanged)
    Q_PROPERTY(QString appVersion READ appVersion CONSTANT)
    Q_PROPERTY(bool canApplyFix READ canApplyFix NOTIFY resultsChanged)

public:
    AnalysisController(LlmClient *llm, QObject *parent = 0);
    ~AnalysisController();

    FindingsModel *findings() { return &m_model; }
    bool busy() const { return m_phase == QLatin1String("importing") || m_phase == QLatin1String("scanning"); }
    QString phase() const { return m_phase; }
    QString statusText() const { return m_status; }
    double progress() const { return m_progress; }
    QStringList log() const { return m_log; }
    bool hasResults() const { return m_hasResults; }
    QString projectName() const { return m_meta.projectName; }
    QString sourceKind() const { return m_meta.sourceKind; }
    QString sourcePath() const { return m_meta.sourcePath; }
    QString projectRoot() const { return m_root; }
    QVariantMap summary() const;
    QStringList warnings() const { return m_warnings; }
    QStringList recentProjects() const;
    int rulesCount() const { return m_engine.rules().size(); }
    QString rulesVersion() const { return m_engine.version(); }
    QString rulesPath() const { return m_rulesPath; }
    bool includeTests() const { return m_includeTests; }
    void setIncludeTests(bool v);
    QString javaHeap() const { return m_javaHeap; }
    void setJavaHeap(const QString &v);
    QString javaPath() const { return m_javaPath; }
    void setJavaPath(const QString &v);
    QString jadxJar() const { return m_jadxJar; }
    void setJadxJar(const QString &v);
    QString detectedJava() const;
    QString detectedJadx() const;
    bool triageRunning() const { return !m_triageQueue.isEmpty() || !m_triageCurrentKey.isEmpty(); }
    int triageDone() const { return m_triageDone; }
    int triageTotal() const { return m_triageTotal; }
    QString appVersion() const;

    Q_INVOKABLE void analyze(const QString &pathOrUrl);
    Q_INVOKABLE void rescan();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE bool reloadRules();
    Q_INVOKABLE void clearRecent();

    // Code view helpers
    Q_INVOKABLE QStringList highlightedFile(const QString &absPath, const QString &language);
    Q_INVOKABLE QString highlight(const QString &code, const QString &language);
    Q_INVOKABLE QVariantMap context(int sourceIndex, int radius);
    Q_INVOKABLE QVariantList ruleFixDiff(int sourceIndex);
    Q_INVOKABLE QVariantList diff(const QString &before, const QString &after);

    // Local AI
    Q_INVOKABLE void aiReview(int sourceIndex);
    Q_INVOKABLE QVariantMap aiResult(int sourceIndex) const;
    Q_INVOKABLE void triage(int maxSeverity);
    Q_INVOKABLE void stopTriage();

    // Actions
    bool canApplyFix() const { return m_meta.sourceKind == QLatin1String("folder"); }
    Q_INVOKABLE QString applyFix(int sourceIndex, const QString &replacementCode, bool wholeContext);
    Q_INVOKABLE void copyText(const QString &text);
    Q_INVOKABLE void setSuppressed(int row, bool suppressed);
    Q_INVOKABLE QString exportReport(const QString &pathOrUrl, const QString &format);
    Q_INVOKABLE QString defaultReportName(const QString &ext) const;
    Q_INVOKABLE void openPath(const QString &path);
    Q_INVOKABLE QString toLocalPath(const QString &pathOrUrl) const;

    // Headless/CLI
    void setMappingFile(const QString &path) { m_mappingFile = path; }
    bool runBlocking(const QString &input, QString *error);
    const ReportMeta &meta() const { return m_meta; }
    FindingList currentFindings() const { return m_model.visibleFindings(false); }
    QHash<QString, QString> aiNotesText() const;

signals:
    void stateChanged();
    void progressChanged();
    void resultsChanged();
    void recentChanged();
    void rulesChanged();
    void settingsChanged();
    void triageChanged();
    void analysisFinished(bool ok, const QString &error);
    void aiUpdated(int sourceIndex);
    void toast(const QString &message);

private slots:
    void onImportProgress(const QString &message, double fraction);
    void onImportFinished(bool ok, const QString &root, const QString &kind, const QString &name, const QString &error);
    void onScanFinished();
    void reportScanProgress(const QString &message, double fraction);
    void onAiChunk(const QString &tag, const QString &text, const QString &full);
    void onAiCompleted(const QString &tag, const QString &full);
    void onAiFailed(const QString &tag, const QString &error);

private:
    void setPhase(const QString &p);
    void setProgress(const QString &status, double progress);
    void addLog(const QString &line);
    void startScan();
    void computeScore();
    void addRecent(const QString &path);
    void loadSuppressions();
    void saveSuppressions();
    QVariantMap parseAi(int sourceIndex, const QString &text, bool done) const;
    void nextTriage();
    int sourceIndexForKey(const QString &key) const;

    LlmClient *m_llm;
    ProjectImporter *m_importer;
    RuleEngine m_engine;
    FindingsModel m_model;
    QFutureWatcher<ScanSummary> m_scanWatcher;
    std::atomic<bool> m_cancel;

    QString m_phase;
    QString m_status;
    double m_progress = 0;
    QStringList m_log;
    bool m_hasResults = false;
    QString m_root;
    QString m_input;
    QString m_rulesPath;
    QStringList m_warnings;
    ReportMeta m_meta;
    ScanSummary m_last;
    bool m_includeTests = false;
    QString m_javaHeap;
    QString m_javaPath;
    QString m_jadxJar;
    QString m_mappingFile;

    QHash<QString, QString> m_aiText;     // finding key -> raw AI answer
    QHash<QString, bool> m_aiDone;
    QHash<QString, QString> m_fileCacheKeys;
    QList<QPair<QString, QStringList> > m_fileCache;

    QStringList m_triageQueue;            // finding keys
    QString m_triageCurrentKey;
    int m_triageDone = 0;
    int m_triageTotal = 0;
    bool m_cliMode = false;
};

#endif // ANALYSISCONTROLLER_H
