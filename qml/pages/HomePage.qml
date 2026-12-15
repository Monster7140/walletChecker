import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Controls.Material 2.2
import QtQuick.Dialogs 1.2
import QtQuick.Layouts 1.3
import "../components"

Item {
    id: home

    FileDialog {
        id: folderDialog
        title: "Choose the Android project source folder"
        selectFolder: true
        onAccepted: analyzer.analyze(folderDialog.fileUrl.toString())
    }
    FileDialog {
        id: zipDialog
        title: "Choose a ZIP of the project sources (or an XAPK/APKS bundle)"
        nameFilters: ["Archives (*.zip *.xapk *.apks *.apkm)", "All files (*)"]
        onAccepted: analyzer.analyze(zipDialog.fileUrl.toString())
    }
    FileDialog {
        id: apkDialog
        title: "Choose an APK or AAB"
        nameFilters: ["Android packages (*.apk *.aab)", "All files (*)"]
        onAccepted: analyzer.analyze(apkDialog.fileUrl.toString())
    }

    DropArea {
        id: drop
        anchors.fill: parent
        enabled: !analyzer.busy
        onDropped: {
            if (drop.urls && drop.urls.length > 0)
                analyzer.analyze(drop.urls[0].toString())
        }
    }

    Flickable {
        anchors.fill: parent
        contentHeight: content.implicitHeight + 80
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { }

        ColumnLayout {
            id: content
            width: Math.min(1080, home.width - 80)
            x: (home.width - width) / 2
            y: 48
            spacing: 22

            ColumnLayout {
                spacing: 6
                Label {
                    text: "Analyze an Android payment app"
                    font.pixelSize: 30
                    font.weight: Font.DemiBold
                    color: Theme.text
                }
                Label {
                    Layout.fillWidth: true
                    text: "Security and code-quality review mapped to OWASP MASVS. Runs completely offline: rule engine with " + analyzer.rulesCount + " fintech rules, a bundled decompiler and a local AI model for fixes."
                    wrapMode: Text.Wrap
                    font.pixelSize: 14
                    color: Theme.textDim
                }
            }

            // ------------------------------------------------ import cards
            RowLayout {
                Layout.fillWidth: true
                spacing: 16
                enabled: !analyzer.busy
                opacity: analyzer.busy ? 0.5 : 1

                Repeater {
                    model: [
                        { icon: "folder", title: "Source folder", sub: "Android Studio project (Java / Kotlin)", kind: 0 },
                        { icon: "archive", title: "ZIP archive", sub: "Zipped sources, XAPK or APKS bundle", kind: 1 },
                        { icon: "android", title: "APK / AAB", sub: "Decompiled offline with jadx", kind: 2 }
                    ]
                    delegate: Card {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 150
                        hoverable: true
                        onClicked: {
                            if (modelData.kind === 0) folderDialog.open()
                            else if (modelData.kind === 1) zipDialog.open()
                            else apkDialog.open()
                        }
                        Column {
                            anchors.fill: parent
                            anchors.margins: 22
                            spacing: 10
                            Rectangle {
                                width: 46; height: 46; radius: 12
                                color: Qt.rgba(0.49, 0.30, 1.0, 0.18)
                                Image { anchors.centerIn: parent; source: "qrc:/icons/" + modelData.icon + ".svg"; sourceSize.width: 24; sourceSize.height: 24 }
                            }
                            Label { text: modelData.title; font.pixelSize: 17; font.weight: Font.DemiBold; color: Theme.text }
                            Label { text: modelData.sub; font.pixelSize: 12; color: Theme.textDim }
                        }
                    }
                }
            }

            // ------------------------------------------------ drop hint / progress
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: analyzer.busy ? 260 : 74
                radius: Theme.radius
                color: drop.containsDrag ? Qt.rgba(0.49, 0.30, 1.0, 0.12) : "transparent"
                border.color: drop.containsDrag ? Theme.accent : Theme.border
                border.width: 1
                Behavior on Layout.preferredHeight { NumberAnimation { duration: 160 } }

                Row {
                    visible: !analyzer.busy
                    anchors.centerIn: parent
                    spacing: 10
                    Image { source: "qrc:/icons/upload.svg"; sourceSize.width: 20; sourceSize.height: 20; anchors.verticalCenter: parent.verticalCenter }
                    Label { text: "…or drop a folder, .zip or .apk anywhere on this window"; color: Theme.textDim; anchors.verticalCenter: parent.verticalCenter }
                }

                ColumnLayout {
                    visible: analyzer.busy
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 10
                    RowLayout {
                        Layout.fillWidth: true
                        BusyIndicator { running: analyzer.busy; Layout.preferredWidth: 36; Layout.preferredHeight: 36 }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2
                            Label {
                                text: analyzer.phase === "importing" ? "Preparing sources" : "Analyzing"
                                font.pixelSize: 16; font.weight: Font.DemiBold; color: Theme.text
                            }
                            Label {
                                Layout.fillWidth: true
                                text: analyzer.statusText
                                elide: Text.ElideMiddle
                                color: Theme.textDim
                                font.pixelSize: 12
                            }
                        }
                        Button { text: "Cancel"; flat: true; onClicked: analyzer.cancel() }
                    }
                    ProgressBar {
                        Layout.fillWidth: true
                        indeterminate: analyzer.progress < 0
                        value: analyzer.progress < 0 ? 0 : analyzer.progress
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        color: Theme.codeBg
                        radius: 6
                        ListView {
                            id: logView
                            anchors.fill: parent
                            anchors.margins: 8
                            clip: true
                            model: analyzer.log
                            onCountChanged: positionViewAtEnd()
                            delegate: Text {
                                width: logView.width
                                text: modelData
                                color: Theme.textDim
                                font.family: Theme.mono
                                font.pixelSize: 11
                                elide: Text.ElideRight
                            }
                        }
                    }
                }
            }

            // ------------------------------------------------ last error
            Rectangle {
                visible: analyzer.phase === "error"
                Layout.fillWidth: true
                Layout.preferredHeight: errCol.implicitHeight + 28
                radius: Theme.radius
                color: Qt.rgba(0.9, 0.22, 0.21, 0.12)
                border.color: Theme.danger
                ColumnLayout {
                    id: errCol
                    anchors.fill: parent
                    anchors.margins: 14
                    Label { text: "Import failed"; font.weight: Font.DemiBold; color: "#EF9A9A" }
                    Label { Layout.fillWidth: true; text: analyzer.statusText; wrapMode: Text.Wrap; color: Theme.text; font.pixelSize: 12 }
                }
            }

            // ------------------------------------------------ environment status
            RowLayout {
                Layout.fillWidth: true
                spacing: 16

                Card {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 112
                    ColumnLayout {
                        anchors.fill: parent
                        anchors.margins: 16
                        spacing: 6
                        SectionTitle { text: "Offline toolchain" }
                        Repeater {
                            model: [
                                { name: "Rule engine", ok: analyzer.rulesCount > 0, detail: analyzer.rulesCount + " rules · v" + analyzer.rulesVersion },
                                { name: "APK decompiler", ok: analyzer.detectedJadx.length > 0 && analyzer.detectedJava.length > 0,
                                  detail: analyzer.detectedJadx.length === 0 ? "jadx missing (APK import disabled)" : (analyzer.detectedJava.length === 0 ? "Java runtime missing" : "jadx + Java found") },
                                { name: "Local AI model", ok: ai.status === "ready" || ai.status === "starting" || ai.status === "stopped", detail: ai.statusText }
                            ]
                            delegate: RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                Rectangle { width: 8; height: 8; radius: 4; color: modelData.ok ? "#43A047" : "#FB8C00" }
                                Label { text: modelData.name; color: Theme.text; font.pixelSize: 12; Layout.preferredWidth: 120 }
                                Label { text: modelData.detail; color: Theme.textDim; font.pixelSize: 12; elide: Text.ElideRight; Layout.fillWidth: true }
                            }
                        }
                    }
                }
            }

            // ------------------------------------------------ recent
            ColumnLayout {
                Layout.fillWidth: true
                visible: analyzer.recentProjects.length > 0
                spacing: 8
                RowLayout {
                    Layout.fillWidth: true
                    SectionTitle { text: "Recent"; Layout.fillWidth: true }
                    Button { text: "Clear"; flat: true; onClicked: analyzer.clearRecent() }
                }
                Repeater {
                    model: analyzer.recentProjects
                    delegate: Card {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 52
                        hoverable: !analyzer.busy
                        onClicked: analyzer.analyze(modelData)
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 16
                            anchors.rightMargin: 16
                            spacing: 12
                            Image {
                                source: "qrc:/icons/" + (/\.(apk|aab)$/i.test(modelData) ? "android" : /\.(zip|xapk|apks|apkm)$/i.test(modelData) ? "archive" : "folder") + ".svg"
                                sourceSize.width: 18; sourceSize.height: 18
                            }
                            Label { text: modelData; color: Theme.text; elide: Text.ElideMiddle; Layout.fillWidth: true; font.pixelSize: 13 }
                            Label { text: "Analyze again"; color: Theme.accent; font.pixelSize: 12 }
                        }
                    }
                }
            }
        }
    }
}
