import QtQuick 2.9
import QtQuick.Controls 2.2
import "."

// Unified diff (before → after) rendered like an editor's inline diff.
Rectangle {
    id: diff
    property var entries: []        // [{type, text, oldLine, newLine}]
    property string language: "java"
    property int lineOffset: 0      // added to oldLine for display
    property bool showLineNumbers: true
    property int maxHeight: 420
    color: Theme.codeBg
    radius: 8
    clip: true
    implicitHeight: Math.min(maxHeight, col.implicitHeight + 12)

    Flickable {
        anchors.fill: parent
        anchors.margins: 6
        contentHeight: col.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { }
        Column {
            id: col
            width: parent.width
            Repeater {
                model: diff.entries
                delegate: Rectangle {
                    width: col.width
                    height: Math.max(20, t.paintedHeight + 2)
                    color: modelData.type === "+" ? Theme.diffAdd : modelData.type === "-" ? Theme.diffDel : "transparent"
                    Text {
                        id: n
                        visible: diff.showLineNumbers
                        width: 44
                        y: 2
                        horizontalAlignment: Text.AlignRight
                        text: modelData.type === "+" ? "" : (modelData.oldLine > 0 ? modelData.oldLine + diff.lineOffset : "")
                        color: Theme.codeGutter
                        font.family: Theme.mono
                        font.pixelSize: 12
                    }
                    Text {
                        x: diff.showLineNumbers ? 52 : 6
                        y: 1
                        text: modelData.type === " " ? " " : modelData.type
                        color: modelData.type === "+" ? "#81C784" : "#E57373"
                        font.family: Theme.mono
                        font.pixelSize: 13
                        font.bold: true
                    }
                    Text {
                        id: t
                        x: (diff.showLineNumbers ? 52 : 6) + 16
                        y: 1
                        width: col.width - x - 8
                        text: analyzer.highlight(modelData.text, diff.language)
                        textFormat: Text.StyledText
                        wrapMode: Text.WrapAnywhere
                        font.family: Theme.mono
                        font.pixelSize: 13
                        color: "#D4D4D4"
                        opacity: modelData.type === "-" ? 0.85 : 1
                    }
                }
            }
        }
    }
}
