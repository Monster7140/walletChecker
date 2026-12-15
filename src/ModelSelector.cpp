#include "ModelSelector.h"

#include "ToolLocator.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>

namespace {
// VRAM kept free for the KV cache, compute buffers and the desktop.
const double kVramReserveGb = 1.8;
// RAM kept free for Windows, the app itself and jadx.
const double kRamReserveGb = 6.0;

QString modelsDirFile(const QString &name)
{
    const QStringList roots = ToolLocator::searchRoots();
    for (int i = 0; i < roots.size(); ++i) {
        const QString p = roots.at(i) + QStringLiteral("/models/") + name;
        if (QFileInfo(p).isFile())
            return QFileInfo(p).absoluteFilePath();
    }
    return QString();
}
} // namespace

QList<ModelEntry> ModelSelector::catalog()
{
    QList<ModelEntry> list;
    QByteArray json;
    const QString external = modelsDirFile(QStringLiteral("models.json"));
    QFile f(external.isEmpty() ? QStringLiteral(":/models/models.json") : external);
    if (f.open(QIODevice::ReadOnly))
        json = f.readAll();
    const QJsonArray arr = QJsonDocument::fromJson(json).object().value(QStringLiteral("models")).toArray();
    QStringList known;
    for (int i = 0; i < arr.size(); ++i) {
        const QJsonObject o = arr.at(i).toObject();
        ModelEntry m;
        m.id = o.value(QStringLiteral("id")).toString();
        m.name = o.value(QStringLiteral("name")).toString();
        m.file = o.value(QStringLiteral("file")).toString();
        m.url = o.value(QStringLiteral("url")).toString();
        m.note = o.value(QStringLiteral("note")).toString();
        m.sizeGb = o.value(QStringLiteral("sizeGb")).toDouble();
        m.tier = o.value(QStringLiteral("tier")).toInt(99);
        m.minRamGb = o.value(QStringLiteral("minRamGb")).toDouble();
        m.minVramGb = o.value(QStringLiteral("minVramGb")).toDouble();
        m.layers = o.value(QStringLiteral("layers")).toInt();
        m.moe = o.value(QStringLiteral("moe")).toBool();
        m.gbPerLayer = o.value(QStringLiteral("gbPerLayer")).toDouble();
        m.context = o.value(QStringLiteral("context")).toInt(8192);
        m.path = modelsDirFile(m.file);
        known << m.file.toLower();
        list << m;
    }
    // Any other .gguf dropped into models/ is usable too (estimated from file size).
    const QStringList files = ToolLocator::findModels();
    for (int i = 0; i < files.size(); ++i) {
        const QFileInfo fi(files.at(i));
        if (known.contains(fi.fileName().toLower()))
            continue;
        ModelEntry m;
        m.id = fi.completeBaseName();
        m.name = fi.completeBaseName() + QStringLiteral(" (custom)");
        m.file = fi.fileName();
        m.path = fi.absoluteFilePath();
        m.sizeGb = double(fi.size()) / (1024.0 * 1024.0 * 1024.0);
        m.tier = 50;
        m.minRamGb = m.sizeGb + 4;
        m.layers = 0;
        m.context = 8192;
        m.note = QStringLiteral("Custom model found in the models folder.");
        list << m;
    }
    std::stable_sort(list.begin(), list.end(), [](const ModelEntry &a, const ModelEntry &b) { return a.tier < b.tier; });
    return list;
}

bool ModelSelector::fits(const ModelEntry &m, const HardwareInfo &hw, QString *why)
{
    if (hw.totalRamGb > 0 && hw.totalRamGb + 0.5 < m.minRamGb) {
        if (why) *why = QStringLiteral("needs %1 GB RAM (this PC: %2 GB)").arg(m.minRamGb, 0, 'f', 0).arg(hw.totalRamGb, 0, 'f', 0);
        return false;
    }
    if (hw.vramGb + 0.25 < m.minVramGb) {
        if (why) *why = QStringLiteral("needs a GPU with %1 GB VRAM (this PC: %2)")
                            .arg(m.minVramGb, 0, 'f', 0)
                            .arg(hw.vramGb > 0 ? QStringLiteral("%1 GB").arg(hw.vramGb, 0, 'f', 0) : QStringLiteral("none"));
        return false;
    }
    // Whatever does not fit on the GPU must fit in RAM.
    const double onGpu = qMax(0.0, hw.vramGb - kVramReserveGb);
    const double inRam = qMax(0.0, m.sizeGb - onGpu);
    if (hw.totalRamGb > 0 && inRam > hw.totalRamGb - kRamReserveGb) {
        if (why) *why = QStringLiteral("not enough RAM + VRAM for %1 GB of weights").arg(m.sizeGb, 0, 'f', 1);
        return false;
    }
    if (why) *why = QStringLiteral("fits");
    return true;
}

ModelChoice ModelSelector::configure(const ModelEntry &m, const HardwareInfo &hw)
{
    ModelChoice c;
    c.valid = !m.path.isEmpty();
    c.entry = m;
    c.contextSize = m.context;
    const double budget = qMax(0.0, hw.vramGb - kVramReserveGb);
    const QString gpu = hw.vramGb > 0 ? QStringLiteral("%1 (%2 GB)").arg(hw.gpuName).arg(hw.vramGb, 0, 'f', 0)
                                      : QStringLiteral("no GPU");

    if (hw.vramGb <= 0 || budget <= 0.5) {
        c.args << QStringLiteral("-ngl") << QStringLiteral("0");
        c.contextSize = qMin(c.contextSize, 8192);
        c.reason = QStringLiteral("%1 runs on the CPU (%2 threads) because no usable GPU was found.")
                       .arg(m.name).arg(hw.cpuThreads);
        return c;
    }
    if (m.sizeGb <= budget) {
        c.args << QStringLiteral("-ngl") << QStringLiteral("999");
        c.reason = QStringLiteral("%1 fits entirely on %2.").arg(m.name, gpu);
        return c;
    }
    if (m.moe && m.layers > 0 && m.gbPerLayer > 0) {
        // Keep attention + as many expert blocks as possible on the GPU, the rest of the experts on the CPU.
        const int gpuLayers = qBound(0, int(std::floor(budget / m.gbPerLayer)), m.layers);
        const int cpuMoe = m.layers - gpuLayers;
        c.args << QStringLiteral("-ngl") << QStringLiteral("999")
               << QStringLiteral("--n-cpu-moe") << QString::number(cpuMoe);
        c.reason = QStringLiteral("%1: attention and %2 of %3 expert layers on %4, %5 expert layers in system RAM.")
                       .arg(m.name).arg(gpuLayers).arg(m.layers).arg(gpu).arg(cpuMoe);
        return c;
    }
    const int layers = m.layers > 0 ? m.layers : 40;
    const int ngl = qBound(0, int(std::floor(layers * budget / qMax(0.1, m.sizeGb))), layers);
    c.args << QStringLiteral("-ngl") << QString::number(ngl);
    c.reason = QStringLiteral("%1: %2 of %3 layers on %4, the rest on the CPU.").arg(m.name).arg(ngl).arg(layers).arg(gpu);
    return c;
}

ModelChoice ModelSelector::choose(const HardwareInfo &hw)
{
    const QList<ModelEntry> list = catalog();
    for (int i = 0; i < list.size(); ++i) {
        if (list.at(i).path.isEmpty())
            continue;
        if (fits(list.at(i), hw))
            return configure(list.at(i), hw);
    }
    // Nothing "fits": use the smallest installed model anyway (slow but functional).
    const ModelEntry *smallest = 0;
    for (int i = 0; i < list.size(); ++i)
        if (!list.at(i).path.isEmpty() && (!smallest || list.at(i).sizeGb < smallest->sizeGb))
            smallest = &list.at(i);
    if (smallest) {
        ModelChoice c = configure(*smallest, hw);
        c.reason = QStringLiteral("This PC is below the recommended specs; using the smallest bundled model. ") + c.reason;
        return c;
    }
    return ModelChoice();
}

QVariantList ModelSelector::catalogForUi(const HardwareInfo &hw, const QString &selectedFile)
{
    QVariantList out;
    const QList<ModelEntry> list = catalog();
    for (int i = 0; i < list.size(); ++i) {
        const ModelEntry &m = list.at(i);
        QString why;
        const bool ok = fits(m, hw, &why);
        QVariantMap v;
        v.insert(QStringLiteral("name"), m.name);
        v.insert(QStringLiteral("file"), m.file);
        v.insert(QStringLiteral("path"), m.path);
        v.insert(QStringLiteral("installed"), !m.path.isEmpty());
        v.insert(QStringLiteral("sizeGb"), m.sizeGb);
        v.insert(QStringLiteral("tier"), m.tier);
        v.insert(QStringLiteral("fits"), ok);
        v.insert(QStringLiteral("why"), why);
        v.insert(QStringLiteral("note"), m.note);
        v.insert(QStringLiteral("selected"), !selectedFile.isEmpty() && QFileInfo(selectedFile).fileName() == m.file);
        out << v;
    }
    return out;
}
