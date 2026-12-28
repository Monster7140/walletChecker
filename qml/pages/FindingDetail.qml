import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Controls.Material 2.2
import QtQuick.Layouts 1.3
import "../components"

Item {
    id: detail
    property var finding: ({})
    property int row: -1
    readonly property bool hasFinding: finding && finding.ruleId !== undefined
    readonly property int sourceIndex: hasFinding ? finding.sourceIndex : -1
    property var fileLines: []
    property var aiData: ({})
    property string applyMessage: ""

    onFindingChanged: {
        applyMessage = ""
        fileLines = hasFinding && finding.relPath !== "." ? analyzer.highlightedFile(finding.filePath, finding.language) : []
        aiData = hasFinding ? analyzer.aiResult(sourceIndex) : ({})
        if (aiData.text === undefined && tabs.currentIndex === 1 && !hasFinding) tabs.currentIndex = 0
    }

    property bool demoDone: false
    onSourceIndexChanged: {
        if (uiDemoAi && !demoDone && sourceIndex >= 0) {
            demoDone = true
            tabs.currentIndex = 1
            analyzer.aiReview(sourceIndex)
        }
    }

    Connections {
        target: analyzer
        onAiUpdated: if (sourceIndex === detail.sourceIndex) detail.aiData = analyzer.aiResult(detail.sourceIndex)
    }

    Label {
        anchors.centerIn: parent
        visible: !detail.hasFinding
        text: "Select a finding"
        color: Theme.textDim
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 18
        spacing: 12
        visible: detail.hasFinding

        // ---------------------------------------------------------- title
        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            Rectangle {
                Layout.preferredWidth: sevLabel.implicitWidth + 18
                Layout.preferredHeight: 24
                radius: 12
                color: detail.hasFinding ? Theme.sevColor(finding.severity) : "transparent"
                Label { id: sevLabel; anchors.centerIn: parent; text: finding.severityLabel || ""; font.pixelSize: 12; font.bold: true; color: Theme.sevText(finding.severity) }
            }
            Label {
                Layout.fillWidth: true
                text: finding.title || ""
                font.pixelSize: 18
                font.weight: Font.DemiBold
                color: Theme.text
                elide: Text.ElideRight
            }
            IconButton {
                iconName: "eyeoff"
                tip: finding.suppressed ? "Restore this finding" : "Ignore (false positive / accepted risk)"
                onClicked: analyzer.setSuppressed(detail.row, !finding.suppressed)
            }
        }
        Flow {
            Layout.fillWidth: true
            spacing: 6
            Badge { text: finding.ruleId || "" }
            Badge { text: finding.category || ""; bg: finding.category === "Security" ? "#311B92" : "#004D40" }
            Badge { text: finding.masvs || ""; visible: (finding.masvs || "").length > 0 }
            Badge { text: finding.cwe || ""; visible: (finding.cwe || "").length > 0 }
            Badge { text: "likely library"; bg: "#37474F"; visible: finding.likelyLibrary === true }
            Badge { text: "confidence: " + (finding.confidence || ""); bg: finding.confidence === "high" ? "#1B5E20" : finding.confidence === "low" ? "#4E342E" : "#3E2723" }
            Label {
                text: "  " + (finding.relPath || "") + (finding.line > 0 ? " : " + finding.line : "")
                font.family: Theme.mono
                font.pixelSize: 12
                color: Theme.textDim
                height: 20
                verticalAlignment: Text.AlignVCenter
            }
            IconButton { iconName: "copy"; iconSize: 14; implicitHeight: 22; implicitWidth: 26; tip: "Copy path"; onClicked: analyzer.copyText((finding.relPath || "") + ":" + finding.line) }
        }

        // ---------------------------------------------------------- code view
        CodeView {
            id: code
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 160
            Layout.preferredHeight: detail.height * 0.42
            lines: detail.fileLines
            hitLine: finding.line || 0
            hitEnd: finding.endLine || 0
        }

        // ---------------------------------------------------------- tabs
        TabBar {
            id: tabs
            Layout.fillWidth: true
            background: Rectangle { color: "transparent"; Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border } }
            TabButton { text: "Explanation and fix"; width: implicitWidth + 20 }
            TabButton { text: "AI review" + (detail.aiData.running ? " …" : (detail.aiData.verdict ? " ✓" : "")); width: implicitWidth + 20 }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: detail.height * 0.42
            currentIndex: tabs.currentIndex

            // ---------------- rule explanation + deterministic fix
            Flickable {
                clip: true
                contentHeight: fixCol.implicitHeight + 10
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { }
                ColumnLayout {
                    id: fixCol
                    width: parent.width - 14
                    spacing: 10
                    SectionTitle { text: "Why it matters" }
                    Label { Layout.fillWidth: true; text: finding.description || ""; wrapMode: Text.Wrap; color: Theme.text; font.pixelSize: 13; lineHeight: 1.15 }
                    SectionTitle { text: "Data flow"; visible: (finding.trace || "").length > 0 }
                    Label {
                        visible: (finding.trace || "").length > 0
                        Layout.fillWidth: true
                        text: finding.trace || ""
                        wrapMode: Text.Wrap
                        color: Theme.text
                        font.family: "Consolas"
                        font.pixelSize: 12
                    }
                    SectionTitle { text: "How to fix" }
                    Label { Layout.fillWidth: true; text: finding.recommendation || ""; wrapMode: Text.Wrap; color: Theme.text; font.pixelSize: 13; lineHeight: 1.15 }

                    RowLayout {
                        visible: (finding.fixedLine || "").length > 0
                        Layout.fillWidth: true
                        SectionTitle { text: "Suggested change (line " + finding.line + ")"; Layout.fillWidth: true }
                        IconButton { iconName: "copy"; label: "Copy"; onClicked: analyzer.copyText(finding.fixedLine) }
                        IconButton {
                            iconName: "wrench"; label: "Apply to file"
                            visible: analyzer.canApplyFix
                            onClicked: {
                                var err = analyzer.applyFix(detail.sourceIndex, finding.fixedLine, false)
                                detail.applyMessage = err.length ? err : "Applied. Backup saved as .orig – re-scan to refresh."
                            }
                        }
                    }
                    DiffView {
                        visible: (finding.fixedLine || "").length > 0
                        Layout.fillWidth: true
                        entries: detail.hasFinding ? analyzer.ruleFixDiff(detail.sourceIndex) : []
                        language: finding.language || "java"
                        lineOffset: (finding.line || 1) - 1
                    }
                    Label { visible: detail.applyMessage.length > 0; text: detail.applyMessage; color: "#A5D6A7"; font.pixelSize: 12 }

                    RowLayout {
                        visible: (finding.fixCode || "").length > 0
                        Layout.fillWidth: true
                        SectionTitle { text: "Secure reference implementation"; Layout.fillWidth: true }
                        IconButton { iconName: "copy"; label: "Copy"; onClicked: analyzer.copyText(finding.fixCode) }
                    }
                    DiffView {
                        visible: (finding.fixCode || "").length > 0
                        Layout.fillWidth: true
                        showLineNumbers: false
                        maxHeight: 2000
                        entries: {
                            var out = [];
                            var l = (finding.fixCode || "").split("\n");
                            for (var i = 0; i < l.length; ++i) out.push({ type: " ", text: l[i], oldLine: i + 1, newLine: i + 1 });
                            return out;
                        }
                        language: finding.language === "gradle" || finding.language === "xml" ? finding.language : (finding.language || "java")
                    }
                }
            }

            // ---------------- local AI review
            ColumnLayout {
                spacing: 10
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Button {
                        text: detail.aiData.running ? "Generating…" : (detail.aiData.text ? "Regenerate" : "Review & fix with local AI")
                        highlighted: true
                        enabled: !detail.aiData.running && ai.status !== "unavailable" && finding.relPath !== "."
                        onClicked: analyzer.aiReview(detail.sourceIndex)
                    }
                    Button { text: "Stop"; flat: true; visible: detail.aiData.running === true; onClicked: ai.cancel() }
                    Badge {
                        visible: (detail.aiData.verdict || "").length > 0
                        text: detail.aiData.verdict === "FALSE_POSITIVE" ? "Likely false positive" : "Confirmed issue"
                        bg: detail.aiData.verdict === "FALSE_POSITIVE" ? "#37474F" : "#B71C1C"
                    }
                    Item { Layout.fillWidth: true }
                    Label { text: ai.statusText; color: Theme.textDim; font.pixelSize: 11; elide: Text.ElideRight; Layout.maximumWidth: 320 }
                }
                Label {
                    visible: ai.status === "unavailable"
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    color: "#FFCC80"
                    font.pixelSize: 12
                    text: "The local AI engine is not installed in this build. The rule-based explanation and fixes still work. Install it with tools/fetch_tools.ps1 (see README)."
                }
                Flickable {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentHeight: aiCol.implicitHeight + 10
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { }
                    ColumnLayout {
                        id: aiCol
                        width: parent.width - 14
                        spacing: 10
                        Label {
                            visible: (detail.aiData.risk || "").length > 0
                            Layout.fillWidth: true
                            text: detail.aiData.risk || ""
                            wrapMode: Text.Wrap
                            color: Theme.text
                            font.pixelSize: 13
                        }
                        RowLayout {
                            visible: (detail.aiData.code || "").length > 0
                            Layout.fillWidth: true
                            SectionTitle { text: "Proposed change (lines " + (detail.aiData.contextStart || 0) + "+)"; Layout.fillWidth: true }
                            IconButton { iconName: "copy"; label: "Copy code"; onClicked: analyzer.copyText(detail.aiData.code) }
                            IconButton {
                                iconName: "wrench"; label: "Apply"
                                visible: analyzer.canApplyFix && !detail.aiData.running
                                onClicked: {
                                    var err = analyzer.applyFix(detail.sourceIndex, detail.aiData.code, true)
                                    detail.applyMessage = err.length ? err : "Applied. Backup saved as .orig – re-scan to refresh."
                                }
                            }
                        }
                        DiffView {
                            visible: (detail.aiData.code || "").length > 0
                            Layout.fillWidth: true
                            maxHeight: 4000
                            entries: detail.aiData.diff || []
                            contextLines: 3
                            language: finding.language || "java"
                            lineOffset: (detail.aiData.contextStart || 1) - 1
                        }
                        Label { visible: detail.applyMessage.length > 0; text: detail.applyMessage; color: "#A5D6A7"; font.pixelSize: 12 }
                        Label {
                            visible: (detail.aiData.notes || "").length > 0 && detail.aiData.notes !== "none"
                            Layout.fillWidth: true
                            text: "Notes: " + (detail.aiData.notes || "")
                            wrapMode: Text.Wrap
                            color: Theme.textDim
                            font.pixelSize: 12
                        }
                        // raw stream while generating / when the format could not be parsed
                        Rectangle {
                            visible: (detail.aiData.text || "").length > 0 && (detail.aiData.running || (detail.aiData.code || "").length === 0)
                            Layout.fillWidth: true
                            Layout.preferredHeight: raw.paintedHeight + 20
                            color: Theme.codeBg
                            radius: 8
                            Text {
                                id: raw
                                x: 10; y: 10
                                width: parent.width - 20
                                text: detail.aiData.text || ""
                                wrapMode: Text.Wrap
                                color: "#C8D0E0"
                                font.family: Theme.mono
                                font.pixelSize: 12
                            }
                        }
                        Label {
                            visible: !(detail.aiData.text)
                            Layout.fillWidth: true
                            wrapMode: Text.Wrap
                            color: Theme.textDim
                            font.pixelSize: 12
                            text: "The local model reads ±12 lines around the finding, decides whether it is a real issue and rewrites the code. Everything runs on this PC."
                        }
                    }
                }
            }
        }
    }
}
