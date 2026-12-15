import QtQuick 2.9
import QtQuick.Controls 2.2
import "."

// Read-only, syntax-highlighted code viewer with line numbers and a highlighted range.
Rectangle {
    id: view
    property var lines: []          // StyledText per line (from analyzer.highlightedFile)
    property int hitLine: 0
    property int hitEnd: 0
    property int firstLineNumber: 1
    property color hitColor: Theme.hitLine
    color: Theme.codeBg
    radius: 8
    clip: true

    function scrollToHit() {
        if (hitLine > 0 && list.count > 0)
            list.positionViewAtIndex(Math.max(0, hitLine - firstLineNumber - 6), ListView.Beginning)
    }
    onLinesChanged: Qt.callLater(scrollToHit)
    onHitLineChanged: scrollToHit()

    readonly property int gutterWidth: Math.max(3, String(firstLineNumber + lines.length).length) * 9 + 18

    ListView {
        id: list
        anchors.fill: parent
        anchors.margins: 1
        model: view.lines
        boundsBehavior: Flickable.StopAtBounds
        cacheBuffer: 2000
        ScrollBar.vertical: ScrollBar { }
        delegate: Rectangle {
            readonly property int lineNo: index + view.firstLineNumber
            readonly property bool hit: lineNo >= view.hitLine && lineNo <= Math.max(view.hitLine, view.hitEnd) && view.hitLine > 0
            width: list.width
            height: Math.max(20, codeText.paintedHeight + 2)
            color: hit ? view.hitColor : "transparent"
            Rectangle { visible: hit; width: 3; height: parent.height; color: "#FB8C00" }
            Text {
                id: num
                width: view.gutterWidth - 10
                horizontalAlignment: Text.AlignRight
                y: 2
                text: lineNo
                color: hit ? "#FFB74D" : Theme.codeGutter
                font.family: Theme.mono
                font.pixelSize: 13
            }
            Text {
                id: codeText
                x: view.gutterWidth
                y: 1
                width: list.width - view.gutterWidth - 14
                text: modelData
                textFormat: Text.StyledText
                wrapMode: Text.WrapAnywhere
                font.family: Theme.mono
                font.pixelSize: 13
                color: "#D4D4D4"
            }
        }
    }
    Label {
        anchors.centerIn: parent
        visible: view.lines.length === 0
        text: "No source to display"
        color: Theme.textFaint
    }
}
