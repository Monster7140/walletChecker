import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Controls.Material 2.2
import QtQuick.Dialogs 1.2
import QtQuick.Layouts 1.3
import "../components"

Item {
    id: settings

    FileDialog {
        id: modelDialog
        title: "Choose a GGUF model"
        nameFilters: ["GGUF models (*.gguf)"]
        onAccepted: ai.modelPath = modelDialog.fileUrl.toString()
    }

    Flickable {
        anchors.fill: parent
        contentHeight: col.implicitHeight + 80
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { }

        ColumnLayout {
            id: col
            width: Math.min(920, settings.width - 80)
            x: (settings.width - width) / 2
            y: 40
            spacing: 18

            Label { text: "Settings"; font.pixelSize: 28; font.weight: Font.DemiBold; color: Theme.text }

            // ------------------------------------------------ hardware + automatic model choice
            Card {
                Layout.fillWidth: true
                Layout.preferredHeight: hwCol.implicitHeight + 36
                ColumnLayout {
                    id: hwCol
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 12
                    RowLayout {
                        Layout.fillWidth: true
                        SectionTitle { text: "This PC"; Layout.fillWidth: true }
                        Button { text: "Re-check hardware"; flat: true; onClicked: ai.refreshHardware() }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12
                        Repeater {
                            model: [
                                { k: "Memory", v: (ai.hardware.totalRamGb || 0).toFixed(0) + " GB RAM", s: (ai.hardware.freeRamGb || 0).toFixed(1) + " GB free" },
                                { k: "CPU", v: (ai.hardware.cpuThreads || 0) + " threads", s: ai.hardware.cpuArch || "" },
                                { k: "GPU", v: ai.hardware.gpuName || "-", s: (ai.hardware.vramGb || 0) > 0 ? (ai.hardware.vramGb || 0).toFixed(0) + " GB VRAM" + (ai.hardware.cuda ? " · CUDA" : "") : "CPU inference" }
                            ]
                            delegate: Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: 70
                                radius: 8
                                color: Theme.surface2
                                Column {
                                    anchors.fill: parent
                                    anchors.margins: 12
                                    spacing: 3
                                    Label { text: modelData.k; font.pixelSize: 11; color: Theme.textDim }
                                    Label { text: modelData.v; font.pixelSize: 14; font.weight: Font.DemiBold; color: Theme.text; elide: Text.ElideRight; width: parent.width }
                                    Label { text: modelData.s; font.pixelSize: 11; color: Theme.textDim; elide: Text.ElideRight; width: parent.width }
                                }
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Switch { checked: ai.autoConfig; onToggled: ai.autoConfig = checked }
                        Label { text: "Choose the model and GPU offload automatically for this PC"; color: Theme.text; Layout.fillWidth: true }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: reasonCol.implicitHeight + 20
                        radius: 8
                        color: Qt.rgba(0.49, 0.30, 1.0, 0.12)
                        border.color: Theme.accent
                        ColumnLayout {
                            id: reasonCol
                            anchors.fill: parent
                            anchors.margins: 10
                            spacing: 4
                            Label { text: "Selected: " + ai.modelName; color: Theme.text; font.weight: Font.DemiBold; font.pixelSize: 13 }
                            Label { Layout.fillWidth: true; text: ai.selectionReason; wrapMode: Text.Wrap; color: Theme.textDim; font.pixelSize: 12 }
                            Label { Layout.fillWidth: true; text: "llama-server " + ai.launchArgs; wrapMode: Text.WrapAnywhere; color: Theme.textFaint; font.family: Theme.mono; font.pixelSize: 11 }
                        }
                    }
                    SectionTitle { text: "Bundled models" }
                    Repeater {
                        model: ai.modelCatalog
                        delegate: RowLayout {
                            Layout.fillWidth: true
                            spacing: 10
                            Rectangle {
                                width: 8; height: 8; radius: 4
                                color: !modelData.installed ? "#6B748A" : (modelData.fits ? "#43A047" : "#FB8C00")
                            }
                            Label {
                                text: modelData.name + (modelData.selected ? "   ← in use" : "")
                                color: modelData.selected ? Theme.text : Theme.textDim
                                font.weight: modelData.selected ? Font.DemiBold : Font.Normal
                                font.pixelSize: 12
                                Layout.preferredWidth: 340
                                elide: Text.ElideRight
                            }
                            Label { text: modelData.sizeGb.toFixed(1) + " GB"; color: Theme.textDim; font.pixelSize: 12; Layout.preferredWidth: 60 }
                            Label {
                                Layout.fillWidth: true
                                elide: Text.ElideRight
                                font.pixelSize: 12
                                color: Theme.textFaint
                                text: !modelData.installed ? "not included in this build" : (modelData.fits ? "fits this PC" : modelData.why)
                            }
                        }
                    }
                }
            }

            // ------------------------------------------------ AI
            Card {
                Layout.fillWidth: true
                Layout.preferredHeight: aiCol.implicitHeight + 36
                ColumnLayout {
                    id: aiCol
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 12
                    RowLayout {
                        Layout.fillWidth: true
                        SectionTitle { text: "Local AI engine (bundled, offline)"; Layout.fillWidth: true }
                        Rectangle {
                            width: 10; height: 10; radius: 5
                            color: ai.status === "ready" ? "#43A047" : ai.status === "starting" ? "#FDD835" : ai.status === "error" ? "#E53935" : "#6B748A"
                        }
                        Label { text: ai.statusText; color: Theme.textDim; font.pixelSize: 12 }
                    }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 16
                        rowSpacing: 10
                        Label { text: "Model"; color: Theme.textDim }
                        RowLayout {
                            Layout.fillWidth: true
                            Label { text: ai.modelName; color: Theme.text; elide: Text.ElideMiddle; Layout.fillWidth: true; font.family: Theme.mono; font.pixelSize: 12 }
                            Button { text: "Change…"; flat: true; onClicked: modelDialog.open() }
                            Button { text: "Automatic"; flat: true; visible: !ai.autoConfig; onClicked: ai.modelPath = "" }
                        }
                        Label { text: "GPU layers"; color: Theme.textDim; visible: !ai.autoConfig }
                        RowLayout {
                            visible: !ai.autoConfig
                            SpinBox { from: 0; to: 999; editable: true; value: ai.gpuLayers; onValueModified: ai.gpuLayers = value }
                            Label { text: "999 = whole model on GPU"; color: Theme.textFaint; font.pixelSize: 11; wrapMode: Text.Wrap; Layout.fillWidth: true }
                        }
                        Label { text: "Context size"; color: Theme.textDim; visible: !ai.autoConfig }
                        ComboBox {
                            visible: !ai.autoConfig
                            model: [4096, 8192, 12288, 16384]
                            currentIndex: Math.max(0, model.indexOf(ai.contextSize))
                            onActivated: ai.contextSize = model[index]
                        }
                        Label { text: "Extra arguments"; color: Theme.textDim }
                        TextField {
                            Layout.fillWidth: true
                            text: ai.extraArgs
                            placeholderText: "e.g. --flash-attn on --cache-type-k q8_0"
                            selectByMouse: true
                            onEditingFinished: ai.extraArgs = text
                        }
                        Label { text: "Start with app"; color: Theme.textDim }
                        Switch { checked: ai.autoStart; onToggled: ai.autoStart = checked }
                    }
                    RowLayout {
                        Button { text: "Start"; highlighted: true; enabled: ai.status === "stopped" || ai.status === "error"; onClicked: ai.startServer() }
                        Button { text: "Stop"; enabled: ai.status === "ready" || ai.status === "starting"; onClicked: ai.stopServer() }
                        Button { text: "Restart"; flat: true; onClicked: { ai.stopServer(); ai.startServer() } }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 140
                        color: Theme.codeBg
                        radius: 6
                        Flickable {
                            id: logFlick
                            anchors.fill: parent
                            anchors.margins: 8
                            clip: true
                            contentHeight: logText.paintedHeight
                            onContentHeightChanged: contentY = Math.max(0, contentHeight - height)
                            Text {
                                id: logText
                                width: logFlick.width
                                text: ai.serverLog.length ? ai.serverLog : "AI engine log appears here."
                                color: Theme.textDim
                                font.family: Theme.mono
                                font.pixelSize: 10
                                wrapMode: Text.WrapAnywhere
                            }
                        }
                    }
                }
            }

            // ------------------------------------------------ decompiler
            Card {
                Layout.fillWidth: true
                Layout.preferredHeight: decCol.implicitHeight + 36
                ColumnLayout {
                    id: decCol
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 10
                    SectionTitle { text: "APK decompiler" }
                    GridLayout {
                        Layout.fillWidth: true
                        columns: 2
                        columnSpacing: 16
                        rowSpacing: 8
                        Label { text: "Java runtime"; color: Theme.textDim }
                        Label { text: analyzer.detectedJava.length ? analyzer.detectedJava : "not found"; color: analyzer.detectedJava.length ? Theme.text : "#FFCC80"; font.family: Theme.mono; font.pixelSize: 12; elide: Text.ElideMiddle; Layout.fillWidth: true }
                        Label { text: "jadx"; color: Theme.textDim }
                        Label { text: analyzer.detectedJadx.length ? analyzer.detectedJadx : "not found"; color: analyzer.detectedJadx.length ? Theme.text : "#FFCC80"; font.family: Theme.mono; font.pixelSize: 12; elide: Text.ElideMiddle; Layout.fillWidth: true }
                        Label { text: "Max Java heap"; color: Theme.textDim }
                        ComboBox {
                            model: ["2g", "4g", "6g", "8g", "12g"]
                            currentIndex: Math.max(0, model.indexOf(analyzer.javaHeap))
                            onActivated: analyzer.javaHeap = model[index]
                        }
                    }
                }
            }

            // ------------------------------------------------ scan
            Card {
                Layout.fillWidth: true
                Layout.preferredHeight: scanCol.implicitHeight + 36
                ColumnLayout {
                    id: scanCol
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 8
                    SectionTitle { text: "Analysis" }
                    RowLayout {
                        Switch { checked: analyzer.includeTests; onToggled: analyzer.includeTests = checked }
                        Label { text: "Also scan test sources (src/test, src/androidTest)"; color: Theme.text }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        Label {
                            Layout.fillWidth: true
                            text: "Rules: " + analyzer.rulesCount + " (v" + analyzer.rulesVersion + ") from " + analyzer.rulesPath
                            color: Theme.textDim
                            elide: Text.ElideMiddle
                            font.pixelSize: 12
                        }
                        Button { text: "Reload rules"; flat: true; onClicked: analyzer.reloadRules() }
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.Wrap
                        color: Theme.textFaint
                        font.pixelSize: 11
                        text: "Put an edited rules/rules.json next to WalletChecker.exe to customise or add rules without rebuilding."
                    }
                }
            }

            Label {
                text: "WalletChecker " + analyzer.appVersion + " · everything runs locally, no data leaves this computer"
                color: Theme.textFaint
                font.pixelSize: 11
            }
        }
    }
}
