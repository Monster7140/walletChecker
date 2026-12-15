#include "LlmClient.h"

#include "ToolLocator.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QTcpServer>
#include <QThread>
#include <QUrl>

LlmClient::LlmClient(QObject *parent)
    : QObject(parent)
{
    QSettings s;
    m_modelPath = s.value(QStringLiteral("llm/modelPath")).toString();
    m_serverPath = s.value(QStringLiteral("llm/serverPath")).toString();
    m_gpuLayers = s.value(QStringLiteral("llm/gpuLayers"), 999).toInt();
    m_ctx = s.value(QStringLiteral("llm/contextSize"), 8192).toInt();
    m_extraArgs = s.value(QStringLiteral("llm/extraArgs")).toString();
    m_autoStart = s.value(QStringLiteral("llm/autoStart"), true).toBool();
    m_autoConfig = s.value(QStringLiteral("llm/autoConfig"), true).toBool();
    m_hw = HardwareProbe::detect();
    m_choice = ModelSelector::choose(m_hw);

    m_healthTimer.setInterval(1000);
    connect(&m_healthTimer, &QTimer::timeout, this, &LlmClient::pollHealth);

    updateAvailability();
}

void LlmClient::updateAvailability()
{
    if (m_status == QLatin1String("ready") || m_status == QLatin1String("starting"))
        return;
    if (serverPath().isEmpty() || modelPath().isEmpty())
        setStatus(QStringLiteral("unavailable"),
                  serverPath().isEmpty() ? QStringLiteral("AI engine not installed (tools/llama missing) – rule engine only")
                                         : QStringLiteral("No model found in models/ – rule engine only"));
    else
        setStatus(QStringLiteral("stopped"), QStringLiteral("AI model ready to start · %1").arg(modelName()));
}

void LlmClient::setAutoConfig(bool a)
{
    if (a == m_autoConfig) return;
    m_autoConfig = a;
    saveSettings();
    emit configChanged();
    updateAvailability();
}

void LlmClient::refreshHardware()
{
    m_hw = HardwareProbe::detect();
    m_choice = ModelSelector::choose(m_hw);
    emit configChanged();
    updateAvailability();
}

QVariantList LlmClient::modelCatalog() const
{
    return ModelSelector::catalogForUi(m_hw, modelPath());
}

QString LlmClient::selectionReason() const
{
    if (!m_autoConfig)
        return QStringLiteral("Manual configuration: %1 with %2 GPU layers.").arg(modelName()).arg(m_gpuLayers);
    if (!m_choice.valid)
        return QStringLiteral("No bundled model is installed in the models folder.");
    return m_choice.reason;
}

QStringList LlmClient::launchArguments() const
{
    QStringList args;
    if (m_autoConfig && m_choice.valid) {
        args << m_choice.args << QStringLiteral("-c") << QString::number(m_choice.contextSize);
    } else {
        args << QStringLiteral("-ngl") << QString::number(m_gpuLayers) << QStringLiteral("-c") << QString::number(m_ctx);
    }
    if (!m_extraArgs.trimmed().isEmpty())
        args << m_extraArgs.split(QLatin1Char(' '), QString::SkipEmptyParts);
    return args;
}

LlmClient::~LlmClient()
{
    if (m_server) {
        m_server->disconnect(this);
        m_server->kill();
        m_server->waitForFinished(3000);
    }
}

QString LlmClient::modelPath() const
{
    if (!m_autoConfig && !m_modelPath.isEmpty() && QFileInfo(m_modelPath).isFile())
        return m_modelPath;
    if (m_choice.valid)
        return m_choice.entry.path;
    const QStringList models = ToolLocator::findModels();
    return models.isEmpty() ? QString() : models.first();
}

void LlmClient::setModelPath(const QString &p)
{
    QString path = p;
    if (path.startsWith(QLatin1String("file:")))
        path = QUrl(path).toLocalFile();
    if (path == m_modelPath)
        return;
    m_modelPath = path;
    m_autoConfig = path.isEmpty();
    saveSettings();
    emit configChanged();
    updateAvailability();
}

QString LlmClient::modelName() const
{
    const QString p = modelPath();
    return p.isEmpty() ? QStringLiteral("(none)") : QFileInfo(p).fileName();
}

QString LlmClient::serverPath() const
{
    // Pick the llama.cpp build that matches the GPU: CUDA for NVIDIA, Vulkan for AMD/Intel, CPU otherwise.
    QStringList backends;
    if (m_hw.cuda || m_hw.gpuVendor == QLatin1String("nvidia"))
        backends << QStringLiteral("cuda") << QStringLiteral("vulkan");
    else if (m_hw.vramGb > 0)
        backends << QStringLiteral("vulkan");
    backends << QStringLiteral("cpu");
    return ToolLocator::findLlamaServer(m_serverPath, backends);
}

void LlmClient::setServerPath(const QString &p)
{
    QString path = p;
    if (path.startsWith(QLatin1String("file:")))
        path = QUrl(path).toLocalFile();
    if (path == m_serverPath)
        return;
    m_serverPath = path;
    saveSettings();
    emit configChanged();
}

void LlmClient::setGpuLayers(int n)
{
    if (n == m_gpuLayers) return;
    m_gpuLayers = n;
    saveSettings();
    emit configChanged();
}

void LlmClient::setContextSize(int n)
{
    if (n == m_ctx) return;
    m_ctx = n;
    saveSettings();
    emit configChanged();
}

void LlmClient::setExtraArgs(const QString &a)
{
    if (a == m_extraArgs) return;
    m_extraArgs = a;
    saveSettings();
    emit configChanged();
}

void LlmClient::setAutoStart(bool a)
{
    if (a == m_autoStart) return;
    m_autoStart = a;
    saveSettings();
    emit configChanged();
}

QStringList LlmClient::bundledModels() const
{
    return ToolLocator::findModels();
}

void LlmClient::saveSettings()
{
    QSettings s;
    s.setValue(QStringLiteral("llm/modelPath"), m_modelPath);
    s.setValue(QStringLiteral("llm/serverPath"), m_serverPath);
    s.setValue(QStringLiteral("llm/gpuLayers"), m_gpuLayers);
    s.setValue(QStringLiteral("llm/contextSize"), m_ctx);
    s.setValue(QStringLiteral("llm/extraArgs"), m_extraArgs);
    s.setValue(QStringLiteral("llm/autoStart"), m_autoStart);
    s.setValue(QStringLiteral("llm/autoConfig"), m_autoConfig);
}

void LlmClient::setStatus(const QString &s, const QString &text)
{
    if (s == m_status && text == m_statusText)
        return;
    m_status = s;
    m_statusText = text;
    emit statusChanged();
}

void LlmClient::appendLog(const QString &s)
{
    m_log += s;
    if (m_log.size() > 60000)
        m_log = m_log.right(40000);
    emit serverLogChanged();
}

void LlmClient::startServer()
{
    if (m_status == QLatin1String("starting") || m_status == QLatin1String("ready"))
        return;
    const QString server = serverPath();
    const QString model = modelPath();
    if (server.isEmpty()) {
        setStatus(QStringLiteral("unavailable"), QStringLiteral("AI engine (llama-server) is not installed in tools/llama"));
        return;
    }
    if (model.isEmpty()) {
        setStatus(QStringLiteral("unavailable"), QStringLiteral("No .gguf model found in the models folder"));
        return;
    }

    // Pick a free localhost port.
    QTcpServer probe;
    probe.listen(QHostAddress::LocalHost, 0);
    m_port = probe.serverPort();
    probe.close();

    QStringList args;
    args << QStringLiteral("-m") << model
         << QStringLiteral("--host") << QStringLiteral("127.0.0.1")
         << QStringLiteral("--port") << QString::number(m_port)
         << launchArguments()
         << QStringLiteral("-t") << QString::number(qMax(2, QThread::idealThreadCount() / 2))
         << QStringLiteral("-np") << QStringLiteral("1");

    if (m_server) {
        m_server->disconnect(this);
        m_server->kill();
        m_server->deleteLater();
    }
    m_server = new QProcess(this);
    m_server->setProcessChannelMode(QProcess::MergedChannels);
    m_server->setWorkingDirectory(QFileInfo(server).absolutePath());
    connect(m_server, &QProcess::readyRead, this, &LlmClient::onServerOutput);
    connect(m_server, static_cast<void (QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished),
            this, &LlmClient::onServerFinished);
    m_log.clear();
    appendLog(QStringLiteral("> %1 %2\n").arg(server, args.join(QLatin1Char(' '))));
    m_server->start(server, args);
    if (!m_server->waitForStarted(10000)) {
        setStatus(QStringLiteral("error"), QStringLiteral("Could not start llama-server: %1").arg(m_server->errorString()));
        return;
    }
    setStatus(QStringLiteral("starting"), QStringLiteral("Loading %1 …").arg(QFileInfo(model).fileName()));
    m_startClock.start();
    m_healthTimer.start();
}

void LlmClient::stopServer()
{
    cancel();
    m_healthTimer.stop();
    if (m_server) {
        m_server->disconnect(this);
        m_server->kill();
        m_server->waitForFinished(3000);
        m_server->deleteLater();
        m_server = 0;
    }
    setStatus(QStringLiteral("stopped"), QStringLiteral("AI model stopped"));
}

void LlmClient::onServerOutput()
{
    appendLog(QString::fromLocal8Bit(m_server->readAll()));
}

void LlmClient::onServerFinished(int code, QProcess::ExitStatus status)
{
    m_healthTimer.stop();
    const QString tail = m_log.right(600);
    QString hint;
    if (tail.contains(QLatin1String("out of memory"), Qt::CaseInsensitive)
        || tail.contains(QLatin1String("cudaMalloc"), Qt::CaseInsensitive))
        hint = QStringLiteral(" (GPU out of memory: lower GPU layers or context size in Settings)");
    setStatus(QStringLiteral("error"), QStringLiteral("AI engine exited (code %1%2)%3")
                                           .arg(code)
                                           .arg(status == QProcess::CrashExit ? QStringLiteral(", crashed") : QString())
                                           .arg(hint));
    for (int i = 0; i < m_waiting.size(); ++i)
        emit failed(m_waiting.at(i).tag, m_statusText);
    m_waiting.clear();
}

void LlmClient::pollHealth()
{
    if (m_startClock.elapsed() > 300000) {
        m_healthTimer.stop();
        setStatus(QStringLiteral("error"), QStringLiteral("AI engine did not become ready within 5 minutes"));
        return;
    }
    QNetworkRequest req(QUrl(QStringLiteral("http://127.0.0.1:%1/health").arg(m_port)));
    QNetworkReply *r = m_nam.get(req);
    connect(r, &QNetworkReply::finished, this, [this, r]() {
        r->deleteLater();
        const int code = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (code == 200 && m_status == QLatin1String("starting")) {
            m_healthTimer.stop();
            setStatus(QStringLiteral("ready"), QStringLiteral("AI ready · %1").arg(modelName()));
            const QList<Pending> waiting = m_waiting;
            m_waiting.clear();
            for (int i = 0; i < waiting.size(); ++i)
                doChat(waiting.at(i).tag, waiting.at(i).sys, waiting.at(i).user, waiting.at(i).maxTokens, waiting.at(i).temperature);
        }
    });
}

void LlmClient::cancel()
{
    m_waiting.clear();
    if (m_active) {
        QNetworkReply *r = m_active;
        m_active = 0;
        r->abort();
        r->deleteLater();
        emit busyChanged();
    }
}

void LlmClient::chat(const QString &tag, const QString &systemPrompt, const QString &userPrompt,
                     int maxTokens, double temperature)
{
    if (m_status == QLatin1String("ready")) {
        doChat(tag, systemPrompt, userPrompt, maxTokens, temperature);
        return;
    }
    if (m_status == QLatin1String("unavailable")) {
        emit failed(tag, m_statusText);
        return;
    }
    Pending p;
    p.tag = tag; p.sys = systemPrompt; p.user = userPrompt; p.maxTokens = maxTokens; p.temperature = temperature;
    m_waiting.append(p);
    if (m_status != QLatin1String("starting"))
        startServer();
}

void LlmClient::doChat(const QString &tag, const QString &systemPrompt, const QString &userPrompt,
                       int maxTokens, double temperature)
{
    if (m_active)
        cancel();
    QJsonArray messages;
    QJsonObject sys; sys[QStringLiteral("role")] = QStringLiteral("system"); sys[QStringLiteral("content")] = systemPrompt;
    QJsonObject usr; usr[QStringLiteral("role")] = QStringLiteral("user"); usr[QStringLiteral("content")] = userPrompt;
    messages << sys << usr;
    QJsonObject body;
    body[QStringLiteral("messages")] = messages;
    body[QStringLiteral("stream")] = true;
    body[QStringLiteral("temperature")] = temperature;
    body[QStringLiteral("top_p")] = 0.9;
    body[QStringLiteral("max_tokens")] = maxTokens;
    body[QStringLiteral("cache_prompt")] = true;

    QNetworkRequest req(QUrl(QStringLiteral("http://127.0.0.1:%1/v1/chat/completions").arg(m_port)));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    m_activeTag = tag;
    m_buffer.clear();
    m_full.clear();
    QNetworkReply *r = m_nam.post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    m_active = r;
    emit busyChanged();

    connect(r, &QNetworkReply::readyRead, this, [this, r]() {
        if (r != m_active)
            return;
        m_buffer += QString::fromUtf8(r->readAll());
        int nl;
        bool changed = false;
        while ((nl = m_buffer.indexOf(QLatin1Char('\n'))) >= 0) {
            const QString line = m_buffer.left(nl).trimmed();
            m_buffer.remove(0, nl + 1);
            if (!line.startsWith(QLatin1String("data:")))
                continue;
            const QString payload = line.mid(5).trimmed();
            if (payload == QLatin1String("[DONE]"))
                continue;
            const QJsonObject o = QJsonDocument::fromJson(payload.toUtf8()).object();
            const QJsonArray choices = o.value(QStringLiteral("choices")).toArray();
            if (choices.isEmpty())
                continue;
            const QString delta = choices.at(0).toObject().value(QStringLiteral("delta")).toObject()
                                      .value(QStringLiteral("content")).toString();
            if (!delta.isEmpty()) {
                m_full += delta;
                changed = true;
            }
        }
        if (changed)
            emit chunk(m_activeTag, QString(), m_full);
    });
    connect(r, &QNetworkReply::finished, this, [this, r]() {
        if (r != m_active) {
            r->deleteLater();
            return;
        }
        m_active = 0;
        r->deleteLater();
        emit busyChanged();
        if (r->error() != QNetworkReply::NoError && m_full.isEmpty()) {
            emit failed(m_activeTag, QStringLiteral("AI request failed: %1").arg(r->errorString()));
            return;
        }
        emit completed(m_activeTag, m_full);
    });
}

QString LlmClient::systemPrompt()
{
    QFile f(QStringLiteral(":/prompts/system_prompt.txt"));
    if (f.open(QIODevice::ReadOnly))
        return QString::fromUtf8(f.readAll()).trimmed();
    return QStringLiteral("You are a senior Android payment-app security reviewer.");
}

QString LlmClient::buildFindingPrompt(const QVariantMap &f, const QString &numberedContext, const QString &language)
{
    QString lang = language;
    if (lang == QLatin1String("gradle"))
        lang = QStringLiteral("groovy");
    return QStringLiteral(
               "Finding: %1 - %2\n"
               "Severity: %3 | Category: %4 | %5 | %6\n"
               "File: %7 (line %8)\n"
               "Detector note: %9\n%14"
               "Reference fix guidance: %10\n%13\n"
               "Code (the flagged line is marked with >>):\n```%11\n%12\n```\n\n"
               "Answer in exactly this format:\n"
               "VERDICT: TRUE_POSITIVE or FALSE_POSITIVE\n"
               "RISK: <2-4 sentences on the concrete impact for a payment app>\n"
               "FIX:\n```%11\n<the corrected version of ALL the code lines shown above, without line numbers or >> markers, "
               "unrelated lines unchanged>\n```\n"
               "NOTES: <extra steps outside this snippet, e.g. manifest/gradle/server changes; or 'none'>")
        .arg(f.value(QStringLiteral("ruleId")).toString(), f.value(QStringLiteral("title")).toString(),
             f.value(QStringLiteral("severityLabel")).toString(), f.value(QStringLiteral("category")).toString(),
             f.value(QStringLiteral("masvs")).toString(), f.value(QStringLiteral("cwe")).toString(),
             f.value(QStringLiteral("relPath")).toString())
        .arg(f.value(QStringLiteral("line")).toInt())
        .arg(f.value(QStringLiteral("description")).toString(), f.value(QStringLiteral("recommendation")).toString(),
             lang, numberedContext,
             f.value(QStringLiteral("fixCode")).toString().isEmpty() ? QString()
                 : QStringLiteral("Verified secure reference implementation (adapt it to the shown code):\n```%1\n%2\n```\n").arg(lang, f.value(QStringLiteral("fixCode")).toString()),
             f.value(QStringLiteral("trace")).toString().isEmpty() ? QString()
                 : QStringLiteral("Data flow found by the analyzer: %1\n").arg(f.value(QStringLiteral("trace")).toString()));
}
