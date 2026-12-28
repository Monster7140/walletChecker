import QtQuick 2.9
import QtQuick.Controls 2.2
import "."

Item {
    id: ring
    property int score: 0
    property string grade: "-"
    property bool unknown: false   // the code could not be checked
    width: 64; height: 64
    readonly property color ringColor: unknown ? "#90A4AE" : score >= 90 ? "#43A047" : score >= 75 ? "#7CB342" : score >= 60 ? "#FDD835" : score >= 40 ? "#FB8C00" : "#E53935"
    onScoreChanged: canvas.requestPaint()
    onRingColorChanged: canvas.requestPaint()
    Canvas {
        id: canvas
        anchors.fill: parent
        onPaint: {
            var ctx = getContext("2d");
            ctx.reset();
            var c = width / 2, r = width / 2 - 5;
            ctx.lineWidth = 6;
            ctx.strokeStyle = "#2B3044";
            ctx.beginPath(); ctx.arc(c, c, r, 0, 2 * Math.PI); ctx.stroke();
            ctx.strokeStyle = ring.ringColor;
            ctx.lineCap = "round";
            ctx.beginPath();
            ctx.arc(c, c, r, -Math.PI / 2, -Math.PI / 2 + 2 * Math.PI * Math.max(0.01, ring.score / 100));
            ctx.stroke();
        }
    }
    Column {
        anchors.centerIn: parent
        Label { anchors.horizontalCenter: parent.horizontalCenter; text: ring.grade; font.pixelSize: 20; font.bold: true; color: ring.ringColor }
        Label { anchors.horizontalCenter: parent.horizontalCenter; text: ring.unknown ? "hidden" : ring.score; font.pixelSize: 10; color: Theme.textDim }
    }
}
