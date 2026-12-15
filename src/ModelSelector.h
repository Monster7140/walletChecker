#ifndef MODELSELECTOR_H
#define MODELSELECTOR_H

#include "HardwareProbe.h"

#include <QList>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

struct ModelEntry
{
    QString id, name, file, url, note;
    double sizeGb = 0;
    int tier = 99;
    double minRamGb = 0;
    double minVramGb = 0;
    int layers = 0;
    bool moe = false;
    double gbPerLayer = 0;
    int context = 8192;
    QString path;          // resolved absolute path ("" = not installed)
};

struct ModelChoice
{
    bool valid = false;
    ModelEntry entry;
    QStringList args;      // llama-server arguments for offload / context
    int contextSize = 8192;
    QString reason;        // human readable explanation shown in Settings
};

// Reads models/models.json, matches it with the .gguf files shipped in models/
// and picks the best model + GPU offload settings for the detected hardware.
class ModelSelector
{
public:
    static QList<ModelEntry> catalog();
    static bool fits(const ModelEntry &m, const HardwareInfo &hw, QString *why = 0);
    static ModelChoice choose(const HardwareInfo &hw);
    static ModelChoice configure(const ModelEntry &m, const HardwareInfo &hw);
    static QVariantList catalogForUi(const HardwareInfo &hw, const QString &selectedFile);
};

#endif // MODELSELECTOR_H
