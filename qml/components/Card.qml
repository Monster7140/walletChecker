import QtQuick 2.9
import "."

Rectangle {
    id: card
    property bool hoverable: false
    property bool hovered: mouse.containsMouse
    signal clicked()
    default property alias content: inner.data
    color: hoverable && hovered ? Theme.surface2 : Theme.surface
    radius: Theme.radius
    border.color: hoverable && hovered ? Theme.accent : Theme.border
    border.width: 1
    Behavior on color { ColorAnimation { duration: 120 } }
    Behavior on border.color { ColorAnimation { duration: 120 } }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: card.hoverable
        enabled: card.hoverable
        cursorShape: card.hoverable ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: card.clicked()
    }
    Item { id: inner; anchors.fill: parent }
}
