pragma ComponentBehavior: Bound

import Karaoke 1.0
import QtQuick

// Cover, title and artist for one track. The now-playing page layers two of
// these during a track change so the outgoing and incoming metadata can slide
// past each other.
Column {
    id: root

    property Song song
    property real maxArtworkSize: width

    spacing: 16

    Artwork {
        height: width
        song: root.song
        width: Math.min(root.width, root.maxArtworkSize)
    }

    Text {
        color: "white"
        elide: Text.ElideRight
        font.pixelSize: 24
        font.weight: Font.Bold
        horizontalAlignment: Text.AlignHCenter
        text: root.song ? root.song.title : ""
        width: root.width
    }

    Text {
        color: "white"
        elide: Text.ElideRight
        font.pixelSize: 14
        horizontalAlignment: Text.AlignHCenter
        opacity: 0.6
        text: root.song ? root.song.artist : ""
        width: root.width
    }
}
