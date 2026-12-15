import QtQuick 2.9
import QtQuick.Controls 2.2
import "."

Rectangle {
    id: chip
    property int severity: 0
    property int count: 0
    property bool active: true
    signal clicked()
    implicitWidth: row.implicitWidth + 24
    implicitHeight: 32
    radius: 16
    color: active ? Qt.rgba(0, 0, 0, 0) : "transparent"
    border.width: 1
    border.color: active ? Theme.sevColor(severity) : Theme.border
    opacity: active ? 1 : 0.55
    Rectangle {
        anchors.fill: parent
        radius: parent.radius
        color: Theme.sevColor(chip.severity)
        opacity: chip.active ? 0.16 : 0
    }
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 8
        Rectangle { width: 9; height: 9; radius: 5; color: Theme.sevColor(chip.severity); anchors.verticalCenter: parent.verticalCenter }
        Label { text: Theme.severityNames[chip.severity]; font.pixelSize: 12; color: Theme.text; anchors.verticalCenter: parent.verticalCenter }
        Label { text: chip.count; font.pixelSize: 12; font.bold: true; color: Theme.text; anchors.verticalCenter: parent.verticalCenter }
    }
    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: chip.clicked() }
}
