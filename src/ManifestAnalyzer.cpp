#include "ManifestAnalyzer.h"

#include <QSet>
#include <QFile>
#include <QMap>
#include <QRegularExpression>
#include <QXmlStreamReader>

namespace {

const char *kAndroidNs = "http://schemas.android.com/apk/res/android";

struct Component {
    QString tag;
    QString name;
    QString exported;       // "", "true", "false"
    QString permission;
    QString readPermission;
    QString writePermission;
    QString grantUri;
    QString taskAffinity;
    bool hasIntentFilter = false;
    bool hasMain = false;
    bool hasLauncher = false;
    bool browsable = false;
    QStringList actions;
    QStringList schemes;
    int line = 0;
};

QString attr(const QXmlStreamAttributes &a, const char *name)
{
    if (a.hasAttribute(QLatin1String(kAndroidNs), QLatin1String(name)))
        return a.value(QLatin1String(kAndroidNs), QLatin1String(name)).toString();
    // jadx sometimes keeps the prefix without a namespace declaration
    const QString prefixed = QStringLiteral("android:") + QLatin1String(name);
    if (a.hasAttribute(prefixed))
        return a.value(prefixed).toString();
    return QString();
}

class Builder {
public:
    Builder(const QString &abs, const QString &rel, const QStringList &lines)
        : m_abs(abs), m_rel(rel), m_lines(lines) {}

    void add(const QString &id, int sev, const QString &category, const QString &title,
             const QString &masvs, const QString &cwe, int line, const QString &description,
             const QString &recommendation, const QString &fixCode, const QString &fixedLine = QString(),
             const QString &confidence = QStringLiteral("high"), int overrideLine = 0)
    {
        if (overrideLine > 0)
            line = overrideLine;
        Finding f;
        f.ruleId = id;
        f.title = title;
        f.severity = sev;
        f.category = category;
        f.masvs = masvs;
        f.cwe = cwe;
        f.confidence = confidence;
        f.filePath = m_abs;
        f.relPath = m_rel;
        f.line = qMax(1, line);
        f.endLine = f.line;
        f.column = 1;
        f.snippet = (line >= 1 && line <= m_lines.size()) ? m_lines.at(line - 1) : QString();
        f.description = description;
        f.recommendation = recommendation;
        f.fixCode = fixCode;
        f.language = QStringLiteral("xml");
        if (!fixedLine.isEmpty() && fixedLine != f.snippet)
            f.fixedLine = fixedLine;
        out.append(f);
    }

    QString lineText(int line) const
    {
        return (line >= 1 && line <= m_lines.size()) ? m_lines.at(line - 1) : QString();
    }

    FindingList out;

private:
    QString m_abs, m_rel;
    QStringList m_lines;
};

QString setAttrInLine(const QString &line, const QString &attrName, const QString &value)
{
    QString l = line;
    const QRegularExpression re(QStringLiteral("android:%1\\s*=\\s*\"[^\"]*\"").arg(attrName));
    if (re.match(l).hasMatch())
        return l.replace(re, QStringLiteral("android:%1=\"%2\"").arg(attrName, value));
    return QString();
}

// Line (1-based) of android:<attr> inside the element starting at startLine, or startLine.
int attrLineFrom(const QStringList &lines, int startLine, const QString &attrName)
{
    const QString needle = QStringLiteral("android:") + attrName;
    for (int l = startLine; l >= 1 && l <= lines.size() && l < startLine + 40; ++l) {
        if (lines.at(l - 1).contains(needle))
            return l;
        if (l > startLine && lines.at(l - 1).contains(QLatin1Char('>')) && !lines.at(l - 1).contains(needle))
            if (lines.at(l - 1).trimmed().endsWith(QLatin1Char('>')))
                break;
    }
    return startLine;
}

} // namespace

FindingList ManifestAnalyzer::analyze(const QString &absPath, const QString &relPath, Info *info) const
{
    QFile f(absPath);
    if (!f.open(QIODevice::ReadOnly))
        return FindingList();
    const QByteArray data = f.readAll();
    const QString text = QString::fromUtf8(data);
    QStringList lines = text.split(QLatin1Char('\n'));
    for (int i = 0; i < lines.size(); ++i)
        if (lines.at(i).endsWith(QLatin1Char('\r')))
            lines[i].chop(1);

    Builder b(absPath, relPath, lines);
    Info localInfo;
    Info &inf = info ? *info : localInfo;

    QXmlStreamReader xml(data);
    QVector<Component> stack;
    bool sawApplication = false;
    bool sawUsesSdk = false;
    QString allowBackup, debuggable, cleartext, networkConfig, testOnly, fullBackupContent, dataExtractionRules;
    int applicationLine = 1, manifestLine = 1;
    QMap<QString, QString> customPermLevels;   // permission name -> protectionLevel
    QMap<QString, int> customPermLines;
    QList<Component> finished;
    QMap<QString, int> usesPermissionLines;

    while (!xml.atEnd()) {
        const QXmlStreamReader::TokenType t = xml.readNext();
        if (t == QXmlStreamReader::StartElement) {
            const QString tag = xml.name().toString();
            const QXmlStreamAttributes a = xml.attributes();
            // lineNumber() points at the end of the start tag; report the line where the tag opens.
            int line = int(xml.lineNumber());
            const QString opener = QLatin1Char('<') + tag;
            for (int l = line; l >= 1 && l > line - 60; --l) {
                if (lines.at(l - 1).contains(opener)) {
                    line = l;
                    break;
                }
            }
            if (tag == QLatin1String("manifest")) {
                manifestLine = line;
                inf.packageName = a.value(QStringLiteral("package")).toString();
            } else if (tag == QLatin1String("uses-sdk")) {
                sawUsesSdk = true;
                bool ok = false;
                int v = attr(a, "minSdkVersion").toInt(&ok);
                if (ok) inf.minSdk = v;
                v = attr(a, "targetSdkVersion").toInt(&ok);
                if (ok) inf.targetSdk = v;
                if (inf.targetSdk >= 0 && inf.targetSdk < 34) {
                    b.add(QStringLiteral("MAN-TARGET-SDK-OLD"), Severity::Medium, QStringLiteral("Quality"),
                          QStringLiteral("targetSdkVersion is outdated (%1)").arg(inf.targetSdk),
                          QStringLiteral("MASVS-CODE-3"), QStringLiteral("CWE-1104"), line,
                          QStringLiteral("Apps targeting old API levels miss platform security defaults (e.g. implicit intent "
                                         "restrictions, exported-flag enforcement, cleartext blocking) and Google Play "
                                         "rejects updates that do not target a recent API level."),
                          QStringLiteral("Raise targetSdk to the level required by Google Play (35 or newer) and re-test "
                                         "behaviour changes."),
                          QStringLiteral("// build.gradle(.kts)\nandroid {\n    defaultConfig {\n        minSdk = 24\n        targetSdk = 35\n    }\n}"));
                }
                if (inf.minSdk >= 0 && inf.minSdk < 23) {
                    b.add(QStringLiteral("MAN-MIN-SDK-LOW"), Severity::Low, QStringLiteral("Security"),
                          QStringLiteral("minSdkVersion %1 allows very old, unpatched Android versions").arg(inf.minSdk),
                          QStringLiteral("MASVS-CODE-3"), QStringLiteral("CWE-1104"), line,
                          QStringLiteral("Android < 6.0 lacks runtime permissions, modern Keystore features (hardware-backed AES/HMAC keys) "
                                         "and receives no security patches. Payment apps should not run on them."),
                          QStringLiteral("Set minSdk to at least 23 (24+ recommended) so Keystore-backed AES-GCM and "
                                         "network security config are available on every device."),
                          QStringLiteral("android {\n    defaultConfig {\n        minSdk = 24\n    }\n}"));
                }
            } else if (tag == QLatin1String("uses-permission") || tag == QLatin1String("uses-permission-sdk-23")) {
                const QString name = attr(a, "name");
                inf.permissions << name;
                usesPermissionLines.insert(name, line);
            } else if (tag == QLatin1String("permission")) {
                const QString name = attr(a, "name");
                customPermLevels.insert(name, attr(a, "protectionLevel"));
                customPermLines.insert(name, line);
            } else if (tag == QLatin1String("application")) {
                sawApplication = true;
                applicationLine = line;
                inf.applicationLine = line;
                allowBackup = attr(a, "allowBackup");
                debuggable = attr(a, "debuggable");
                cleartext = attr(a, "usesCleartextTraffic");
                networkConfig = attr(a, "networkSecurityConfig");
                testOnly = attr(a, "testOnly");
                fullBackupContent = attr(a, "fullBackupContent");
                dataExtractionRules = attr(a, "dataExtractionRules");
            } else if (tag == QLatin1String("activity") || tag == QLatin1String("activity-alias")
                       || tag == QLatin1String("service") || tag == QLatin1String("receiver")
                       || tag == QLatin1String("provider")) {
                Component c;
                c.tag = tag;
                c.name = attr(a, "name");
                c.exported = attr(a, "exported");
                c.permission = attr(a, "permission");
                c.readPermission = attr(a, "readPermission");
                c.writePermission = attr(a, "writePermission");
                c.grantUri = attr(a, "grantUriPermissions");
                c.taskAffinity = a.hasAttribute(QLatin1String(kAndroidNs), QLatin1String("taskAffinity"))
                                     ? attr(a, "taskAffinity") : QStringLiteral("<unset>");
                c.line = line;
                stack.append(c);
                if (tag != QLatin1String("activity-alias") && !c.name.isEmpty()) {
                    QString cls = c.name;
                    if (cls.startsWith(QLatin1Char('.')))
                        cls.prepend(inf.packageName);
                    else if (!cls.contains(QLatin1Char('.')))
                        cls.prepend(inf.packageName + QLatin1Char('.'));
                    inf.components << cls;
                }
            } else if (!stack.isEmpty()) {
                Component &c = stack.last();
                if (tag == QLatin1String("intent-filter")) {
                    c.hasIntentFilter = true;
                } else if (tag == QLatin1String("action")) {
                    c.actions << attr(a, "name");
                    if (c.actions.last() == QLatin1String("android.intent.action.MAIN"))
                        c.hasMain = true;
                } else if (tag == QLatin1String("category")) {
                    const QString n = attr(a, "name");
                    if (n == QLatin1String("android.intent.category.LAUNCHER") || n == QLatin1String("android.intent.category.LEANBACK_LAUNCHER"))
                        c.hasLauncher = true;
                    if (n == QLatin1String("android.intent.category.BROWSABLE"))
                        c.browsable = true;
                } else if (tag == QLatin1String("data")) {
                    const QString s = attr(a, "scheme");
                    if (!s.isEmpty())
                        c.schemes << s;
                }
            }
        } else if (t == QXmlStreamReader::EndElement) {
            const QString tag = xml.name().toString();
            if (!stack.isEmpty() && stack.last().tag == tag) {
                finished.append(stack.last());
                stack.removeLast();
            }
        }
    }
    if (xml.hasError() && !sawApplication)
        return FindingList();   // not a readable text manifest (e.g. binary AXML)

    if (debuggable == QLatin1String("true")) {
        b.add(QStringLiteral("MAN-DEBUGGABLE"), Severity::Critical, QStringLiteral("Security"),
              QStringLiteral("Application is debuggable"), QStringLiteral("MASVS-RESILIENCE-4"), QStringLiteral("CWE-489"),
              applicationLine,
              QStringLiteral("android:debuggable=\"true\" lets anyone with USB/ADB access attach a debugger, dump memory "
                             "(keys, tokens, card data) and run code as the app via run-as."),
              QStringLiteral("Remove android:debuggable from the manifest; the build system sets it per build type. "
                             "Never ship a debuggable release build."),
              QStringLiteral("<application\n    android:debuggable=\"false\"\n    ... >"),
              setAttrInLine(b.lineText(attrLineFrom(lines, applicationLine, QStringLiteral("debuggable"))), QStringLiteral("debuggable"), QStringLiteral("false")),
              QStringLiteral("high"), attrLineFrom(lines, applicationLine, QStringLiteral("debuggable")));
    }
    if (testOnly == QLatin1String("true")) {
        b.add(QStringLiteral("MAN-TEST-ONLY"), Severity::High, QStringLiteral("Quality"),
              QStringLiteral("Application is marked testOnly"), QStringLiteral("MASVS-CODE-1"), QStringLiteral("CWE-489"),
              applicationLine,
              QStringLiteral("android:testOnly=\"true\" indicates a test build was packaged; such builds are not meant for distribution."),
              QStringLiteral("Build the release variant from Android Studio / Gradle (assembleRelease) which does not set testOnly."),
              QStringLiteral("<application ... > <!-- no android:testOnly attribute -->"),
              setAttrInLine(b.lineText(attrLineFrom(lines, applicationLine, QStringLiteral("testOnly"))), QStringLiteral("testOnly"), QStringLiteral("false")),
              QStringLiteral("high"), attrLineFrom(lines, applicationLine, QStringLiteral("testOnly")));
    }
    if (sawApplication && allowBackup != QLatin1String("false")) {
        const bool hasRules = !fullBackupContent.isEmpty() || !dataExtractionRules.isEmpty();
        b.add(QStringLiteral("MAN-ALLOW-BACKUP"), hasRules ? Severity::Low : Severity::Medium, QStringLiteral("Security"),
              allowBackup.isEmpty() ? QStringLiteral("android:allowBackup not set (defaults to true)")
                                    : QStringLiteral("Application data backup is enabled"),
              QStringLiteral("MASVS-STORAGE-2"), QStringLiteral("CWE-530"), applicationLine,
              QStringLiteral("With backups enabled, app-private data (SharedPreferences, databases, tokens) can be copied via "
                             "adb backup / cloud backup and restored onto another device.%1")
                  .arg(hasRules ? QStringLiteral(" Backup rules are configured, verify they exclude all sensitive files.") : QString()),
              QStringLiteral("Set android:allowBackup=\"false\" for payment apps, or provide dataExtractionRules / "
                             "fullBackupContent that exclude all credential and payment data."),
              QStringLiteral("<application\n    android:allowBackup=\"false\"\n    android:fullBackupContent=\"false\"\n    android:dataExtractionRules=\"@xml/data_extraction_rules\"\n    ... >\n\n<!-- res/xml/data_extraction_rules.xml -->\n<data-extraction-rules>\n    <cloud-backup>\n        <exclude domain=\"root\" />\n        <exclude domain=\"sharedpref\" />\n        <exclude domain=\"database\" />\n    </cloud-backup>\n    <device-transfer>\n        <exclude domain=\"root\" />\n    </device-transfer>\n</data-extraction-rules>"),
              allowBackup.isEmpty() ? QString() : setAttrInLine(b.lineText(attrLineFrom(lines, applicationLine, QStringLiteral("allowBackup"))), QStringLiteral("allowBackup"), QStringLiteral("false")),
              QStringLiteral("high"), attrLineFrom(lines, applicationLine, QStringLiteral("allowBackup")));
    }
    if (cleartext == QLatin1String("true")) {
        b.add(QStringLiteral("MAN-CLEARTEXT"), Severity::High, QStringLiteral("Security"),
              QStringLiteral("Cleartext (HTTP) traffic is allowed app-wide"), QStringLiteral("MASVS-NETWORK-1"),
              QStringLiteral("CWE-319"), applicationLine,
              QStringLiteral("android:usesCleartextTraffic=\"true\" permits unencrypted HTTP for every host, exposing "
                             "payment requests, tokens and PII to network attackers."),
              QStringLiteral("Set usesCleartextTraffic=\"false\" and use a network security config; allow cleartext only for "
                             "specific debug hosts inside <debug-overrides> if really required."),
              QStringLiteral("<application\n    android:usesCleartextTraffic=\"false\"\n    android:networkSecurityConfig=\"@xml/network_security_config\"\n    ... >"),
              setAttrInLine(b.lineText(attrLineFrom(lines, applicationLine, QStringLiteral("usesCleartextTraffic"))), QStringLiteral("usesCleartextTraffic"), QStringLiteral("false")),
              QStringLiteral("high"), attrLineFrom(lines, applicationLine, QStringLiteral("usesCleartextTraffic")));
    }
    if (sawApplication && networkConfig.isEmpty()) {
        b.add(QStringLiteral("MAN-NO-NSC"), Severity::Low, QStringLiteral("Security"),
              QStringLiteral("No network security configuration declared"), QStringLiteral("MASVS-NETWORK-2"),
              QStringLiteral("CWE-295"), applicationLine,
              QStringLiteral("Without android:networkSecurityConfig the app relies on platform defaults: no certificate "
                             "pinning, and on API < 28 cleartext traffic is allowed."),
              QStringLiteral("Add a network security config that disables cleartext and pins the certificates of your "
                             "payment / API backends (with a backup pin and expiration)."),
              QStringLiteral("<!-- AndroidManifest.xml -->\n<application android:networkSecurityConfig=\"@xml/network_security_config\" ...>\n\n<!-- res/xml/network_security_config.xml -->\n<network-security-config>\n    <base-config cleartextTrafficPermitted=\"false\">\n        <trust-anchors>\n            <certificates src=\"system\" />\n        </trust-anchors>\n    </base-config>\n    <domain-config cleartextTrafficPermitted=\"false\">\n        <domain includeSubdomains=\"true\">api.yourpay.com</domain>\n        <pin-set expiration=\"2027-12-31\">\n            <pin digest=\"SHA-256\">PRIMARY_SPKI_SHA256_BASE64=</pin>\n            <pin digest=\"SHA-256\">BACKUP_SPKI_SHA256_BASE64=</pin>\n        </pin-set>\n    </domain-config>\n</network-security-config>"));
    }

    // Exported components
    for (int i = 0; i < finished.size(); ++i) {
        const Component &c = finished.at(i);
        inf.activities += (c.tag == QLatin1String("activity") || c.tag == QLatin1String("activity-alias")) ? 1 : 0;
        inf.services += c.tag == QLatin1String("service") ? 1 : 0;
        inf.receivers += c.tag == QLatin1String("receiver") ? 1 : 0;
        inf.providers += c.tag == QLatin1String("provider") ? 1 : 0;

        const bool explicitExported = c.exported == QLatin1String("true");
        const bool implicitExported = c.exported.isEmpty() && c.hasIntentFilter;
        const bool isLauncher = c.hasMain && c.hasLauncher;
        const QString compLine = b.lineText(c.line);

        if (c.exported.isEmpty() && c.hasIntentFilter && (inf.targetSdk < 0 || inf.targetSdk >= 31)) {
            b.add(QStringLiteral("MAN-EXPORTED-MISSING"), Severity::Medium, QStringLiteral("Quality"),
                  QStringLiteral("<%1> %2 has an intent-filter but no android:exported").arg(c.tag, c.name),
                  QStringLiteral("MASVS-PLATFORM-1"), QStringLiteral("CWE-926"), c.line,
                  QStringLiteral("Since Android 12 (API 31) components with intent filters must declare android:exported "
                                 "explicitly; the build fails or installation is rejected otherwise, and older targets "
                                 "silently export the component."),
                  QStringLiteral("Declare android:exported explicitly. Use \"false\" unless other apps must start the component."),
                  QStringLiteral("<%1\n    android:name=\"%2\"\n    android:exported=\"false\">\n    ...\n</%1>").arg(c.tag, c.name));
        }

        if (!(explicitExported || implicitExported) || isLauncher)
            continue;
        // Receivers that only listen for protected system broadcasts (only the OS can send them)
        // and services bound by the system through a BIND_* permission are not attack surface.
        if (c.tag == QLatin1String("receiver") && !c.actions.isEmpty()) {
            static const QSet<QString> systemOnly = QSet<QString>()
                << QStringLiteral("android.intent.action.BOOT_COMPLETED") << QStringLiteral("android.intent.action.LOCKED_BOOT_COMPLETED")
                << QStringLiteral("android.intent.action.MY_PACKAGE_REPLACED") << QStringLiteral("android.intent.action.PACKAGE_REPLACED")
                << QStringLiteral("android.appwidget.action.APPWIDGET_UPDATE") << QStringLiteral("android.appwidget.action.APPWIDGET_ENABLED")
                << QStringLiteral("android.appwidget.action.APPWIDGET_DISABLED") << QStringLiteral("android.appwidget.action.APPWIDGET_DELETED")
                << QStringLiteral("android.appwidget.action.APPWIDGET_OPTIONS_CHANGED") << QStringLiteral("android.intent.action.TIMEZONE_CHANGED")
                << QStringLiteral("android.intent.action.TIME_SET") << QStringLiteral("android.intent.action.LOCALE_CHANGED")
                << QStringLiteral("android.intent.action.ACTION_POWER_CONNECTED") << QStringLiteral("android.intent.action.ACTION_POWER_DISCONNECTED")
                << QStringLiteral("android.intent.action.DEVICE_STORAGE_LOW") << QStringLiteral("android.intent.action.USER_PRESENT")
                << QStringLiteral("android.net.conn.CONNECTIVITY_CHANGE") << QStringLiteral("android.intent.action.QUICKBOOT_POWERON");
            bool allSystem = true;
            for (int k = 0; k < c.actions.size() && allSystem; ++k)
                allSystem = systemOnly.contains(c.actions.at(k));
            if (allSystem)
                continue;
        }
        const bool protectedByPerm = !c.permission.isEmpty()
                                     || (c.tag == QLatin1String("provider") && !c.readPermission.isEmpty() && !c.writePermission.isEmpty());
        if (protectedByPerm) {
            const QString perm = c.permission.isEmpty() ? c.readPermission : c.permission;
            const QString level = customPermLevels.value(perm);
            if (customPermLevels.contains(perm) && !level.contains(QLatin1String("signature"))) {
                b.add(QStringLiteral("MAN-WEAK-PERMISSION"), Severity::Medium, QStringLiteral("Security"),
                      QStringLiteral("%1 is protected by a non-signature permission").arg(c.name),
                      QStringLiteral("MASVS-PLATFORM-1"), QStringLiteral("CWE-280"), c.line,
                      QStringLiteral("Permission %1 has protectionLevel \"%2\"; any installed app can request it and "
                                     "interact with this component.").arg(perm, level.isEmpty() ? QStringLiteral("normal") : level),
                      QStringLiteral("Use android:protectionLevel=\"signature\" for permissions that guard internal components."),
                      QStringLiteral("<permission\n    android:name=\"%1\"\n    android:protectionLevel=\"signature\" />").arg(perm));
            }
            continue;
        }

        if (c.tag == QLatin1String("activity") || c.tag == QLatin1String("activity-alias")) {
            const bool deepLink = c.browsable && !c.schemes.isEmpty();
            b.add(deepLink ? QStringLiteral("MAN-DEEPLINK") : QStringLiteral("MAN-EXPORTED-ACTIVITY"),
                  Severity::Medium, QStringLiteral("Security"),
                  deepLink ? QStringLiteral("Deep link entry point %1 (%2://)").arg(c.name, c.schemes.join(QStringLiteral(", ")))
                           : QStringLiteral("Exported activity without permission: %1").arg(c.name),
                  QStringLiteral("MASVS-PLATFORM-1"), QStringLiteral("CWE-926"), c.line,
                  deepLink ? QStringLiteral("This activity can be launched from any web page or app via a URL. Every "
                                            "parameter (amount, payee, callback URL, token) is attacker controlled; payment "
                                            "deep links are a common source of fraud and open-redirect bugs.")
                           : QStringLiteral("Any app on the device can start this activity and pass arbitrary extras, "
                                            "which can bypass authentication flows or trigger payment screens."),
                  deepLink ? QStringLiteral("Validate every deep link parameter server-side, require user confirmation and "
                                            "re-authentication before any payment, prefer verified App Links (https + autoVerify), "
                                            "and never forward a URL from the link into a WebView without an allow-list.")
                           : QStringLiteral("Set android:exported=\"false\" unless it must be reachable by other apps; otherwise "
                                            "protect it with a signature permission and validate all intent extras."),
                  deepLink ? QStringLiteral("<activity android:name=\"%1\" android:exported=\"true\">\n    <intent-filter android:autoVerify=\"true\">\n        <action android:name=\"android.intent.action.VIEW\" />\n        <category android:name=\"android.intent.category.DEFAULT\" />\n        <category android:name=\"android.intent.category.BROWSABLE\" />\n        <data android:scheme=\"https\" android:host=\"pay.example.com\" android:pathPrefix=\"/checkout\" />\n    </intent-filter>\n</activity>").arg(c.name)
                           : QStringLiteral("<activity\n    android:name=\"%1\"\n    android:exported=\"false\" />").arg(c.name),
                  deepLink ? QString() : setAttrInLine(compLine, QStringLiteral("exported"), QStringLiteral("false")),
                  deepLink ? QStringLiteral("medium") : QStringLiteral("high"));
        } else {
            const bool provider = c.tag == QLatin1String("provider");
            b.add(provider ? QStringLiteral("MAN-EXPORTED-PROVIDER") : QStringLiteral("MAN-EXPORTED-%1").arg(c.tag.toUpper()),
                  Severity::High, QStringLiteral("Security"),
                  QStringLiteral("Exported %1 without permission: %2").arg(c.tag, c.name),
                  QStringLiteral("MASVS-PLATFORM-1"), QStringLiteral("CWE-926"), c.line,
                  provider ? QStringLiteral("Any app can query/modify data exposed by this content provider (SQL injection, "
                                            "path traversal and data leakage are common).")
                           : QStringLiteral("Any app can bind to / send broadcasts to this %1 and trigger its logic with forged "
                                            "data (e.g. fake payment-status or SMS/OTP broadcasts).").arg(c.tag),
                  QStringLiteral("Set android:exported=\"false\", or protect it with android:permission using a "
                                 "signature-level permission and validate all input."),
                  QStringLiteral("<permission\n    android:name=\"${applicationId}.permission.INTERNAL\"\n    android:protectionLevel=\"signature\" />\n\n<%1\n    android:name=\"%2\"\n    android:exported=\"false\"\n    android:permission=\"${applicationId}.permission.INTERNAL\" />").arg(c.tag, c.name),
                  setAttrInLine(compLine, QStringLiteral("exported"), QStringLiteral("false")));
        }
        if (c.tag == QLatin1String("provider") && c.grantUri == QLatin1String("true")) {
            b.add(QStringLiteral("MAN-PROVIDER-GRANT-URI"), Severity::Medium, QStringLiteral("Security"),
                  QStringLiteral("Exported provider grants URI permissions: %1").arg(c.name),
                  QStringLiteral("MASVS-PLATFORM-1"), QStringLiteral("CWE-276"), c.line,
                  QStringLiteral("grantUriPermissions on an exported provider can leak arbitrary files when combined with "
                                 "intent redirection."),
                  QStringLiteral("Limit grants with <grant-uri-permission android:pathPrefix=...> and keep the provider unexported "
                                 "(use androidx FileProvider, which is never exported)."),
                  QStringLiteral("<provider\n    android:name=\"androidx.core.content.FileProvider\"\n    android:authorities=\"${applicationId}.fileprovider\"\n    android:exported=\"false\"\n    android:grantUriPermissions=\"true\">\n    <meta-data\n        android:name=\"android.support.FILE_PROVIDER_PATHS\"\n        android:resource=\"@xml/file_paths\" />\n</provider>"));
        }
    }

    // Task hijacking (StrandHogg)
    for (int i = 0; i < finished.size(); ++i) {
        const Component &c = finished.at(i);
        if (c.tag != QLatin1String("activity"))
            continue;
        if (c.taskAffinity != QLatin1String("<unset>") && !c.taskAffinity.isEmpty()) {
            b.add(QStringLiteral("MAN-TASK-AFFINITY"), Severity::Low, QStringLiteral("Security"),
                  QStringLiteral("Custom taskAffinity on %1").arg(c.name), QStringLiteral("MASVS-PLATFORM-3"),
                  QStringLiteral("CWE-1021"), c.line,
                  QStringLiteral("Non-default task affinities make task-hijacking (StrandHogg) and UI-spoofing of payment "
                                 "screens easier."),
                  QStringLiteral("Use android:taskAffinity=\"\" on sensitive activities, or remove the attribute; target API 30+."),
                  QStringLiteral("<activity android:name=\"%1\" android:taskAffinity=\"\" />").arg(c.name),
                  QString(), QStringLiteral("medium"));
        }
    }

    // Weak custom permissions declared but not used by components
    for (QMap<QString, QString>::const_iterator it = customPermLevels.constBegin(); it != customPermLevels.constEnd(); ++it) {
        if (it.value().isEmpty() || it.value() == QLatin1String("normal") || it.value() == QLatin1String("dangerous")) {
            bool already = false;
            for (int i = 0; i < b.out.size(); ++i)
                if (b.out.at(i).ruleId == QLatin1String("MAN-WEAK-PERMISSION") && b.out.at(i).description.contains(it.key()))
                    already = true;
            if (already)
                continue;
            b.add(QStringLiteral("MAN-CUSTOM-PERM-LEVEL"), Severity::Low, QStringLiteral("Security"),
                  QStringLiteral("Custom permission %1 is not signature-protected").arg(it.key()),
                  QStringLiteral("MASVS-PLATFORM-1"), QStringLiteral("CWE-280"), customPermLines.value(it.key()),
                  QStringLiteral("protectionLevel \"%1\" lets any app obtain this permission.").arg(it.value().isEmpty() ? QStringLiteral("normal") : it.value()),
                  QStringLiteral("Use android:protectionLevel=\"signature\"."),
                  QStringLiteral("<permission android:name=\"%1\" android:protectionLevel=\"signature\" />").arg(it.key()),
                  setAttrInLine(b.lineText(customPermLines.value(it.key())), QStringLiteral("protectionLevel"), QStringLiteral("signature")));
        }
    }

    // Sensitive permissions
    struct PermCheck { const char *perm; int sev; const char *title; const char *why; };
    static const PermCheck permChecks[] = {
        { "android.permission.READ_SMS", Severity::Medium, "Reads all SMS messages",
          "READ_SMS exposes every SMS (including other banks' OTPs). Google Play restricts it; use the SMS User Consent or SMS Retriever API for OTP autofill." },
        { "android.permission.RECEIVE_SMS", Severity::Medium, "Receives all incoming SMS",
          "RECEIVE_SMS is unnecessary for OTP autofill and is a restricted permission. Use the SMS Retriever API." },
        { "android.permission.SYSTEM_ALERT_WINDOW", Severity::Medium, "Can draw over other apps",
          "Overlay permission is abused for tap-jacking / credential phishing; payment apps rarely need it." },
        { "android.permission.REQUEST_INSTALL_PACKAGES", Severity::Medium, "Can request installing other packages",
          "Allows sideloading APKs; a classic malware/dropper vector and restricted on Google Play." },
        { "android.permission.WRITE_EXTERNAL_STORAGE", Severity::Low, "Writes to shared external storage",
          "Data written to external storage is readable by other apps. Store receipts/statements in app-private storage." },
        { "android.permission.READ_PHONE_STATE", Severity::Low, "Reads phone state / identifiers",
          "Device identifiers are PII; use app-scoped IDs instead." },
        { "android.permission.QUERY_ALL_PACKAGES", Severity::Low, "Queries all installed packages",
          "Restricted on Google Play; use <queries> for specific packages (e.g. UPI apps)." },
        { "android.permission.BIND_ACCESSIBILITY_SERVICE", Severity::High, "Declares an accessibility service",
          "Accessibility services can read and control the whole screen; highly abused by banking trojans and heavily reviewed by Play." },
    };
    for (size_t i = 0; i < sizeof(permChecks) / sizeof(permChecks[0]); ++i) {
        const QString p = QLatin1String(permChecks[i].perm);
        if (!usesPermissionLines.contains(p))
            continue;
        b.add(QStringLiteral("MAN-PERM-%1").arg(p.section(QLatin1Char('.'), -1)), permChecks[i].sev,
              QStringLiteral("Security"), QLatin1String(permChecks[i].title), QStringLiteral("MASVS-PLATFORM-1"),
              QStringLiteral("CWE-250"), usesPermissionLines.value(p), QLatin1String(permChecks[i].why),
              QStringLiteral("Remove the permission unless strictly required and justified for the payment flow."),
              QStringLiteral("<!-- Remove: -->\n<!-- <uses-permission android:name=\"%1\" /> -->\n\n// OTP autofill without SMS permissions (Kotlin)\nval client = SmsRetriever.getClient(context)\nclient.startSmsUserConsent(null)  // user approves each OTP SMS").arg(p),
              QString(), QStringLiteral("medium"));
    }

    Q_UNUSED(sawUsesSdk);
    Q_UNUSED(manifestLine);
    return b.out;
}
