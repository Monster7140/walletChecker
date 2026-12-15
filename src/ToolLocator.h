#ifndef TOOLLOCATOR_H
#define TOOLLOCATOR_H

#include <QString>
#include <QStringList>

// Finds the offline tools that ship next to the application:
//   <app>/tools/jre/bin/java[.exe]           (optional portable JRE)
//   <app>/tools/jadx/lib/jadx-*-all.jar      (APK decompiler)
//   <app>/tools/llama/llama-server[.exe]     (local LLM server, 64-bit only)
//   <app>/models/*.gguf                      (local LLM weights)
class ToolLocator
{
public:
    static QStringList searchRoots();
    static QString findJava(const QString &configured = QString());
    static QString findJadxJar(const QString &configured = QString());
    // backends: preferred order, e.g. {"cuda","vulkan","cpu"}; looks in tools/llama-<backend>/ then tools/llama/
    static QString findLlamaServer(const QString &configured = QString(),
                                   const QStringList &backends = QStringList());
    static QStringList findModels();
    static QString findRulesFile();

    static bool is64BitOs();
    static bool isProcess64Bit();
};

#endif // TOOLLOCATOR_H
