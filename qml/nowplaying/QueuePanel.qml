pragma ComponentBehavior: Bound

import Karaoke 1.0
import QtQuick

// The play queue: the ordered list the Player will walk through, with the
// current track highlighted. Tapping a row jumps straight to it.
Item {
    id: root

    signal songChosen(int index)

    Text {
        id: heading

        anchors.left: parent.left
        anchors.top: parent.top
        color: "white"
        font.pixelSize: 13
        opacity: 0.5
        text: "Queue · " + Player.queueCount
    }

    ListView {
        id: list

        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: heading.bottom
        anchors.topMargin: 10
        clip: true
        model: Player.queue
        spacing: 2

        delegate: Item {
            id: row
            
            required property int index 
            required property var modelData
            
            height: 54
            width: ListView.view.width
            
            Rectangle {
                anchors.fill: parent
                color: "white"
                opacity: row.index === Player.currentIndex ? 0.16 : (rowMouse.containsMouse ? 0.08 : 0.0)
                radius: 10
            }
            Connections {
                target: Player

                function onCurrentIndexChanged() {
                    list.positionViewAtIndex(
                                Player.currentIndex,
                                ListView.Beginning
                                )
                }
            }

            Column {
                anchors.left: parent.left
                anchors.leftMargin: 12
                anchors.right: parent.right
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2

                Text {
                    color: "white"
                    elide: Text.ElideRight
                    font.pixelSize: 14
                    opacity: row.index === Player.currentIndex ? 1.0 : 0.8
                    text: row.modelData ? row.modelData.title : ""
                    width: parent.width
                }

                Text {
                    color: "white"
                    elide: Text.ElideRight
                    font.pixelSize: 12
                    opacity: 0.5
                    text: row.modelData ? row.modelData.artist : ""
                    width: parent.width
                }
            }

            MouseArea {
                id: rowMouse

                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                hoverEnabled: true

                onClicked: root.songChosen(row.index)
            }
        }
    }
}
