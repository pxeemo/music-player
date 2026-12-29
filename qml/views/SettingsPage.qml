pragma ComponentBehavior: Bound

import Karaoke 1.0
import QtQuick

// Appearance settings, reached from the songs page.
Item {
    id: page

    property var stackView

    readonly property var backgroundMethods: [
        {
            "id": "blurred",
            "title": "Blurred artwork",
            "description": "Blurred and twisted colours from the cover art"
        },
        {
            "id": "mesh",
            "title": "Gradient mesh",
            "description": "Flowing colour bands derived from the cover palette"
        },
        {
            "id": "solid",
            "title": "Solid dark",
            "description": "Plain dark backdrop for maximum contrast"
        }
    ]

    Rectangle {
        anchors.fill: parent
        color: "#08080c"
    }

    Text {
        id: back

        color: "white"
        font.pixelSize: 15
        opacity: 0.6
        text: "\u2039  Songs"
        x: 48
        y: 40

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: page.stackView.pop()
        }
    }

    Text {
        id: heading

        anchors.left: parent.left
        anchors.leftMargin: 48
        anchors.top: back.bottom
        anchors.topMargin: 18
        color: "white"
        font.bold: true
        font.pixelSize: 34
        text: "Settings"
    }

    Text {
        id: subtitle

        anchors.left: heading.left
        anchors.top: heading.bottom
        anchors.topMargin: 4
        color: "white"
        font.pixelSize: 14
        opacity: 0.5
        text: "Appearance"
    }

    Column {
        id: section

        anchors.left: parent.left
        anchors.leftMargin: 48
        anchors.right: parent.right
        anchors.rightMargin: 48
        anchors.top: subtitle.bottom
        anchors.topMargin: 36
        spacing: 12

        Text {
            color: "white"
            font.pixelSize: 13
            opacity: 0.5
            text: "Lyrics background"
        }

        Text {
            bottomPadding: 4
            color: "white"
            font.pixelSize: 12
            opacity: 0.4
            text: "Background shown behind the lyrics on the now-playing screen."
            width: parent.width
            wrapMode: Text.WordWrap
        }

        Repeater {
            model: page.backgroundMethods

            delegate: Rectangle {
                id: option

                required property var modelData

                readonly property bool selected: Settings.lyricsBackground === modelData.id

                color: "transparent"
                height: 66
                radius: 12
                width: section.width

                Rectangle {
                    anchors.fill: parent
                    color: "white"
                    opacity: option.selected ? 0.12 : (optionMouse.containsMouse ? 0.06 : 0.0)
                    radius: 12
                }

                Rectangle {
                    id: radio

                    anchors.left: parent.left
                    anchors.leftMargin: 18
                    anchors.verticalCenter: parent.verticalCenter
                    border.color: option.selected ? "white" : Qt.rgba(1, 1, 1, 0.45)
                    border.width: 1.5
                    color: "transparent"
                    height: 18
                    radius: 9
                    width: 18

                    Rectangle {
                        anchors.centerIn: parent
                        color: "white"
                        height: 8
                        radius: 4
                        visible: option.selected
                        width: 8
                    }
                }

                Column {
                    anchors.left: radio.right
                    anchors.leftMargin: 16
                    anchors.right: parent.right
                    anchors.rightMargin: 18
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2

                    Text {
                        color: "white"
                        font.pixelSize: 15
                        opacity: option.selected ? 1.0 : 0.8
                        text: option.modelData.title
                    }

                    Text {
                        color: "white"
                        elide: Text.ElideRight
                        font.pixelSize: 12
                        opacity: 0.45
                        text: option.modelData.description
                        width: parent.width
                    }
                }

                MouseArea {
                    id: optionMouse

                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    hoverEnabled: true
                    onClicked: Settings.lyricsBackground = option.modelData.id
                }
            }
        }
    }
}
