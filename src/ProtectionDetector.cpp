#include "ProtectionDetector.h"

#include "Scanner.h"
#include "ZipExtractor.h"

#include <QFileInfo>
#include <QRegularExpression>

namespace {

const qint64 kMaxRead = 1536 * 1024;

struct Signature { const char *product; const char *pattern; };

// File names that commercial protectors leave in an APK.
const Signature kSignatures[] = {
    { "Qihoo 360 Jiagu",      "(?:^|/)libjiagu\\w*\\.so$|(?:^|/)libprotectClass\\.so$" },
    { "Tencent Legu",         "(?:^|/)libshell[ax]?-[\\w.]+\\.so$|(?:^|/)libshell\\.so$|^assets/(?:tosversion|0OO00l111l1l|0OO00oo01l1l|o0oooOO0ooOo\\.dat)$" },
    { "Bangcle / SecNeo",     "(?:^|/)lib(?:secexe|secmain|SecShell(?:-x86)?|DexHelper(?:-x86)?)\\.so$|^assets/secData0\\.jar$" },
    { "Ijiami",               "^assets/(?:ijiami\\.dat|ijm_lib/|IJMDal\\.Data)|(?:^|/)ijiami\\d?\\.ajm$" },
    { "Baidu Protect",        "(?:^|/)libbaiduprotect\\w*\\.so$" },
    { "NetEase Yidun",        "(?:^|/)libnesec\\.so$|^assets/nedata\\.db$" },
    { "Alibaba",              "(?:^|/)libmobisec\\w*\\.so$" },
    { "DexProtector",         "(?:^|/)libdexprotector[\\w.]*\\.so$|^assets/(?:dp\\.(?:arm|x86)[\\w.-]*|classes\\d*\\.dex\\.dat)$" },
    { "AppSealing",           "(?:^|/)libcovault[\\w-]*\\.so$|^assets/(?:AppSealing/|appsealing\\.dex$|sealed\\d\\.dex$)" },
    { "AppGuard",             "(?:^|/)libAppGuard[\\w-]*\\.so$|^assets/(?:appguard/|AppGuard)" },
    { "LIAPP",                "(?:^|/)LIAPPEgg|^assets/LIAPP\\.ini$|(?:^|/)LIAPPClient\\.sc$" },
    { "AppSuit",              "(?:^|/)libAppSuit\\.so$|^assets/appsuit/" },
    { "DxShield",             "(?:^|/)libdxbase\\.so$|^assets/DXINFO\\.XML$" },
    { "APKProtect",           "(?:^|/)libAPKProtect\\.so$|(?:^|/)libapkprotect\\.so$|^assets/apkprotect" },
    { "Virbox Protector",     "(?:^|/)libv\\+\\+(?:_64)?\\.so$" },
    { "Promon SHIELD",        "(?:^|/)libshield\\.so$" },
    { "NQ Shield",            "(?:^|/)libnqshield\\.so$" },
    { "Eversafe",             "(?:^|/)libeversafe(?:-loader)?\\.so$" }
};

QString classPath(const QString &component)
{
    QString p = component;
    p.replace(QLatin1Char('.'), QLatin1Char('/'));
    const int inner = p.indexOf(QLatin1Char('$'));
    if (inner > 0)
        p = p.left(inner);
    return QStringLiteral("sources/") + p + QStringLiteral(".java");
}

bool isCode(const QString &rel)
{
    return rel.startsWith(QLatin1String("sources/")) && rel.endsWith(QLatin1String(".java"))
           && !rel.endsWith(QLatin1String("/R.java")) && !rel.endsWith(QLatin1String("/BuildConfig.java"));
}

const QRegularExpression &renamedClass()
{
    static const QRegularExpression re(QStringLiteral("/\\* (?:JADX INFO: )?renamed from: ([\\w.$]+)[^*]*\\*/\\s*(?:/\\*[^*]*\\*/\\s*)*"
                                                      "(?:@[^\\n]*\\s*)*(?:(?:public|final|abstract|static)\\s+)*(?:class|interface|enum)\\b"));
    return re;
}

} // namespace

QString ProtectionInfo::level() const
{
    if (!checked) return QStringLiteral("not-checked");
    if (packed) return QStringLiteral("packed");
    if (encryptedStrings) return QStringLiteral("strings-encrypted");
    if (obfuscated) return QStringLiteral("obfuscated");
    return product.isEmpty() ? QStringLiteral("none") : QStringLiteral("protector");
}

QStringList ProtectionInfo::warnings() const
{
    QStringList w;
    if (!checked || !isProtected())
        return w;
    const QString by = product.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(product);
    if (packed) {
        w << QStringLiteral("INCOMPLETE RESULTS: this app is packed%1. Its own code is hidden, so only the manifest, layouts and "
                            "resources were really checked. Few findings here do not mean the app is safe. "
                            "Scan the source project, or the APK from before the protection step.").arg(by);
    } else {
        if (encryptedStrings)
            w << QStringLiteral("INCOMPLETE RESULTS: this app's text strings are encrypted%1. Hard-coded keys, HTTP addresses, "
                                "logged secrets and similar issues can be missed. Scan the source project, or the APK from "
                                "before the protection step.").arg(by);
        else if (!product.isEmpty())
            w << QStringLiteral("Files of an app protector were found%1. The code looks readable, but parts of it may be hidden.").arg(by);
        if (obfuscated)
            w << QStringLiteral("This app is obfuscated (about %1% of its classes are renamed). Rules that rely on names can miss issues. "
                                "Put the build's mapping.txt next to the APK and scan again to restore the names.").arg(renamedPercent);
    }
    if (absenceUnreliable())
        w << QStringLiteral("Checks for missing protections (pinning, root, tamper and debugger detection) were left out, "
                            "because hidden code cannot show whether they exist.");
    if (!evidence.isEmpty())
        w << QStringLiteral("Evidence: %1").arg(evidence.join(QStringLiteral("; ")));
    return w;
}

QString ProtectionDetector::productFromEntries(const QStringList &entries, QString *evidence)
{
    for (size_t s = 0; s < sizeof(kSignatures) / sizeof(kSignatures[0]); ++s) {
        const QRegularExpression re(QString::fromLatin1(kSignatures[s].pattern));
        for (int i = 0; i < entries.size(); ++i) {
            if (!re.match(entries.at(i)).hasMatch())
                continue;
            if (evidence)
                *evidence = entries.at(i);
            return QString::fromLatin1(kSignatures[s].product);
        }
    }
    return QString();
}

ProtectionInfo ProtectionDetector::detect(const QString &packagePath, const QString &root,
                                          const QStringList &sourceFiles, const QStringList &components,
                                          const QSet<QString> &libraryFiles, bool namesRestored)
{
    ProtectionInfo info;
    info.checked = true;
    info.namesRestored = namesRestored;

    QString file;
    info.product = productFromEntries(ZipExtractor::list(packagePath, 0), &file);
    if (!info.product.isEmpty())
        info.evidence << QStringLiteral("%1 file %2").arg(info.product, file);

    // 1. Renamed classes and encrypted literals.
    static const QRegularExpression call(QStringLiteral("\\b[A-Za-z_]\\w*\\.\\w{1,3}\\(\\s*\"((?:[^\"\\\\\\n]|\\\\.)+)\"\\s*[,)]"));
    static const QRegularExpression control(QStringLiteral("\\\\u00(?:[01][0-9a-fA-F]|7[fF]|[89][0-9a-fA-F])|[\\x{01}-\\x{08}\\x{0e}-\\x{1f}\\x{7f}-\\x{9f}]"));
    QSet<QString> present;
    int classes = 0, renamed = 0, scrambled = 0;
    for (int i = 0; i < sourceFiles.size(); ++i) {
        const QString &rel = sourceFiles.at(i);
        if (!isCode(rel))
            continue;
        present.insert(rel);
        if (libraryFiles.contains(rel))
            continue;
        ++classes;
        const QString text = Scanner::readText(root + QLatin1Char('/') + rel, kMaxRead);
        const QRegularExpressionMatch rm = renamedClass().match(text);
        QString name = QFileInfo(rel).completeBaseName();
        if (rm.hasMatch()) {
            QString original = rm.captured(1);
            present.insert(classPath(original));
            name = original.section(QLatin1Char('.'), -1);
        }
        if (name.size() <= 3)
            ++renamed;
        QRegularExpressionMatchIterator it = call.globalMatch(text);
        while (it.hasNext()) {
            if (control.match(it.next().captured(1)).hasMatch())
                ++scrambled;
        }
    }
    info.renamedPercent = classes > 0 ? 100 * renamed / classes : 0;
    info.obfuscated = !namesRestored && renamed >= 5 && info.renamedPercent >= 25;
    if (info.obfuscated)
        info.evidence << QStringLiteral("%1 of %2 classes have 1-3 letter names").arg(renamed).arg(classes);
    info.encryptedStrings = scrambled >= 10;
    if (info.encryptedStrings)
        info.evidence << QStringLiteral("%1 unreadable text values are passed to a decoder").arg(scrambled);

    // 2. Every component in the manifest must have a class. A packer leaves the manifest intact
    //    but moves the classes elsewhere, so most of them are missing. Known libraries are not counted.
    //    Dynamic-feature modules can explain a few missing classes, hence the majority test.
    QStringList missing;
    for (int i = 0; i < components.size(); ++i) {
        const QString path = classPath(components.at(i));
        if (libraryFiles.contains(path))
            continue;
        ++info.componentsDeclared;
        if (!present.contains(path))
            missing << components.at(i);
    }
    info.componentsMissing = missing.size();
    if (!missing.isEmpty() && missing.size() * 2 >= info.componentsDeclared) {
        info.packed = true;
        info.evidence << QStringLiteral("%1 of %2 screens and services in the manifest have no code in the APK, for example %3")
                             .arg(missing.size()).arg(info.componentsDeclared).arg(missing.first());
    } else if (classes == 0) {
        info.packed = true;
        info.evidence << QStringLiteral("no readable app class was found");
    }
    return info;
}

QSet<QString> ProtectionDetector::renamedLibraryFiles(const QString &root, const QStringList &sourceFiles,
                                                      const QString &appId, const QStringList &components,
                                                      const QSet<QString> &libraryFiles)
{
    // The app's own packages: packages of its components, preferring those that share the first two
    // parts of the application id (which may differ from the code package).
    QHash<QString, int> packages;
    for (int i = 0; i < components.size(); ++i) {
        if (!libraryFiles.contains(classPath(components.at(i))))
            ++packages[components.at(i).section(QLatin1Char('.'), 0, -2)];
    }
    QSet<QString> own;
    const QString stem = appId.section(QLatin1Char('.'), 0, 1).toLower() + QLatin1Char('.');
    QString most;
    for (QHash<QString, int>::const_iterator it = packages.constBegin(); it != packages.constEnd(); ++it) {
        if ((it.key().toLower() + QLatin1Char('.')).startsWith(stem))
            own.insert(it.key());
        if (most.isEmpty() || it.value() > packages.value(most))
            most = it.key();
    }
    if (own.isEmpty() && !most.isEmpty())
        own.insert(most);
    QSet<QString> out;
    if (own.isEmpty())
        return out;   // cannot tell: treat everything as the app's code

    QStringList quoted;
    for (QSet<QString>::const_iterator it = own.constBegin(); it != own.constEnd(); ++it)
        quoted << QRegularExpression::escape(*it);
    if (!appId.isEmpty() && !own.contains(appId))
        quoted << QRegularExpression::escape(appId);
    const QRegularExpression usesOwn(QStringLiteral("\\b(?:%1)\\.\\w").arg(quoted.join(QLatin1Char('|'))));
    static const QRegularExpression import(QStringLiteral("^import (?:static )?([\\w.$]+);"), QRegularExpression::MultilineOption);
    static const QRegularExpression localUse(QStringLiteral("(?:\\bnew |\\bextends |[(=,!] ?|^\\s+|\\breturn )(\\w+)(?=[(.<]| \\w)"), QRegularExpression::MultilineOption);
    static const QRegularExpression qualifiedUse(QStringLiteral("\\b(?:new|extends|implements) ((?:\\w+\\.)+\\w+)|(?<![\\w.])((?:\\w+\\.)+\\w+)\\.\\w+\\("));

    QHash<QString, QString> pending;   // class name -> file, not (yet) tied to the app
    QStringList queue;
    QHash<QString, QStringList> imports;
    for (int i = 0; i < sourceFiles.size(); ++i) {
        const QString &rel = sourceFiles.at(i);
        if (!isCode(rel) || libraryFiles.contains(rel))
            continue;
        QString cls = rel.mid(8, rel.size() - 13);
        cls.replace(QLatin1Char('/'), QLatin1Char('.'));
        const QString text = Scanner::readText(root + QLatin1Char('/') + rel, kMaxRead);
        QStringList &im = imports[cls];
        QRegularExpressionMatchIterator it = import.globalMatch(text);
        while (it.hasNext())
            im << it.next().captured(1);
        // classes of the same package are used without an import: `new b(`, `b.a(`, `b x`
        const QString package = cls.section(QLatin1Char('.'), 0, -2) + QLatin1Char('.');
        QRegularExpressionMatchIterator lt = localUse.globalMatch(text);
        while (lt.hasNext())
            im << package + lt.next().captured(1);
        // jadx writes the full name when short names clash: `new a.b(`, `a.b.c(`
        QRegularExpressionMatchIterator qt = qualifiedUse.globalMatch(text);
        while (qt.hasNext()) {
            const QRegularExpressionMatch qm = qt.next();
            im << (qm.captured(1).isEmpty() ? qm.captured(2) : qm.captured(1));
        }
        if (text.isEmpty() || own.contains(cls.section(QLatin1Char('.'), 0, -2)) || usesOwn.match(text).hasMatch())
            queue << cls;              // unreadable files stay with the app, to be safe
        else
            pending.insert(cls, rel);
    }
    // Helpers the app reaches (crypto, network, storage ...) are kept too, two levels deep: calling the
    // app's own code "library" is the worse mistake, but following every use would reach all libraries.
    for (int depth = 0; depth < 2; ++depth) {
        QStringList reached;
        for (int i = 0; i < queue.size(); ++i) {
            const QStringList im = imports.value(queue.at(i));
            for (int k = 0; k < im.size(); ++k)
                if (pending.remove(im.at(k)) > 0)
                    reached << im.at(k);
        }
        queue = reached;
    }
    for (QHash<QString, QString>::const_iterator it = pending.constBegin(); it != pending.constEnd(); ++it)
        out.insert(it.value());
    return out;
}
