#ifndef ZIPEXTRACTOR_H
#define ZIPEXTRACTOR_H

#include <QString>
#include <QStringList>
#include <atomic>

// Safe ZIP extraction (zip-slip and zip-bomb protected) backed by the bundled miniz library.
struct ZipLimits {
    qint64 maxTotalBytes;
    int maxEntries;
    ZipLimits() : maxTotalBytes(qint64(6) * 1024 * 1024 * 1024), maxEntries(300000) {} // 6 GB uncompressed
};

class ZipExtractor
{
public:
    typedef ZipLimits Limits;

    // Returns true on success. `skipped` receives entries refused for safety reasons.
    static bool extract(const QString &zipPath, const QString &destDir, QString *error,
                        QStringList *skipped = 0, const std::atomic<bool> *cancel = 0,
                        const Limits &limits = Limits());

    // Lists entry names (used to detect APK-inside-ZIP etc.).
    static QStringList list(const QString &zipPath, QString *error);

    // Returns a sanitized relative path or an empty string if the entry is unsafe.
    static QString sanitizeEntryName(const QString &name);
};

#endif // ZIPEXTRACTOR_H
