#ifndef MANIFESTANALYZER_H
#define MANIFESTANALYZER_H

#include "Finding.h"

// Structural checks on AndroidManifest.xml that need XML awareness
// (exported components, backup, debuggable, SDK levels, permissions ...).
// Works on plain-text manifests: source projects, or APKs decoded by jadx/apktool.
class ManifestAnalyzer
{
public:
    struct Info {
        QString packageName;
        int minSdk = -1;
        int targetSdk = -1;
        int applicationLine = 1;
        int activities = 0, services = 0, receivers = 0, providers = 0;
        QStringList permissions;
        QStringList components;   // fully qualified class names
    };

    FindingList analyze(const QString &absPath, const QString &relPath, Info *info = 0) const;
};

#endif // MANIFESTANALYZER_H
