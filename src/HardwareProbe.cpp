#include "HardwareProbe.h"

#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>
#include <QSysInfo>
#include <QThread>

#ifdef Q_OS_WIN
#include <windows.h>
#include <dxgi.h>
#endif

QVariantMap HardwareInfo::toMap() const
{
    QVariantMap m;
    m.insert(QStringLiteral("totalRamGb"), totalRamGb);
    m.insert(QStringLiteral("freeRamGb"), freeRamGb);
    m.insert(QStringLiteral("cpuThreads"), cpuThreads);
    m.insert(QStringLiteral("cpuArch"), cpuArch);
    m.insert(QStringLiteral("gpuName"), gpuName.isEmpty() ? QStringLiteral("No dedicated GPU detected") : gpuName);
    m.insert(QStringLiteral("gpuVendor"), gpuVendor);
    m.insert(QStringLiteral("vramGb"), vramGb);
    m.insert(QStringLiteral("freeVramGb"), freeVramGb);
    m.insert(QStringLiteral("cuda"), cuda);
    return m;
}

namespace {

const double kGiB = 1024.0 * 1024.0 * 1024.0;

void probeRam(HardwareInfo &hw)
{
#ifdef Q_OS_WIN
    MEMORYSTATUSEX st;
    st.dwLength = sizeof(st);
    if (GlobalMemoryStatusEx(&st)) {
        hw.totalRamGb = double(st.ullTotalPhys) / kGiB;
        hw.freeRamGb = double(st.ullAvailPhys) / kGiB;
    }
#else
    QFile f(QStringLiteral("/proc/meminfo"));
    if (f.open(QIODevice::ReadOnly)) {
        const QStringList lines = QString::fromLatin1(f.readAll()).split(QLatin1Char('\n'));
        for (int i = 0; i < lines.size(); ++i) {
            const QStringList p = lines.at(i).simplified().split(QLatin1Char(' '));
            if (p.size() < 2)
                continue;
            if (p.at(0) == QLatin1String("MemTotal:"))
                hw.totalRamGb = p.at(1).toDouble() * 1024.0 / kGiB;
            else if (p.at(0) == QLatin1String("MemAvailable:"))
                hw.freeRamGb = p.at(1).toDouble() * 1024.0 / kGiB;
        }
    }
#endif
}

// NVIDIA: nvidia-smi ships with every driver and reports exact and free memory.
bool probeNvidiaSmi(HardwareInfo &hw)
{
    QString exe = QStandardPaths::findExecutable(QStringLiteral("nvidia-smi"));
#ifdef Q_OS_WIN
    if (exe.isEmpty() && QFile::exists(QStringLiteral("C:/Windows/System32/nvidia-smi.exe")))
        exe = QStringLiteral("C:/Windows/System32/nvidia-smi.exe");
#endif
    if (exe.isEmpty())
        return false;
    QProcess p;
    p.start(exe, QStringList() << QStringLiteral("--query-gpu=name,memory.total,memory.free")
                               << QStringLiteral("--format=csv,noheader,nounits"));
    if (!p.waitForFinished(5000) || p.exitCode() != 0)
        return false;
    const QStringList rows = QString::fromLocal8Bit(p.readAllStandardOutput()).split(QLatin1Char('\n'), QString::SkipEmptyParts);
    bool found = false;
    for (int i = 0; i < rows.size(); ++i) {
        const QStringList c = rows.at(i).split(QLatin1Char(','));
        if (c.size() < 3)
            continue;
        const double total = c.at(1).trimmed().toDouble() / 1024.0;
        if (total > hw.vramGb) {
            hw.vramGb = total;
            hw.freeVramGb = c.at(2).trimmed().toDouble() / 1024.0;
            hw.gpuName = c.at(0).trimmed();
            hw.gpuVendor = QStringLiteral("nvidia");
            hw.cuda = true;
            found = true;
        }
    }
    return found;
}

#ifdef Q_OS_WIN
// Any vendor: DXGI reports dedicated video memory. Loaded dynamically, no link dependency.
// DXGI_ADAPTER_FLAG_SOFTWARE (= 2) is missing from the older MinGW-w64 headers shipped with Qt 5.9-5.12.
static const UINT kDxgiAdapterFlagSoftware = 2;

void probeDxgi(HardwareInfo &hw)
{
    typedef HRESULT (WINAPI *CreateFactoryFn)(REFIID, void **);
    HMODULE dll = LoadLibraryW(L"dxgi.dll");
    if (!dll)
        return;
    CreateFactoryFn create = reinterpret_cast<CreateFactoryFn>(GetProcAddress(dll, "CreateDXGIFactory1"));
    if (create) {
        static const GUID iidFactory1 = { 0x770aae78, 0xf26f, 0x4dba, { 0xa8, 0x29, 0x25, 0x3c, 0x83, 0xd1, 0xb3, 0x87 } };
        IDXGIFactory1 *factory = 0;
        if (SUCCEEDED(create(iidFactory1, reinterpret_cast<void **>(&factory))) && factory) {
            IDXGIAdapter1 *adapter = 0;
            for (UINT i = 0; factory->EnumAdapters1(i, &adapter) != DXGI_ERROR_NOT_FOUND; ++i) {
                DXGI_ADAPTER_DESC1 d;
                if (SUCCEEDED(adapter->GetDesc1(&d)) && !(d.Flags & kDxgiAdapterFlagSoftware)) {
                    const double gb = double(d.DedicatedVideoMemory) / kGiB;
                    if (gb > hw.vramGb) {
                        hw.vramGb = gb;
                        hw.gpuName = QString::fromWCharArray(d.Description);
                        hw.gpuVendor = d.VendorId == 0x10DE ? QStringLiteral("nvidia")
                                     : d.VendorId == 0x1002 ? QStringLiteral("amd")
                                     : d.VendorId == 0x8086 ? QStringLiteral("intel") : QString();
                    }
                }
                adapter->Release();
            }
            factory->Release();
        }
    }
    FreeLibrary(dll);
}
#endif

} // namespace

HardwareInfo HardwareProbe::detect()
{
    HardwareInfo hw;
    // Test hook: WALLETCHECKER_FAKE_HW="ram=32,vram=12,gpu=NVIDIA GeForce RTX 4070"
    const QString fake = QString::fromLocal8Bit(qgetenv("WALLETCHECKER_FAKE_HW"));
    if (!fake.isEmpty()) {
        hw.cpuThreads = QThread::idealThreadCount();
        hw.cpuArch = QSysInfo::currentCpuArchitecture();
        const QStringList parts = fake.split(QLatin1Char(','));
        for (int i = 0; i < parts.size(); ++i) {
            const QString k = parts.at(i).section(QLatin1Char('='), 0, 0).trimmed();
            const QString v = parts.at(i).section(QLatin1Char('='), 1).trimmed();
            if (k == QLatin1String("ram")) { hw.totalRamGb = v.toDouble(); hw.freeRamGb = v.toDouble() * 0.7; }
            else if (k == QLatin1String("vram")) hw.vramGb = v.toDouble();
            else if (k == QLatin1String("gpu")) { hw.gpuName = v; hw.gpuVendor = QStringLiteral("nvidia"); hw.cuda = true; }
        }
        return hw;
    }
    hw.cpuThreads = QThread::idealThreadCount();
    hw.cpuArch = QSysInfo::currentCpuArchitecture();
    probeRam(hw);
    if (!probeNvidiaSmi(hw)) {
#ifdef Q_OS_WIN
        probeDxgi(hw);
#endif
    }
    // Integrated GPUs report tiny dedicated memory; treat < 2 GB as "no usable GPU".
    if (hw.vramGb < 2.0 && hw.gpuVendor != QLatin1String("nvidia"))
        hw.vramGb = 0;
    return hw;
}
