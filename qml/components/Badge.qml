import QtQuick 2.9
import QtQuick.Controls 2.2
import "."

Rectangle {
    property alias text: lbl.text
    property color fg: Theme.text
    property color bg: Theme.surface3
    implicitWidth: lbl.implicitWidth + 14
    implicitHeight: 20
    radius: 10
    color: bg
    Label {
        id: lbl
        anchors.centerIn: parent
        font.pixelSize: 11
        font.weight: Font.Medium
        color: parent.fg
    }
}
