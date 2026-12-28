#include "AnalysisController.h"

#include "CodeUtils.h"
#include "LlmClient.h"
#include "ProjectImporter.h"
#include "ToolLocator.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QPointer>
#include <QTime>
#include <QUrl>
#include <QtConcurrent/QtConcurrentRun>

#ifndef WALLETCHECKER_VERSION
#define WALLETCHECKER_VERSION "1.0.0"
#endif

namespace {
const int kAiRadius = 12;

QString tagKey(const QString &tag)
{
    return tag.section(QLatin1Char(':'), 1);
}
} // namespace

AnalysisController::AnalysisController(LlmClient *llm, QObject *parent)
    : QObject(parent), m_llm(llm), m_importer(new ProjectImporter(this)), m_cancel(false),
      m_phase(QStringLiteral("idle"))
{
    QSettings s;
    m_includeTests = s.value(QStringLiteral("scan/includeTests"), false).toBool();
    m_javaHeap = s.value(QStringLiteral("scan/javaHeap"), QStringLiteral("6g")).toString();
    m_javaPath = s.value(QStringLiteral("scan/javaPath")).toString();
    m_jadxJar = s.value(QStringLiteral("scan/jadxJar")).toString();

    connect(m_importer, &ProjectImporter::progress, this, &AnalysisController::onImportProgress);
    connect(m_importer, &ProjectImporter::finished, this, &AnalysisController::onImportFinished);
    connect(&m_scanWatcher, &QFutureWatcher<ScanSummary>::finished, this, &AnalysisController::onScanFinished);
    if (m_llm) {
        connect(m_llm, &LlmClient::chunk, this, &AnalysisController::onAiChunk);
        connect(m_llm, &LlmClient::completed, this, &AnalysisController::onAiCompleted);
        connect(m_llm, &LlmClient::failed, this, &AnalysisController::onAiFailed);
    }
    reloadRules();
}

AnalysisController::~AnalysisController()
{
    m_cancel = true;
    m_scanWatcher.waitForFinished();
}

QString AnalysisController::appVersion() const
{
    return QStringLiteral(WALLETCHECKER_VERSION);
}

bool AnalysisController::reloadRules()
{
    QString error;
    // External rules file (next to the exe) wins so rules can be updated without rebuilding.
    const QString external = ToolLocator::findRulesFile();
    bool ok = false;
    if (!external.isEmpty()) {
        ok = m_engine.loadFromFile(external, &error);
        if (ok)
            m_rulesPath = external;
        else
            addLog(QStringLiteral("External rules failed to load (%1), using built-in rules").arg(error));
    }
    if (!ok) {
        ok = m_engine.loadFromFile(QStringLiteral(":/rules/rules.json"), &error);
        m_rulesPath = QStringLiteral("built-in");
    }
    if (!ok)
        addLog(error);
    const QStringList w = m_engine.warnings();
    for (int i = 0; i < w.size(); ++i)
        addLog(w.at(i));
    emit rulesChanged();
    return ok;
}

void AnalysisController::setPhase(const QString &p)
{
    if (p == m_phase)
        return;
    m_phase = p;
    emit stateChanged();
}

void AnalysisController::setProgress(const QString &status, double progress)
{
    m_status = status;
    m_progress = progress;
    emit progressChanged();
}

void AnalysisController::addLog(const QString &line)
{
    m_log << QStringLiteral("[%1] %2").arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss")), line);
    if (m_log.size() > 300)
        m_log.removeFirst();
    if (m_cliMode)
        fprintf(stderr, "%s\n", qPrintable(line));
    emit progressChanged();
}

QString AnalysisController::toLocalPath(const QString &pathOrUrl) const
{
    if (pathOrUrl.startsWith(QLatin1String("file:")))
        return QUrl(pathOrUrl).toLocalFile();
    return pathOrUrl;
}

void AnalysisController::analyze(const QString &pathOrUrl)
{
    if (busy())
        return;
    const QString path = toLocalPath(pathOrUrl);
    if (!QFileInfo(path).exists()) {
        emit toast(QStringLiteral("Path not found: %1").arg(path));
        return;
    }
    m_input = path;
    m_cancel = false;
    m_log.clear();
    m_warnings.clear();
    m_aiText.clear();
    m_aiDone.clear();
    m_fileCache.clear();
    stopTriage();
    setPhase(QStringLiteral("importing"));
    setProgress(QStringLiteral("Preparing %1 …").arg(QFileInfo(path).fileName()), -1);
    addLog(QStringLiteral("Input: %1").arg(path));
    m_importer->setJavaHeap(m_javaHeap);
    m_importer->setJavaPath(m_javaPath);
    m_importer->setJadxJar(m_jadxJar);
    m_importer->setMappingFile(m_mappingFile);
    m_importer->start(path);
}

void AnalysisController::rescan()
{
    if (busy() || m_root.isEmpty())
        return;
    reloadRules();
    m_cancel = false;
    startScan();
}

void AnalysisController::cancel()
{
    m_cancel = true;
    m_importer->cancel();
    addLog(QStringLiteral("Cancel requested"));
}

void AnalysisController::onImportProgress(const QString &message, double fraction)
{
    setProgress(message, fraction);
    if (!message.startsWith(QLatin1String("jadx:")))
        addLog(message);
}

void AnalysisController::onImportFinished(bool ok, const QString &root, const QString &kind,
                                          const QString &name, const QString &error)
{
    if (!ok) {
        addLog(QStringLiteral("Import failed: %1").arg(error));
        setPhase(QStringLiteral("error"));
        setProgress(error, 0);
        emit analysisFinished(false, error);
        return;
    }
    m_root = root;
    m_meta = ReportMeta();
    m_meta.projectName = QFileInfo(m_input).completeBaseName().isEmpty() ? name : QFileInfo(m_input).completeBaseName();
    if (kind == QLatin1String("folder"))
        m_meta.projectName = QFileInfo(m_input).fileName();
    m_meta.sourceKind = kind;
    m_meta.sourcePath = m_input;
    addLog(QStringLiteral("Source root: %1").arg(root));
    addRecent(m_input);
    startScan();
}

void AnalysisController::startScan()
{
    setPhase(QStringLiteral("scanning"));
    setProgress(QStringLiteral("Scanning source files …"), 0);
    const QString root = m_root;
    const bool includeTests = m_includeTests;
    const QString package = m_importer->packagePath();
    const bool namesRestored = m_importer->mappingUsed();
    std::atomic<bool> *cancel = &m_cancel;
    const RuleEngine *engine = &m_engine;
    QPointer<AnalysisController> self(this);
    m_scanWatcher.setFuture(QtConcurrent::run([root, package, namesRestored, includeTests, cancel, engine, self]() {
        Scanner scanner(*engine, includeTests);
        return scanner.scan(root, cancel, [self](int done, int total, const QString &current) {
            if (!self)
                return;
            const double frac = total > 0 ? double(done) / total : 1.0;
            const QString msg = QStringLiteral("Scanning %1 / %2 · %3").arg(done).arg(total).arg(current);
            // Qt 5.9 compatible cross-thread call (functor overload of invokeMethod needs 5.10)
            QMetaObject::invokeMethod(self.data(), "reportScanProgress", Qt::QueuedConnection,
                                      Q_ARG(QString, msg), Q_ARG(double, frac));
        }, package, namesRestored);
    }));
}

void AnalysisController::reportScanProgress(const QString &message, double fraction)
{
    if (m_phase == QLatin1String("scanning"))
        setProgress(message, fraction);
}

void AnalysisController::onScanFinished()
{
    if (m_cancel) {
        setPhase(QStringLiteral("idle"));
        setProgress(QStringLiteral("Cancelled"), 0);
        emit analysisFinished(false, QStringLiteral("Cancelled"));
        return;
    }
    m_last = m_scanWatcher.result();
    m_warnings = m_last.warnings;
    m_meta.packageName = m_last.manifest.packageName;
    m_meta.minSdk = m_last.manifest.minSdk;
    m_meta.targetSdk = m_last.manifest.targetSdk;
    m_meta.filesScanned = m_last.filesScanned;
    m_meta.linesScanned = m_last.linesScanned;
    m_meta.durationMs = m_last.durationMs;
    m_meta.rulesVersion = QStringLiteral("%1 (%2 rules)").arg(m_engine.version()).arg(m_engine.rules().size());
    m_meta.appVersion = appVersion();
    if (m_last.filesScanned == 0)
        m_warnings << QStringLiteral("No Java/Kotlin/XML/Gradle files were found under %1").arg(m_root);

    m_meta.protection = m_last.protection;
    m_meta.warnings = m_warnings;

    m_model.setFindings(m_last.findings);
    loadSuppressions();
    computeScore();
    m_hasResults = true;
    addLog(QStringLiteral("Scan complete: %1 findings in %2 files (%3 ms)")
               .arg(m_last.findings.size()).arg(m_last.filesScanned).arg(m_last.durationMs));
    for (int i = 0; i < m_warnings.size(); ++i)
        addLog(m_warnings.at(i));
    setPhase(QStringLiteral("done"));
    setProgress(QStringLiteral("Analysis complete"), 1);
    emit resultsChanged();
    emit analysisFinished(true, QString());
}

void AnalysisController::computeScore()
{
    const FindingList f = m_model.visibleFindings(false);
    static const double weights[Severity::Count] = { 25, 10, 4, 1, 0 };
    QHash<QString, int> perRule;
    double penalty = 0;
    for (int i = 0; i < f.size(); ++i) {
        if (f.at(i).likelyLibrary || f.at(i).aiVerdict == QLatin1String("FALSE_POSITIVE"))
            continue;
        const int n = ++perRule[f.at(i).ruleId];
        // First occurrence of a rule counts fully, repeats add a little (max 3 repeats).
        if (n == 1)
            penalty += weights[f.at(i).severity];
        else if (n <= 4)
            penalty += weights[f.at(i).severity] * 0.25;
    }
    m_meta.score = qMax(0, int(100 - penalty + 0.5));
    const int s = m_meta.score;
    m_meta.grade = s >= 90 ? QStringLiteral("A") : s >= 75 ? QStringLiteral("B") : s >= 60 ? QStringLiteral("C")
                 : s >= 40 ? QStringLiteral("D") : QStringLiteral("F");
    if (m_meta.protection.packed) {   // a grade would describe the manifest only
        m_meta.score = 0;
        m_meta.grade = QStringLiteral("?");
    }
    m_meta.modelName = m_aiText.isEmpty() || !m_llm ? QString() : m_llm->modelName();
}

QVariantMap AnalysisController::summary() const
{
    QVariantMap m;
    m.insert(QStringLiteral("score"), m_meta.score);
    m.insert(QStringLiteral("grade"), m_meta.grade);
    m.insert(QStringLiteral("codeHidden"), m_meta.protection.packed);
    m.insert(QStringLiteral("filesScanned"), m_meta.filesScanned);
    m.insert(QStringLiteral("linesScanned"), double(m_meta.linesScanned));
    m.insert(QStringLiteral("durationMs"), double(m_meta.durationMs));
    m.insert(QStringLiteral("packageName"), m_meta.packageName);
    m.insert(QStringLiteral("minSdk"), m_meta.minSdk);
    m.insert(QStringLiteral("targetSdk"), m_meta.targetSdk);
    m.insert(QStringLiteral("activities"), m_last.manifest.activities);
    m.insert(QStringLiteral("services"), m_last.manifest.services);
    m.insert(QStringLiteral("receivers"), m_last.manifest.receivers);
    m.insert(QStringLiteral("providers"), m_last.manifest.providers);
    m.insert(QStringLiteral("permissions"), m_last.manifest.permissions.size());
    return m;
}

// ---------------------------------------------------------------- settings / recent

void AnalysisController::setIncludeTests(bool v)
{
    if (v == m_includeTests) return;
    m_includeTests = v;
    QSettings().setValue(QStringLiteral("scan/includeTests"), v);
    emit settingsChanged();
}

void AnalysisController::setJavaHeap(const QString &v)
{
    if (v == m_javaHeap) return;
    m_javaHeap = v;
    QSettings().setValue(QStringLiteral("scan/javaHeap"), v);
    emit settingsChanged();
}

void AnalysisController::setJavaPath(const QString &v)
{
    const QString p = toLocalPath(v);
    if (p == m_javaPath) return;
    m_javaPath = p;
    QSettings().setValue(QStringLiteral("scan/javaPath"), p);
    emit settingsChanged();
}

void AnalysisController::setJadxJar(const QString &v)
{
    const QString p = toLocalPath(v);
    if (p == m_jadxJar) return;
    m_jadxJar = p;
    QSettings().setValue(QStringLiteral("scan/jadxJar"), p);
    emit settingsChanged();
}

QString AnalysisController::detectedJava() const { return ToolLocator::findJava(m_javaPath); }
QString AnalysisController::detectedJadx() const { return ToolLocator::findJadxJar(m_jadxJar); }

QStringList AnalysisController::recentProjects() const
{
    QStringList list = QSettings().value(QStringLiteral("recent")).toStringList();
    QStringList existing;
    for (int i = 0; i < list.size(); ++i)
        if (QFileInfo(list.at(i)).exists())
            existing << list.at(i);
    return existing;
}

void AnalysisController::addRecent(const QString &path)
{
    QStringList list = QSettings().value(QStringLiteral("recent")).toStringList();
    list.removeAll(path);
    list.prepend(path);
    while (list.size() > 8)
        list.removeLast();
    QSettings().setValue(QStringLiteral("recent"), list);
    emit recentChanged();
}

void AnalysisController::clearRecent()
{
    QSettings().remove(QStringLiteral("recent"));
    emit recentChanged();
}

void AnalysisController::loadSuppressions()
{
    const QString id = QString::fromLatin1(QCryptographicHash::hash(m_input.toUtf8(), QCryptographicHash::Sha1).toHex());
    const QStringList keys = QSettings().value(QStringLiteral("suppressed/") + id).toStringList();
    QSet<QString> set;
    for (int i = 0; i < keys.size(); ++i)
        set.insert(keys.at(i));
    if (!set.isEmpty())
        m_model.applySuppressedKeys(set);
}

void AnalysisController::saveSuppressions()
{
    const QString id = QString::fromLatin1(QCryptographicHash::hash(m_input.toUtf8(), QCryptographicHash::Sha1).toHex());
    QStringList keys = m_model.suppressedKeys().toList();
    QSettings().setValue(QStringLiteral("suppressed/") + id, keys);
}

void AnalysisController::setSuppressed(int row, bool suppressed)
{
    m_model.setSuppressed(row, suppressed);
    saveSuppressions();
    computeScore();
    emit resultsChanged();
}

// ---------------------------------------------------------------- code view

QStringList AnalysisController::highlightedFile(const QString &absPath, const QString &language)
{
    for (int i = 0; i < m_fileCache.size(); ++i)
        if (m_fileCache.at(i).first == absPath)
            return m_fileCache.at(i).second;
    const QString text = Scanner::readText(absPath, 8 * 1024 * 1024);
    QStringList lines = text.split(QLatin1Char('\n'));
    bool inBlock = false;
    const QString lang = language.isEmpty() ? RuleEngine::languageForPath(absPath) : language;
    for (int i = 0; i < lines.size(); ++i) {
        QString l = lines.at(i);
        if (l.endsWith(QLatin1Char('\r')))
            l.chop(1);
        lines[i] = CodeUtils::highlightLine(l, lang, &inBlock);
    }
    m_fileCache.prepend(qMakePair(absPath, lines));
    while (m_fileCache.size() > 6)
        m_fileCache.removeLast();
    return lines;
}

QString AnalysisController::highlight(const QString &code, const QString &language)
{
    bool inBlock = false;
    return CodeUtils::highlightLine(code, language, &inBlock);
}

QVariantMap AnalysisController::context(int sourceIndex, int radius)
{
    QVariantMap m;
    const FindingList &all = m_model.allFindings();
    if (sourceIndex < 0 || sourceIndex >= all.size())
        return m;
    const Finding &f = all.at(sourceIndex);
    const QString text = Scanner::readText(f.filePath, 8 * 1024 * 1024);
    QStringList lines = text.split(QLatin1Char('\n'));
    for (int i = 0; i < lines.size(); ++i)
        if (lines.at(i).endsWith(QLatin1Char('\r')))
            lines[i].chop(1);
    const int first = qMax(1, f.line - radius);
    const int last = qMin(lines.size(), qMax(f.endLine, f.line) + radius);
    QStringList raw, numbered;
    for (int l = first; l <= last; ++l) {
        raw << lines.at(l - 1);
        const bool hit = l >= f.line && l <= qMax(f.line, f.endLine);
        numbered << QStringLiteral("%1%2 | %3").arg(hit ? QStringLiteral(">>") : QStringLiteral("  "))
                        .arg(l, 5).arg(lines.at(l - 1));
    }
    m.insert(QStringLiteral("start"), first);
    m.insert(QStringLiteral("end"), last);
    m.insert(QStringLiteral("raw"), raw.join(QLatin1Char('\n')));
    m.insert(QStringLiteral("numbered"), numbered.join(QLatin1Char('\n')));
    return m;
}

QVariantList AnalysisController::ruleFixDiff(int sourceIndex)
{
    const FindingList &all = m_model.allFindings();
    if (sourceIndex < 0 || sourceIndex >= all.size())
        return QVariantList();
    const Finding &f = all.at(sourceIndex);
    if (f.fixedLine.isEmpty())
        return QVariantList();
    return CodeUtils::diffLines(QStringList() << f.snippet, f.fixedLine.split(QLatin1Char('\n')));
}

QVariantList AnalysisController::diff(const QString &before, const QString &after)
{
    return CodeUtils::diffLines(before.split(QLatin1Char('\n')), after.split(QLatin1Char('\n')));
}

// ---------------------------------------------------------------- AI

int AnalysisController::sourceIndexForKey(const QString &key) const
{
    const FindingList &all = m_model.allFindings();
    for (int i = 0; i < all.size(); ++i)
        if (all.at(i).key() == key)
            return i;
    return -1;
}

void AnalysisController::aiReview(int sourceIndex)
{
    const FindingList &all = m_model.allFindings();
    if (!m_llm || sourceIndex < 0 || sourceIndex >= all.size())
        return;
    const Finding &f = all.at(sourceIndex);
    const QVariantMap ctx = context(sourceIndex, kAiRadius);
    QVariantMap fm = f.toMap();
    const QString prompt = LlmClient::buildFindingPrompt(fm, ctx.value(QStringLiteral("numbered")).toString(), f.language);
    m_aiText.insert(f.key(), QString());
    m_aiDone.insert(f.key(), false);
    emit aiUpdated(sourceIndex);
    m_llm->chat(QStringLiteral("review:") + f.key(), LlmClient::systemPrompt(), prompt, 1400, 0.1);
}

QVariantMap AnalysisController::parseAi(int sourceIndex, const QString &text, bool done) const
{
    QVariantMap m;
    m.insert(QStringLiteral("text"), text);
    m.insert(QStringLiteral("done"), done);
    static const QRegularExpression verdictRe(QStringLiteral("VERDICT:\\s*\\**\\s*(TRUE_POSITIVE|FALSE_POSITIVE)"));
    const QRegularExpressionMatch vm = verdictRe.match(text);
    m.insert(QStringLiteral("verdict"), vm.hasMatch() ? vm.captured(1) : QString());
    static const QRegularExpression riskRe(QStringLiteral("RISK:\\s*(.*?)(?:\\n\\s*FIX:|$)"), QRegularExpression::DotMatchesEverythingOption);
    const QRegularExpressionMatch rm = riskRe.match(text);
    m.insert(QStringLiteral("risk"), rm.hasMatch() ? rm.captured(1).trimmed() : QString());
    static const QRegularExpression notesRe(QStringLiteral("NOTES:\\s*(.*)$"), QRegularExpression::DotMatchesEverythingOption);
    const QRegularExpressionMatch nm = notesRe.match(text);
    m.insert(QStringLiteral("notes"), nm.hasMatch() ? nm.captured(1).trimmed() : QString());
    const int fixPos = text.indexOf(QLatin1String("FIX:"));
    QString code = CodeUtils::extractCodeBlock(fixPos >= 0 ? text.mid(fixPos) : text);
    if (code.endsWith(QLatin1Char('\n')))
        code.chop(1);
    m.insert(QStringLiteral("code"), code);
    if (!code.isEmpty() && sourceIndex >= 0) {
        QVariantMap ctx = const_cast<AnalysisController *>(this)->context(sourceIndex, kAiRadius);
        m.insert(QStringLiteral("contextStart"), ctx.value(QStringLiteral("start")));
        m.insert(QStringLiteral("diff"), CodeUtils::diffLines(ctx.value(QStringLiteral("raw")).toString().split(QLatin1Char('\n')),
                                                             code.split(QLatin1Char('\n'))));
    }
    return m;
}

QVariantMap AnalysisController::aiResult(int sourceIndex) const
{
    const FindingList &all = m_model.allFindings();
    if (sourceIndex < 0 || sourceIndex >= all.size())
        return QVariantMap();
    const QString key = all.at(sourceIndex).key();
    if (!m_aiText.contains(key))
        return QVariantMap();
    QVariantMap m = parseAi(sourceIndex, m_aiText.value(key), m_aiDone.value(key));
    m.insert(QStringLiteral("running"), !m_aiDone.value(key));
    return m;
}

void AnalysisController::onAiChunk(const QString &tag, const QString &, const QString &full)
{
    const QString key = tagKey(tag);
    m_aiText.insert(key, full);
    emit aiUpdated(sourceIndexForKey(key));
}

void AnalysisController::onAiCompleted(const QString &tag, const QString &full)
{
    const QString key = tagKey(tag);
    const int idx = sourceIndexForKey(key);
    m_aiText.insert(key, full);
    m_aiDone.insert(key, true);
    const QVariantMap parsed = parseAi(-1, full, true);
    if (idx >= 0)
        m_model.setAiVerdict(idx, parsed.value(QStringLiteral("verdict")).toString());
    computeScore();
    emit resultsChanged();
    emit aiUpdated(idx);
    if (tag.startsWith(QLatin1String("triage:"))) {
        m_triageCurrentKey.clear();
        ++m_triageDone;
        emit triageChanged();
        nextTriage();
    }
}

void AnalysisController::onAiFailed(const QString &tag, const QString &error)
{
    const QString key = tagKey(tag);
    m_aiText.insert(key, QStringLiteral("⚠ %1").arg(error));
    m_aiDone.insert(key, true);
    emit aiUpdated(sourceIndexForKey(key));
    emit toast(error);
    if (tag.startsWith(QLatin1String("triage:"))) {
        m_triageQueue.clear();
        m_triageCurrentKey.clear();
        emit triageChanged();
    }
}

void AnalysisController::triage(int maxSeverity)
{
    if (!m_llm)
        return;
    stopTriage();
    const FindingList &all = m_model.allFindings();
    for (int i = 0; i < all.size(); ++i) {
        if (all.at(i).suppressed || all.at(i).severity > maxSeverity || m_aiDone.value(all.at(i).key()))
            continue;
        if (all.at(i).relPath == QLatin1String("."))
            continue;
        m_triageQueue << all.at(i).key();
    }
    m_triageTotal = m_triageQueue.size();
    m_triageDone = 0;
    emit triageChanged();
    nextTriage();
}

void AnalysisController::nextTriage()
{
    if (m_triageQueue.isEmpty()) {
        m_triageCurrentKey.clear();
        emit triageChanged();
        return;
    }
    m_triageCurrentKey = m_triageQueue.takeFirst();
    const int idx = sourceIndexForKey(m_triageCurrentKey);
    if (idx < 0) {
        nextTriage();
        return;
    }
    const Finding &f = m_model.allFindings().at(idx);
    const QVariantMap ctx = context(idx, kAiRadius);
    m_aiText.insert(f.key(), QString());
    m_aiDone.insert(f.key(), false);
    m_llm->chat(QStringLiteral("triage:") + f.key(), LlmClient::systemPrompt(),
                LlmClient::buildFindingPrompt(f.toMap(), ctx.value(QStringLiteral("numbered")).toString(), f.language),
                1400, 0.1);
    emit triageChanged();
}

void AnalysisController::stopTriage()
{
    const bool wasRunning = triageRunning();
    m_triageQueue.clear();
    if (!m_triageCurrentKey.isEmpty() && m_llm)
        m_llm->cancel();
    m_triageCurrentKey.clear();
    if (wasRunning)
        emit triageChanged();
}

QHash<QString, QString> AnalysisController::aiNotesText() const
{
    QHash<QString, QString> out;
    for (QHash<QString, QString>::const_iterator it = m_aiText.constBegin(); it != m_aiText.constEnd(); ++it)
        if (m_aiDone.value(it.key()) && !it.value().isEmpty())
            out.insert(it.key(), it.value());
    return out;
}

// ---------------------------------------------------------------- actions

QString AnalysisController::applyFix(int sourceIndex, const QString &replacementCode, bool wholeContext)
{
    if (!canApplyFix())
        return QStringLiteral("Fixes can only be applied to imported source folders (ZIP/APK imports are read-only copies).");
    const FindingList &all = m_model.allFindings();
    if (sourceIndex < 0 || sourceIndex >= all.size())
        return QStringLiteral("Invalid finding");
    const Finding &f = all.at(sourceIndex);
    QFile in(f.filePath);
    if (!in.open(QIODevice::ReadOnly))
        return QStringLiteral("Cannot read %1").arg(f.filePath);
    const QByteArray original = in.readAll();
    in.close();
    const bool crlf = original.contains("\r\n");
    QStringList lines = QString::fromUtf8(original).split(QLatin1Char('\n'));
    for (int i = 0; i < lines.size(); ++i)
        if (lines.at(i).endsWith(QLatin1Char('\r')))
            lines[i].chop(1);

    int first, last;
    if (wholeContext) {
        const QVariantMap ctx = context(sourceIndex, kAiRadius);
        first = ctx.value(QStringLiteral("start")).toInt();
        last = ctx.value(QStringLiteral("end")).toInt();
    } else {
        first = last = f.line;
        if (f.line < 1 || f.line > lines.size() || lines.at(f.line - 1) != f.snippet)
            return QStringLiteral("The file changed since the scan; re-run the analysis first.");
    }
    if (first < 1 || last > lines.size() || first > last)
        return QStringLiteral("The file changed since the scan; re-run the analysis first.");

    const QString backup = f.filePath + QStringLiteral(".orig");
    if (!QFile::exists(backup))
        QFile::copy(f.filePath, backup);

    QStringList replacement = replacementCode.split(QLatin1Char('\n'));
    for (int i = last; i >= first; --i)
        lines.removeAt(i - 1);
    for (int i = 0; i < replacement.size(); ++i)
        lines.insert(first - 1 + i, replacement.at(i));

    QSaveFile out(f.filePath);
    if (!out.open(QIODevice::WriteOnly))
        return QStringLiteral("Cannot write %1: %2").arg(f.filePath, out.errorString());
    out.write(lines.join(crlf ? QStringLiteral("\r\n") : QStringLiteral("\n")).toUtf8());
    if (!out.commit())
        return QStringLiteral("Cannot write %1: %2").arg(f.filePath, out.errorString());
    m_fileCache.clear();
    addLog(QStringLiteral("Applied fix for %1 in %2 (backup: %3)").arg(f.ruleId, f.relPath, QFileInfo(backup).fileName()));
    return QString();
}

void AnalysisController::copyText(const QString &text)
{
    if (QGuiApplication::clipboard())
        QGuiApplication::clipboard()->setText(text);
    emit toast(QStringLiteral("Copied to clipboard"));
}

QString AnalysisController::defaultReportName(const QString &ext) const
{
    QString base = m_meta.projectName;
    base.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._-]")), QStringLiteral("_"));
    return QStringLiteral("%1-security-report-%2.%3")
        .arg(base, QDate::currentDate().toString(QStringLiteral("yyyyMMdd")), ext);
}

QString AnalysisController::exportReport(const QString &pathOrUrl, const QString &format)
{
    QString path = toLocalPath(pathOrUrl);
    const QString fmt = format.toLower();
    if (!path.endsWith(QLatin1Char('.') + fmt, Qt::CaseInsensitive))
        path += QLatin1Char('.') + fmt;
    computeScore();
    const FindingList list = m_model.visibleFindings(false);
    QString error;
    bool ok;
    if (fmt == QLatin1String("pdf"))
        ok = ReportExporter::exportPdf(path, m_meta, list, aiNotesText(), &error);
    else if (fmt == QLatin1String("json"))
        ok = ReportExporter::exportJson(path, m_meta, list, aiNotesText(), &error);
    else
        ok = ReportExporter::exportHtml(path, m_meta, list, aiNotesText(), &error);
    if (!ok) {
        emit toast(QStringLiteral("Export failed: %1").arg(error));
        return QString();
    }
    emit toast(QStringLiteral("Report saved: %1").arg(QDir::toNativeSeparators(path)));
    return path;
}

void AnalysisController::openPath(const QString &path)
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(toLocalPath(path)));
}

bool AnalysisController::runBlocking(const QString &input, QString *error)
{
    m_cliMode = true;
    QEventLoop loop;
    bool result = false;
    QString err;
    QMetaObject::Connection c = connect(this, &AnalysisController::analysisFinished, &loop,
                                        [&](bool ok, const QString &e) { result = ok; err = e; loop.quit(); });
    analyze(input);
    if (busy())
        loop.exec();
    else
        err = m_status.isEmpty() ? QStringLiteral("Could not start analysis") : m_status;
    disconnect(c);
    if (error)
        *error = err;
    return result;
}
