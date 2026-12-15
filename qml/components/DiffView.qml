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
    property int contextLines: -1   // >= 0: collapse unchanged lines further than this from a change

    readonly property var shown: {
        if (contextLines < 0) return entries;
        var keep = [], i, j, n = entries.length;
        for (i = 0; i < n; ++i) keep.push(false);
        var any = false;
        for (i = 0; i < n; ++i) {
            if (entries[i].type !== " ") {
                any = true;
                for (j = Math.max(0, i - contextLines); j <= Math.min(n - 1, i + contextLines); ++j) keep[j] = true;
            }
        }
        if (!any) return entries;
        var out = [], skipped = 0;
        for (i = 0; i < n; ++i) {
            if (keep[i]) {
                if (skipped > 0) { out.push({ type: "…", text: skipped + " unchanged lines", oldLine: 0, newLine: 0 }); skipped = 0 }
                out.push(entries[i]);
            } else {
                ++skipped;
            }
        }
        if (skipped > 0) out.push({ type: "…", text: skipped + " unchanged lines", oldLine: 0, newLine: 0 });
        return out;
    }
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
                model: diff.shown
                delegate: Rectangle {
                    width: col.width
                    height: Math.max(20, t.paintedHeight + 2)
                    color: modelData.type === "+" ? Theme.diffAdd : modelData.type === "-" ? Theme.diffDel : modelData.type === "…" ? "#181B26" : "transparent"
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
                        text: modelData.type === " " || modelData.type === "…" ? " " : modelData.type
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
                        text: modelData.type === "…" ? "<font color=\"#6B748A\">⋯ " + modelData.text + "</font>" : analyzer.highlight(modelData.text, diff.language)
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
