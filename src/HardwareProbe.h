#ifndef HARDWAREPROBE_H
#define HARDWAREPROBE_H

#include <QString>
#include <QVariantMap>

// Detects RAM, CPU threads and GPU memory so the app can choose the bundled model
// (and its GPU offload settings) that fits the current PC.
struct HardwareInfo
{
    double totalRamGb = 0;
    double freeRamGb = 0;
    int cpuThreads = 1;
    QString cpuArch;
    QString gpuName;
    QString gpuVendor;     // nvidia / amd / intel / ""
    double vramGb = 0;     // dedicated memory of the best GPU
    double freeVramGb = -1; // -1 = unknown
    bool cuda = false;     // NVIDIA driver with nvidia-smi present

    QVariantMap toMap() const;
};

class HardwareProbe
{
public:
    static HardwareInfo detect();
};

#endif // HARDWAREPROBE_H
