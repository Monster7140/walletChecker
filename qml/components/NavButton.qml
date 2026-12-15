import QtQuick 2.9
import QtQuick.Controls 2.2
import "."

Item {
    id: nav
    property string icon
    property string text
    property bool checked: false
    signal clicked()
    width: 72
    height: 64

    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 6
        width: 52; height: 32; radius: 16
        color: nav.checked ? Qt.rgba(0.49, 0.30, 1.0, 0.28) : (ma.containsMouse ? Theme.surface2 : "transparent")
        Behavior on color { ColorAnimation { duration: 120 } }
        Image {
            anchors.centerIn: parent
            source: "qrc:/icons/" + nav.icon + ".svg"
            sourceSize.width: 20; sourceSize.height: 20
        }
    }
    Label {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 42
        text: nav.text
        font.pixelSize: 11
        color: nav.checked ? Theme.text : Theme.textDim
    }
    MouseArea {
        id: ma
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: nav.clicked()
    }
}
