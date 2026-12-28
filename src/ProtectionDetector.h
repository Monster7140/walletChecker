#ifndef PROTECTIONDETECTOR_H
#define PROTECTIONDETECTOR_H

#include <QHash>
#include <QSet>
#include <QString>
#include <QStringList>

// What stands between the scanner and the app's real code. Filled for APK/AAB input only.
struct ProtectionInfo
{
    bool checked = false;          // false for source projects
    bool packed = false;           // the app's own code is not in the APK in readable form
    bool obfuscated = false;       // classes renamed (ProGuard, R8, DexGuard ...)
    bool encryptedStrings = false; // string literals are decoded at run time
    bool namesRestored = false;    // a mapping.txt was applied while decompiling
    QString product;               // recognised protector, "" = unknown
    int componentsDeclared = 0;    // app components in the manifest
    int componentsMissing = 0;     // ... that have no class in the decompiled code
    int renamedPercent = 0;
    QStringList evidence;

    bool isProtected() const { return packed || obfuscated || encryptedStrings || !product.isEmpty(); }
    // Checks of the form "the app has no X" cannot be trusted when code or strings are hidden.
    bool absenceUnreliable() const { return packed || encryptedStrings; }
    QString level() const;         // "packed" | "strings-encrypted" | "obfuscated" | "protector" | "none" | "not-checked"
    QStringList warnings() const;
};

class ProtectionDetector
{
public:
    // Name of the protector whose files are present among the ZIP entries, or "".
    static QString productFromEntries(const QStringList &entries, QString *evidence);

    // `sourceFiles`: decompiled files relative to root. `isLibraryPath` marks known third-party code.
    static ProtectionInfo detect(const QString &packagePath, const QString &root,
                                 const QStringList &sourceFiles, const QStringList &components,
                                 const QSet<QString> &libraryFiles, bool namesRestored = false);

    // Files of an obfuscated app that are unrelated to its own packages: renamed third-party code.
    static QSet<QString> renamedLibraryFiles(const QString &root, const QStringList &sourceFiles,
                                             const QString &appId, const QStringList &components,
                                             const QSet<QString> &libraryFiles);
};

#endif // PROTECTIONDETECTOR_H
