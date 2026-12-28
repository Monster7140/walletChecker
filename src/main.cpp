#include "AnalysisController.h"
#include "FindingsModel.h"
#include "LlmClient.h"
#include "ReportExporter.h"

#include <QCommandLineParser>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <cstdio>
#include <cstring>

#ifndef WALLETCHECKER_VERSION
#define WALLETCHECKER_VERSION "1.0.0"
#endif

namespace {

bool hasCliFlag(int argc, char *argv[])
{
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--scan") == 0 || std::strcmp(argv[i], "-s") == 0)
            return true;
    return false;
}

int runCli(QGuiApplication &app)
{
    QCommandLineParser p;
    p.setApplicationDescription(QStringLiteral("WalletChecker - offline security & quality analyzer for Android payment apps"));
    p.addHelpOption();
    p.addVersionOption();
    QCommandLineOption scan(QStringList() << QStringLiteral("s") << QStringLiteral("scan"),
                            QStringLiteral("Folder, .zip or .apk to analyze."), QStringLiteral("path"));
    QCommandLineOption pdf(QStringLiteral("pdf"), QStringLiteral("Write a PDF report."), QStringLiteral("file"));
    QCommandLineOption json(QStringLiteral("json"), QStringLiteral("Write a JSON report."), QStringLiteral("file"));
    QCommandLineOption html(QStringLiteral("html"), QStringLiteral("Write an HTML report."), QStringLiteral("file"));
    QCommandLineOption failOn(QStringLiteral("fail-on"),
                              QStringLiteral("Exit with code 2 if a finding of this severity or worse exists (critical|high|medium|low), 3 if the app's code is hidden by a packer."),
                              QStringLiteral("severity"));
    QCommandLineOption tests(QStringLiteral("include-tests"), QStringLiteral("Also scan unit/instrumentation test sources."));
    QCommandLineOption aiVerify(QStringLiteral("ai-verify"),
                                QStringLiteral("Let the bundled local model verify findings of this severity or worse and draft fixes (critical|high|medium|low)."),
                                QStringLiteral("severity"));
    p.addOption(scan);
    p.addOption(pdf);
    p.addOption(json);
    p.addOption(html);
    p.addOption(failOn);
    p.addOption(tests);
    p.addOption(aiVerify);
    QCommandLineOption mapping(QStringLiteral("mapping"),
                               QStringLiteral("ProGuard/R8 mapping.txt of this build (default: one found next to the APK)."),
                               QStringLiteral("file"));
    p.addOption(mapping);
    p.process(app);

    LlmClient *llm = p.isSet(aiVerify) ? new LlmClient(&app) : 0;
    AnalysisController controller(llm);
    controller.setIncludeTests(p.isSet(tests));
    if (p.isSet(mapping) && !QFileInfo(p.value(mapping)).isFile()) {
        fprintf(stderr, "Mapping file not found: %s\n", qPrintable(p.value(mapping)));
        return 1;
    }
    controller.setMappingFile(p.value(mapping));
    QString error;
    if (!controller.runBlocking(p.value(scan), &error)) {
        fprintf(stderr, "Analysis failed: %s\n", qPrintable(error));
        return 1;
    }
    if (llm) {
        fprintf(stderr, "AI: %s\n", qPrintable(llm->selectionReason()));
        QEventLoop loop;
        QObject::connect(&controller, &AnalysisController::triageChanged, &loop, [&]() {
            if (!controller.triageRunning())
                loop.quit();
            else
                fprintf(stderr, "AI verified %d/%d\n", controller.triageDone(), controller.triageTotal());
        });
        controller.triage(Severity::fromString(p.value(aiVerify)));
        if (controller.triageRunning())
            loop.exec();
        llm->stopServer();
    }
    const FindingList findings = controller.currentFindings();
    QVector<int> counts(Severity::Count, 0);
    for (int i = 0; i < findings.size(); ++i)
        counts[findings.at(i).severity]++;
    const bool codeHidden = controller.meta().protection.packed;
    const QString score = codeHidden ? QStringLiteral("no score (code hidden)")
                                     : QStringLiteral("score %1 (%2)").arg(controller.meta().score).arg(controller.meta().grade);
    const QStringList warnings = controller.warnings();
    for (int i = 0; i < warnings.size(); ++i)
        fprintf(stdout, "! %s\n", qPrintable(warnings.at(i)));
    fprintf(stdout, "%s: %s | critical %d, high %d, medium %d, low %d, info %d\n",
            qPrintable(controller.meta().projectName), qPrintable(score),
            counts[0], counts[1], counts[2], counts[3], counts[4]);
    for (int i = 0; i < findings.size(); ++i) {
        const Finding &f = findings.at(i);
        fprintf(stdout, "  [%-8s] %-28s %s:%d  %s%s\n", qPrintable(Severity::toString(f.severity)), qPrintable(f.ruleId),
                qPrintable(f.relPath), f.line, qPrintable(f.title),
                f.aiVerdict.isEmpty() ? "" : qPrintable(QStringLiteral("  [AI: %1]").arg(f.aiVerdict)));
    }
    QString err;
    if (p.isSet(pdf) && !ReportExporter::exportPdf(p.value(pdf), controller.meta(), findings, controller.aiNotesText(), &err))
        fprintf(stderr, "PDF export failed: %s\n", qPrintable(err));
    if (p.isSet(json) && !ReportExporter::exportJson(p.value(json), controller.meta(), findings, controller.aiNotesText(), &err))
        fprintf(stderr, "JSON export failed: %s\n", qPrintable(err));
    if (p.isSet(html) && !ReportExporter::exportHtml(p.value(html), controller.meta(), findings, controller.aiNotesText(), &err))
        fprintf(stderr, "HTML export failed: %s\n", qPrintable(err));
    if (p.isSet(failOn)) {
        const int threshold = Severity::fromString(p.value(failOn));
        for (int s = 0; s <= threshold; ++s)
            if (counts[s] > 0)
                return 2;
        if (codeHidden)
            return 3;   // nothing found, but the code could not be checked: not a pass
    }
    return 0;
}

} // namespace

int main(int argc, char *argv[])
{
    const bool cli = hasCliFlag(argc, argv);
#if !defined(Q_OS_WIN) && !defined(Q_OS_MAC)
    // Headless Linux/CI: render reports without an X server.
    if (cli && qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM") && qEnvironmentVariableIsEmpty("DISPLAY"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
#endif

    QCoreApplication::setOrganizationName(QStringLiteral("WalletChecker"));
    QCoreApplication::setApplicationName(QStringLiteral("WalletChecker"));
    QCoreApplication::setApplicationVersion(QStringLiteral(WALLETCHECKER_VERSION));
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);

    QGuiApplication app(argc, argv);
    qRegisterMetaType<Finding>();

    if (cli)
        return runCli(app);

    app.setWindowIcon(QIcon(QStringLiteral(":/icons/app.svg")));
    QFont font = app.font();
#ifdef Q_OS_WIN
    font.setFamily(QStringLiteral("Segoe UI"));
#endif
    app.setFont(font);
    QQuickStyle::setStyle(QStringLiteral("Material"));

    LlmClient llm;
    AnalysisController controller(&llm);
    qmlRegisterUncreatableType<FindingsModel>("WalletChecker", 1, 0, "FindingsModel", QStringLiteral("Provided by analyzer"));

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("analyzer"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("ai"), &llm);
    // Developer aid: open the AI tab of the first finding and request a review (used for screenshots/tests).
    engine.rootContext()->setContextProperty(QStringLiteral("uiDemoAi"), !qgetenv("WALLETCHECKER_DEMO_AI").isEmpty());
    engine.load(QUrl(QStringLiteral("qrc:/qml/main.qml")));
    if (engine.rootObjects().isEmpty())
        return -1;

    if (llm.autoStart() && llm.status() == QLatin1String("stopped"))
        llm.startServer();

    // Allow "WalletChecker.exe some.apk" (e.g. Windows "Open with").
    const QStringList args = app.arguments();
    if (args.size() > 1 && !args.at(1).startsWith(QLatin1Char('-')) && QFileInfo(args.at(1)).exists())
        controller.analyze(args.at(1));

    // Developer aid for docs/CI: WALLETCHECKER_SCREENSHOT=out.png [WALLETCHECKER_PAGE=1] [WALLETCHECKER_SELECT=row]
    const QString shot = QString::fromLocal8Bit(qgetenv("WALLETCHECKER_SCREENSHOT"));
    if (!shot.isEmpty()) {
        QQuickWindow *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        const int delay = qEnvironmentVariableIntValue("WALLETCHECKER_SHOT_DELAY") > 0
                              ? qEnvironmentVariableIntValue("WALLETCHECKER_SHOT_DELAY") : 4000;
        QTimer::singleShot(delay, &app, [window, shot, &app]() {
            const QByteArray page = qgetenv("WALLETCHECKER_PAGE");
            if (!page.isEmpty())
                window->setProperty("page", page.toInt());
            QTimer::singleShot(1500, &app, [window, shot, &app]() {
                window->grabWindow().save(shot);
                app.quit();
            });
        });
    }

    return app.exec();
}
