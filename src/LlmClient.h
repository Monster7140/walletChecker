#ifndef LLMCLIENT_H
#define LLMCLIENT_H

#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <QVariantMap>

#include "HardwareProbe.h"
#include "ModelSelector.h"

class QNetworkReply;

// Runs the bundled local model (llama.cpp `llama-server` + GGUF shipped in the app folder)
// on 127.0.0.1 and talks to it through its OpenAI-compatible API. Nothing leaves the machine.
class LlmClient : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)          // unavailable, stopped, starting, ready, error
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString modelPath READ modelPath WRITE setModelPath NOTIFY configChanged)
    Q_PROPERTY(QString modelName READ modelName NOTIFY configChanged)
    Q_PROPERTY(QString serverPath READ serverPath WRITE setServerPath NOTIFY configChanged)
    Q_PROPERTY(int gpuLayers READ gpuLayers WRITE setGpuLayers NOTIFY configChanged)
    Q_PROPERTY(int contextSize READ contextSize WRITE setContextSize NOTIFY configChanged)
    Q_PROPERTY(QString extraArgs READ extraArgs WRITE setExtraArgs NOTIFY configChanged)
    Q_PROPERTY(bool autoStart READ autoStart WRITE setAutoStart NOTIFY configChanged)
    Q_PROPERTY(QStringList bundledModels READ bundledModels NOTIFY configChanged)
    Q_PROPERTY(QString serverLog READ serverLog NOTIFY serverLogChanged)
    Q_PROPERTY(bool autoConfig READ autoConfig WRITE setAutoConfig NOTIFY configChanged)
    Q_PROPERTY(QVariantMap hardware READ hardware NOTIFY configChanged)
    Q_PROPERTY(QVariantList modelCatalog READ modelCatalog NOTIFY configChanged)
    Q_PROPERTY(QString selectionReason READ selectionReason NOTIFY configChanged)
    Q_PROPERTY(QString launchArgs READ launchArgs NOTIFY configChanged)

public:
    explicit LlmClient(QObject *parent = 0);
    ~LlmClient();

    QString status() const { return m_status; }
    QString statusText() const { return m_statusText; }
    bool busy() const { return !m_active.isNull(); }
    QString modelPath() const;
    void setModelPath(const QString &p);
    QString modelName() const;
    QString serverPath() const;
    void setServerPath(const QString &p);
    int gpuLayers() const { return m_gpuLayers; }
    void setGpuLayers(int n);
    int contextSize() const { return m_ctx; }
    void setContextSize(int n);
    QString extraArgs() const { return m_extraArgs; }
    void setExtraArgs(const QString &a);
    bool autoStart() const { return m_autoStart; }
    void setAutoStart(bool a);
    QStringList bundledModels() const;
    QString serverLog() const { return m_log; }
    bool autoConfig() const { return m_autoConfig; }
    void setAutoConfig(bool a);
    QVariantMap hardware() const { return m_hw.toMap(); }
    QVariantList modelCatalog() const;
    QString selectionReason() const;
    QString launchArgs() const { return launchArguments().join(QLatin1Char(' ')); }
    QStringList launchArguments() const;

    Q_INVOKABLE void refreshHardware();

    Q_INVOKABLE void startServer();
    Q_INVOKABLE void stopServer();
    Q_INVOKABLE void cancel();

    // Streams a chat completion. Emits chunk()/completed()/failed() with the same tag.
    Q_INVOKABLE void chat(const QString &tag, const QString &systemPrompt, const QString &userPrompt,
                          int maxTokens = 1200, double temperature = 0.1);

    static QString systemPrompt();
    static QString buildFindingPrompt(const QVariantMap &finding, const QString &numberedContext,
                                      const QString &language);
    void updateAvailability();

signals:
    void statusChanged();
    void busyChanged();
    void configChanged();
    void serverLogChanged();
    void chunk(const QString &tag, const QString &text, const QString &fullText);
    void completed(const QString &tag, const QString &fullText);
    void failed(const QString &tag, const QString &error);

private slots:
    void pollHealth();
    void onServerOutput();
    void onServerFinished(int code, QProcess::ExitStatus status);

private:
    void setStatus(const QString &s, const QString &text);
    void saveSettings();
    void appendLog(const QString &s);
    void doChat(const QString &tag, const QString &systemPrompt, const QString &userPrompt,
                int maxTokens, double temperature);

    QNetworkAccessManager m_nam;
    QProcess *m_server = 0;
    QTimer m_healthTimer;
    QElapsedTimer m_startClock;
    int m_port = 0;
    QString m_status;
    QString m_statusText;
    QString m_modelPath;
    QString m_serverPath;
    int m_gpuLayers = 999;
    int m_ctx = 8192;
    QString m_extraArgs;
    bool m_autoStart = true;
    bool m_autoConfig = true;
    HardwareInfo m_hw;
    ModelChoice m_choice;
    QString m_log;

    QPointer<QNetworkReply> m_active;
    QString m_activeTag;
    QString m_buffer;
    QString m_full;

    struct Pending { QString tag, sys, user; int maxTokens; double temperature; };
    QList<Pending> m_waiting;   // requests queued while the server starts
};

#endif // LLMCLIENT_H
