#include "ToolLocator.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QSysInfo>

namespace {

#ifdef Q_OS_WIN
const char *kExe = ".exe";
#else
const char *kExe = "";
#endif

QString firstExisting(const QStringList &candidates)
{
    for (int i = 0; i < candidates.size(); ++i) {
        QFileInfo fi(candidates.at(i));
        if (fi.exists() && fi.isFile())
            return fi.absoluteFilePath();
    }
    return QString();
}

} // namespace

QStringList ToolLocator::searchRoots()
{
    QStringList roots;
    const QString appDir = QCoreApplication::applicationDirPath();
    roots << appDir << QDir(appDir).absoluteFilePath(QStringLiteral(".."))
          << QDir(appDir).absoluteFilePath(QStringLiteral("../.."))
          << QDir::currentPath();
#ifdef Q_OS_MAC
    roots << QDir(appDir).absoluteFilePath(QStringLiteral("../Resources"));
#endif
    QStringList clean;
    for (int i = 0; i < roots.size(); ++i) {
        const QString c = QDir::cleanPath(roots.at(i));
        if (!clean.contains(c))
            clean << c;
    }
    return clean;
}

QString ToolLocator::findJava(const QString &configured)
{
    if (!configured.isEmpty() && QFileInfo(configured).isFile())
        return configured;
    QStringList c;
    const QStringList roots = searchRoots();
    for (int i = 0; i < roots.size(); ++i)
        c << roots.at(i) + QStringLiteral("/tools/jre/bin/java") + QLatin1String(kExe);
    const QString javaHome = QProcessEnvironment::systemEnvironment().value(QStringLiteral("JAVA_HOME"));
    if (!javaHome.isEmpty())
        c << javaHome + QStringLiteral("/bin/java") + QLatin1String(kExe);
    const QString found = firstExisting(c);
    if (!found.isEmpty())
        return found;
    return QStandardPaths::findExecutable(QStringLiteral("java"));
}

QString ToolLocator::findJadxJar(const QString &configured)
{
    if (!configured.isEmpty() && QFileInfo(configured).isFile())
        return configured;
    const QStringList roots = searchRoots();
    for (int i = 0; i < roots.size(); ++i) {
        QDir lib(roots.at(i) + QStringLiteral("/tools/jadx/lib"));
        const QStringList jars = lib.entryList(QStringList() << QStringLiteral("jadx-*-all.jar")
                                                             << QStringLiteral("jadx-cli*.jar"),
                                               QDir::Files, QDir::Name | QDir::Reversed);
        if (!jars.isEmpty())
            return lib.absoluteFilePath(jars.first());
    }
    return QString();
}

QString ToolLocator::findLlamaServer(const QString &configured, const QStringList &backends)
{
    if (!configured.isEmpty() && QFileInfo(configured).isFile())
        return configured;
    QStringList c;
    const QStringList roots = searchRoots();
    QStringList dirs;
    for (int b = 0; b < backends.size(); ++b)
        dirs << QStringLiteral("llama-") + backends.at(b);
    dirs << QStringLiteral("llama");
    for (int d = 0; d < dirs.size(); ++d) {
        for (int i = 0; i < roots.size(); ++i) {
            c << roots.at(i) + QStringLiteral("/tools/") + dirs.at(d) + QStringLiteral("/llama-server") + QLatin1String(kExe)
              << roots.at(i) + QStringLiteral("/tools/") + dirs.at(d) + QStringLiteral("/bin/llama-server") + QLatin1String(kExe);
        }
    }
    const QString found = firstExisting(c);
    if (!found.isEmpty())
        return found;
    return QStandardPaths::findExecutable(QStringLiteral("llama-server"));
}

QStringList ToolLocator::findModels()
{
    QStringList models;
    const QStringList roots = searchRoots();
    for (int i = 0; i < roots.size(); ++i) {
        QDir d(roots.at(i) + QStringLiteral("/models"));
        const QStringList files = d.entryList(QStringList() << QStringLiteral("*.gguf"), QDir::Files, QDir::Name);
        for (int j = 0; j < files.size(); ++j) {
            const QString p = d.absoluteFilePath(files.at(j));
            if (!models.contains(p))
                models << p;
        }
    }
    return models;
}

QString ToolLocator::findRulesFile()
{
    QStringList c;
    const QStringList roots = searchRoots();
    for (int i = 0; i < roots.size(); ++i)
        c << roots.at(i) + QStringLiteral("/rules/rules.json");
    return firstExisting(c);
}

bool ToolLocator::isProcess64Bit()
{
    return QSysInfo::WordSize == 64;
}

bool ToolLocator::is64BitOs()
{
    // A 32-bit process on 64-bit Windows runs under WOW64; currentCpuArchitecture() reports the OS CPU.
    const QString arch = QSysInfo::currentCpuArchitecture();
    return arch.contains(QLatin1String("64"));
}
