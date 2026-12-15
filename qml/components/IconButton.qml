import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Controls.Material 2.2
import "."

ToolButton {
    id: btn
    property string iconName: ""
    property string tip: ""
    property int iconSize: 18
    implicitWidth: label.length > 0 ? row.implicitWidth + 24 : 40
    implicitHeight: 36
    property string label: ""
    contentItem: Row {
        id: row
        spacing: 8
        anchors.centerIn: parent
        Image {
            anchors.verticalCenter: parent.verticalCenter
            source: btn.iconName.length ? "qrc:/icons/" + btn.iconName + ".svg" : ""
            sourceSize.width: btn.iconSize
            sourceSize.height: btn.iconSize
            opacity: btn.enabled ? 1 : 0.4
            visible: btn.iconName.length > 0
        }
        Label {
            anchors.verticalCenter: parent.verticalCenter
            text: btn.label
            visible: btn.label.length > 0
            font.pixelSize: 13
            font.weight: Font.Medium
            color: btn.enabled ? Theme.text : Theme.textFaint
        }
    }
    ToolTip.visible: tip.length > 0 && hovered
    ToolTip.text: tip
    ToolTip.delay: 500
}
