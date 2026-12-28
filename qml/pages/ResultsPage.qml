import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Controls.Material 2.2
import QtQuick.Dialogs 1.2
import QtQuick.Layouts 1.3
import "../components"

Item {
    id: results
    property var model: analyzer.findings
    property int currentRow: -1
    property var current: ({})

    function select(row) {
        currentRow = row
        current = row >= 0 ? model.get(row) : ({})
    }

    Connections {
        target: analyzer
        onResultsChanged: {
            if (results.currentRow >= results.model.count) results.select(results.model.count - 1)
            else if (results.currentRow < 0 && results.model.count > 0) results.select(0)
            else if (results.currentRow >= 0) results.current = results.model.get(results.currentRow)
        }
    }
    Connections {
        target: results.model
        onModelReset: {
            if (results.model.count > 0) { list.currentIndex = 0; results.select(0) }
            else results.select(-1)
        }
    }

    FileDialog {
        id: exportDialog
        property string format: "pdf"
        title: "Export report"
        selectExisting: false
        nameFilters: format === "pdf" ? ["PDF (*.pdf)"] : format === "html" ? ["HTML (*.html)"] : ["JSON (*.json)"]
        onAccepted: {
            var path = analyzer.exportReport(exportDialog.fileUrl.toString(), format)
            if (path.length > 0 && format !== "json") analyzer.openPath(path)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ------------------------------------------------------------ header
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 132
            color: Theme.surface
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }

            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 24
                anchors.rightMargin: 16
                anchors.topMargin: 14
                anchors.bottomMargin: 12
                spacing: 10

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 16
                    ScoreRing { score: analyzer.summary.score || 0; grade: analyzer.summary.grade || "-"; unknown: analyzer.summary.codeHidden === true }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 2
                        Label {
                            text: analyzer.projectName
                            font.pixelSize: 20; font.weight: Font.DemiBold; color: Theme.text
                            elide: Text.ElideRight; Layout.fillWidth: true
                        }
                        Label {
                            Layout.fillWidth: true
                            elide: Text.ElideRight
                            font.pixelSize: 12
                            color: Theme.textDim
                            text: (analyzer.summary.packageName ? analyzer.summary.packageName + "  ·  " : "")
                                  + analyzer.sourceKind.toUpperCase() + "  ·  "
                                  + (analyzer.summary.filesScanned || 0) + " files, "
                                  + (analyzer.summary.linesScanned || 0) + " lines  ·  "
                                  + results.model.securityCount + " security, " + results.model.qualityCount + " quality findings"
                                  + (analyzer.summary.targetSdk > 0 ? "  ·  targetSdk " + analyzer.summary.targetSdk : "")
                        }
                    }
                    IconButton {
                        iconName: "sparkle"
                        label: analyzer.triageRunning ? "AI verifying " + analyzer.triageDone + "/" + analyzer.triageTotal + " (stop)" : "AI verify Critical + High"
                        enabled: ai.status !== "unavailable"
                        tip: "Ask the local model to confirm each Critical/High finding and draft a fix"
                        onClicked: analyzer.triageRunning ? analyzer.stopTriage() : analyzer.triage(1)
                    }
                    IconButton { iconName: "refresh"; tip: "Re-scan (reloads rules)"; onClicked: analyzer.rescan(); enabled: !analyzer.busy }
                    Button {
                        text: "Export report"
                        highlighted: true
                        Material.accent: Theme.accent
                        onClicked: exportMenu.open()
                        Menu {
                            id: exportMenu
                            y: parent.height
                            MenuItem { text: "PDF report"; onTriggered: { exportDialog.format = "pdf"; exportDialog.open() } }
                            MenuItem { text: "HTML report"; onTriggered: { exportDialog.format = "html"; exportDialog.open() } }
                            MenuItem { text: "JSON (CI / training data)"; onTriggered: { exportDialog.format = "json"; exportDialog.open() } }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Repeater {
                        model: 5
                        delegate: SeverityChip {
                            severity: index
                            count: results.model.severityCounts[index] || 0
                            active: (results.model.severityMask & (1 << index)) !== 0
                            onClicked: results.model.toggleSeverity(index)
                        }
                    }
                    Item { Layout.preferredWidth: 12 }
                    TabBar {
                        id: catTabs
                        Layout.preferredWidth: 340
                        background: Item { }
                        currentIndex: 0
                        onCurrentIndexChanged: results.model.category = currentIndex === 0 ? "" : (currentIndex === 1 ? "Security" : "Quality")
                        TabButton { text: "All" }
                        TabButton { text: "Security" }
                        TabButton { text: "Quality" }
                    }
                    Item { Layout.fillWidth: true }
                    CheckBox {
                        text: "Show ignored"
                        checked: results.model.showSuppressed
                        onToggled: results.model.showSuppressed = checked
                    }
                    TextField {
                        Layout.preferredWidth: 260
                        placeholderText: "Search title, file, rule, CWE…"
                        selectByMouse: true
                        onTextChanged: results.model.searchText = text
                    }
                }
            }
        }

        Rectangle {
            visible: analyzer.warnings.length > 0
            Layout.fillWidth: true
            Layout.preferredHeight: warnLabel.implicitHeight + 14
            color: Qt.rgba(0.98, 0.55, 0.0, 0.12)
            Label {
                id: warnLabel
                anchors.fill: parent
                anchors.margins: 7
                anchors.leftMargin: 24
                wrapMode: Text.Wrap
                font.pixelSize: 12
                color: "#FFCC80"
                text: analyzer.warnings.join("\n")
            }
        }

        // ------------------------------------------------------------ body
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            Rectangle {
                id: listPane
                Layout.fillHeight: true
                Layout.preferredWidth: Math.max(320, Math.min(460, results.width * 0.32))
                color: Theme.bg

                ListView {
                    id: list
                    anchors.fill: parent
                    clip: true
                    model: results.model
                    currentIndex: results.currentRow
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { }
                    keyNavigationWraps: false
                    focus: true
                    Keys.onUpPressed: if (currentIndex > 0) results.select(currentIndex - 1)
                    Keys.onDownPressed: if (currentIndex < count - 1) results.select(currentIndex + 1)

                    section.property: "severityLabel"
                    section.criteria: ViewSection.FullString
                    section.delegate: Rectangle {
                        width: list.width
                        height: 30
                        color: Theme.bg
                        Row {
                            anchors.verticalCenter: parent.verticalCenter
                            x: 16
                            spacing: 8
                            Rectangle {
                                width: 8; height: 8; radius: 4
                                anchors.verticalCenter: parent.verticalCenter
                                color: Theme.sevColor(Theme.severityNames.indexOf(section))
                            }
                            SectionTitle { text: section }
                        }
                    }

                    delegate: Rectangle {
                        width: list.width
                        height: 66
                        color: ListView.isCurrentItem ? Theme.surface2 : (rowMouse.containsMouse ? Theme.surface : "transparent")
                        opacity: suppressed ? 0.45 : 1
                        Rectangle { width: 3; height: parent.height; color: severityColor; visible: parent.ListView.isCurrentItem }
                        ColumnLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 16
                            anchors.rightMargin: 12
                            anchors.topMargin: 9
                            anchors.bottomMargin: 9
                            spacing: 3
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                Label {
                                    text: title
                                    Layout.fillWidth: true
                                    elide: Text.ElideRight
                                    font.pixelSize: 13
                                    font.weight: Font.Medium
                                    color: Theme.text
                                }
                                Badge {
                                    visible: aiVerdict.length > 0
                                    text: aiVerdict === "FALSE_POSITIVE" ? "AI: false positive" : "AI: confirmed"
                                    bg: aiVerdict === "FALSE_POSITIVE" ? "#37474F" : "#1B5E20"
                                }
                            }
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                Label {
                                    text: fileName + (line > 0 ? ":" + line : "")
                                    font.family: Theme.mono
                                    font.pixelSize: 11
                                    color: Theme.textDim
                                    elide: Text.ElideMiddle
                                    Layout.fillWidth: true
                                }
                                Label { text: category; font.pixelSize: 11; color: category === "Security" ? "#B39DDB" : "#80CBC4" }
                            }
                        }
                        MouseArea {
                            id: rowMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            onClicked: { list.forceActiveFocus(); results.select(index) }
                        }
                    }

                    Label {
                        anchors.centerIn: parent
                        visible: list.count === 0
                        text: results.model.totalCount === 0 ? (analyzer.summary.codeHidden ? "The app's code is hidden and was not checked" : "No issues found 🎉") : "No findings match the filters"
                        color: Theme.textDim
                    }
                }
                Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.border }
            }

            FindingDetail {
                Layout.fillWidth: true
                Layout.fillHeight: true
                finding: results.current
                row: results.currentRow
            }
        }
    }
}
