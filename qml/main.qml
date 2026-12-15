import QtQuick 2.9
import QtQuick.Controls 2.2
import QtQuick.Controls.Material 2.2
import QtQuick.Layouts 1.3
import QtQuick.Window 2.2
import "components"
import "pages"

ApplicationWindow {
    id: win
    visible: true
    width: Math.min(1480, Screen.desktopAvailableWidth * 0.92)
    height: Math.min(940, Screen.desktopAvailableHeight * 0.9)
    minimumWidth: 1100
    minimumHeight: 700
    title: "WalletChecker – Payment App Security Analyzer"
    color: Theme.bg

    Material.theme: Material.Dark
    Material.accent: Theme.accent
    Material.background: Theme.bg
    Material.foreground: Theme.text

    property int page: 0

    function showToast(msg) {
        toastLabel.text = msg
        toast.open()
        toastTimer.restart()
    }

    Connections {
        target: analyzer
        onAnalysisFinished: {
            if (ok) win.page = 1
            else if (error !== "Cancelled") win.showToast(error.split("\n")[0])
        }
        onToast: win.showToast(message)
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // ---------------------------------------------------------- navigation rail
        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 76
            color: Theme.surface
            Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.border }

            Column {
                anchors.top: parent.top
                anchors.topMargin: 14
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 6
                Image {
                    anchors.horizontalCenter: parent.horizontalCenter
                    source: "qrc:/icons/app.svg"
                    sourceSize.width: 40; sourceSize.height: 40
                }
                Item { width: 1; height: 14 }
                NavButton { icon: "home"; text: "Analyze"; checked: win.page === 0; onClicked: win.page = 0 }
                NavButton {
                    icon: "list"; text: "Results"; checked: win.page === 1
                    opacity: analyzer.hasResults ? 1 : 0.4
                    onClicked: if (analyzer.hasResults) win.page = 1
                }
                NavButton { icon: "settings"; text: "Settings"; checked: win.page === 2; onClicked: win.page = 2 }
            }

            // AI engine status
            Column {
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 16
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 4
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 36; height: 36; radius: 18
                    color: Theme.surface2
                    Image { anchors.centerIn: parent; source: "qrc:/icons/chip.svg"; sourceSize.width: 18; sourceSize.height: 18 }
                    Rectangle {
                        width: 10; height: 10; radius: 5
                        anchors.right: parent.right; anchors.bottom: parent.bottom
                        border.color: Theme.surface; border.width: 2
                        color: ai.status === "ready" ? "#43A047" : ai.status === "starting" ? "#FDD835"
                             : ai.status === "error" ? "#E53935" : "#6B748A"
                    }
                    MouseArea {
                        id: aiMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: win.page = 2
                    }
                    ToolTip.visible: aiMouse.containsMouse
                    ToolTip.text: ai.statusText
                }
                Label {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: ai.status === "ready" ? "AI on" : ai.status === "starting" ? "Loading" : "AI off"
                    font.pixelSize: 10
                    color: Theme.textDim
                }
            }
        }

        StackLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            currentIndex: win.page
            HomePage { }
            ResultsPage { }
            SettingsPage { }
        }
    }

    Popup {
        id: toast
        x: (win.width - width) / 2
        y: win.height - height - 28
        padding: 0
        closePolicy: Popup.NoAutoClose
        background: Rectangle { color: "#2B3044"; radius: 8; border.color: Theme.border }
        contentItem: Label {
            id: toastLabel
            padding: 14
            color: Theme.text
            wrapMode: Text.Wrap
            width: Math.min(implicitWidth, win.width * 0.6)
        }
        Timer { id: toastTimer; interval: 3800; onTriggered: toast.close() }
    }
}
