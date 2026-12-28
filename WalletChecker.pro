# WalletChecker - offline security & quality analyzer for Android payment apps
# Target: Qt 5.9+ (Qt Quick Controls 2 / Material), MinGW-w64 64-bit on Windows.

QT += core gui qml quick quickcontrols2 network concurrent
CONFIG += c++11
TEMPLATE = app
TARGET = WalletChecker
VERSION = 1.0.0
DEFINES += WALLETCHECKER_VERSION=\\\"$$VERSION\\\"
DEFINES += QT_DEPRECATED_WARNINGS_SINCE=0x050900
DEFINES += MINIZ_NO_ZLIB_COMPATIBLE_NAMES MINIZ_NO_TIME

INCLUDEPATH += src third_party/miniz

HEADERS += \
    src/DataFlow.h \
    src/AnalysisController.h \
    src/CodeUtils.h \
    src/Finding.h \
    src/FindingsModel.h \
    src/HardwareProbe.h \
    src/ModelSelector.h \
    src/LlmClient.h \
    src/ManifestAnalyzer.h \
    src/ProjectImporter.h \
    src/ProtectionDetector.h \
    src/ReportExporter.h \
    src/RuleEngine.h \
    src/Scanner.h \
    src/ToolLocator.h \
    src/ZipExtractor.h \
    third_party/miniz/miniz.h

SOURCES += \
    src/DataFlow.cpp \
    src/AnalysisController.cpp \
    src/CodeUtils.cpp \
    src/FindingsModel.cpp \
    src/HardwareProbe.cpp \
    src/ModelSelector.cpp \
    src/LlmClient.cpp \
    src/main.cpp \
    src/ManifestAnalyzer.cpp \
    src/ProjectImporter.cpp \
    src/ProtectionDetector.cpp \
    src/ReportExporter.cpp \
    src/RuleEngine.cpp \
    src/Scanner.cpp \
    src/ToolLocator.cpp \
    src/ZipExtractor.cpp \
    third_party/miniz/miniz.c

RESOURCES += resources/resources.qrc

win32 {
    RC_ICONS = resources/icons/app.ico
    QMAKE_TARGET_DESCRIPTION = "WalletChecker"
    QMAKE_TARGET_COPYRIGHT = "WalletChecker"
    # 64-bit executables already use the full address space; the 32-bit-only
    # --large-address-aware flag is rejected by the 64-bit MinGW linker.
}

win32-g++ {
    QMAKE_CXXFLAGS += -Wno-deprecated-declarations
}
