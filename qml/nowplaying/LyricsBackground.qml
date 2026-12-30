pragma ComponentBehavior: Bound

import Karaoke 1.0
import QtQuick

// The now-playing backdrop behind the lyrics, chosen in Settings.
//
// `BlurredArtwork` is the full Apple Music-style cover blur pipeline. The
// `GradientMesh` method is the older flowing palette shader, kept as an
// alternative. `solid` simply leaves the dark page background in place.
Item {
    id: root

    property var song
    readonly property string method: Settings.lyricsBackground

    Loader {
        anchors.fill: parent
        sourceComponent: root.method === "mesh" ? meshComponent
            : root.method === "solid" ? solidComponent
            : blurredComponent
    }

    Component {
        id: blurredComponent

        BlurredArtwork {
            anchors.fill: parent
            animating: Player.playing
            song: root.song
        }
    }

    Component {
        id: meshComponent

        GradientMesh {
            anchors.fill: parent
            animating: Player.playing
            song: root.song
        }
    }

    Component {
        id: solidComponent

        Rectangle {
            anchors.fill: parent
            color: "#08080c"
        }
    }
}
