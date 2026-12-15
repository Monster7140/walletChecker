#include "ZipExtractor.h"

#include <QDir>
#include <cstring>
#include <QFile>
#include <QFileInfo>

#include "miniz.h"

namespace {

// miniz I/O callbacks over QFile so that Unicode paths work on every platform.
size_t readFunc(void *opaque, mz_uint64 offset, void *buf, size_t n)
{
    QFile *f = static_cast<QFile *>(opaque);
    if (f->pos() != qint64(offset) && !f->seek(qint64(offset)))
        return 0;
    const qint64 r = f->read(static_cast<char *>(buf), qint64(n));
    return r < 0 ? 0 : size_t(r);
}

size_t writeFunc(void *opaque, mz_uint64 /*offset*/, const void *buf, size_t n)
{
    QFile *f = static_cast<QFile *>(opaque);
    const qint64 w = f->write(static_cast<const char *>(buf), qint64(n));
    return w < 0 ? 0 : size_t(w);
}

struct Archive {
    QFile file;
    mz_zip_archive zip;
    bool open = false;

    explicit Archive(const QString &path) : file(path) { memset(&zip, 0, sizeof(zip)); }
    ~Archive() { if (open) mz_zip_reader_end(&zip); }

    bool init(QString *error)
    {
        if (!file.open(QIODevice::ReadOnly)) {
            if (error) *error = QStringLiteral("Cannot open %1: %2").arg(file.fileName(), file.errorString());
            return false;
        }
        zip.m_pRead = readFunc;
        zip.m_pIO_opaque = &file;
        if (!mz_zip_reader_init(&zip, mz_uint64(file.size()), 0)) {
            if (error) *error = QStringLiteral("Not a valid ZIP/APK archive: %1")
                                    .arg(QString::fromLatin1(mz_zip_get_error_string(mz_zip_get_last_error(&zip))));
            return false;
        }
        open = true;
        return true;
    }
};

} // namespace

QString ZipExtractor::sanitizeEntryName(const QString &name)
{
    QString n = name;
    n.replace(QLatin1Char('\\'), QLatin1Char('/'));
    if (n.startsWith(QLatin1Char('/')) || (n.size() > 1 && n.at(1) == QLatin1Char(':')))
        return QString();   // absolute path
    const QStringList parts = n.split(QLatin1Char('/'), QString::SkipEmptyParts);
    QStringList clean;
    for (int i = 0; i < parts.size(); ++i) {
        const QString &p = parts.at(i);
        if (p == QLatin1String("."))
            continue;
        if (p == QLatin1String(".."))
            return QString();   // zip-slip
        clean << p;
    }
    return clean.join(QLatin1Char('/'));
}

QStringList ZipExtractor::list(const QString &zipPath, QString *error)
{
    QStringList names;
    Archive a(zipPath);
    if (!a.init(error))
        return names;
    const mz_uint count = mz_zip_reader_get_num_files(&a.zip);
    for (mz_uint i = 0; i < count; ++i) {
        mz_zip_archive_file_stat st;
        if (mz_zip_reader_file_stat(&a.zip, i, &st))
            names << QString::fromUtf8(st.m_filename);
    }
    return names;
}

bool ZipExtractor::extract(const QString &zipPath, const QString &destDir, QString *error,
                           QStringList *skipped, const std::atomic<bool> *cancel, const Limits &limits)
{
    Archive a(zipPath);
    if (!a.init(error))
        return false;
    QDir dest(destDir);
    if (!dest.mkpath(QStringLiteral("."))) {
        if (error) *error = QStringLiteral("Cannot create %1").arg(destDir);
        return false;
    }
    const QString destCanonical = QFileInfo(dest.absolutePath()).canonicalFilePath();

    const mz_uint count = mz_zip_reader_get_num_files(&a.zip);
    if (int(count) > limits.maxEntries) {
        if (error) *error = QStringLiteral("Archive has too many entries (%1)").arg(count);
        return false;
    }
    qint64 total = 0;
    for (mz_uint i = 0; i < count; ++i) {
        if (cancel && cancel->load()) {
            if (error) *error = QStringLiteral("Cancelled");
            return false;
        }
        mz_zip_archive_file_stat st;
        if (!mz_zip_reader_file_stat(&a.zip, i, &st))
            continue;
        const QString raw = QString::fromUtf8(st.m_filename);
        const QString rel = sanitizeEntryName(raw);
        if (rel.isEmpty()) {
            if (skipped) skipped->append(raw);
            continue;
        }
        const QString target = dest.absoluteFilePath(rel);
        if (mz_zip_reader_is_file_a_directory(&a.zip, i)) {
            dest.mkpath(rel);
            continue;
        }
        total += qint64(st.m_uncomp_size);
        if (total > limits.maxTotalBytes) {
            if (error) *error = QStringLiteral("Archive expands beyond the safety limit (possible zip bomb)");
            return false;
        }
        QFileInfo ti(target);
        if (!QDir().mkpath(ti.absolutePath())) {
            if (skipped) skipped->append(raw);
            continue;
        }
        // Second line of defence against symlinked parents escaping the destination.
        const QString parentCanonical = QFileInfo(ti.absolutePath()).canonicalFilePath();
        if (!parentCanonical.startsWith(destCanonical)) {
            if (skipped) skipped->append(raw);
            continue;
        }
        QFile out(target);
        if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            if (skipped) skipped->append(raw);
            continue;
        }
        if (!mz_zip_reader_extract_to_callback(&a.zip, i, writeFunc, &out, 0)) {
            out.close();
            out.remove();
            if (skipped) skipped->append(raw);
            continue;
        }
    }
    return true;
}
