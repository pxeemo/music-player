pragma ComponentBehavior: Bound

import Karaoke 1.0
import QtQuick
import QtQuick.Controls

// Window shell. The app has two screens: the songs list (root) and the
// now-playing screen pushed on top of it. A mini player sits under both while
// something is playing; tapping it returns to now playing.
ApplicationWindow {
    id: window
    flags:  Qt.WindowSystemMenuHint | Qt.WindowMinimizeButtonHint
    readonly property bool miniVisible: Player.currentSong !== null && stack.depth === 1
    // Seconds moved by the left/right arrow keys.
    property int seekStep: 5
    
    color: "#08080c"
    height: screen.height * 0.8
    title: "Karaoke"
    visible: true
    width: screen.width * 0.8

    Component.onCompleted: MusicLibrary.scan()

    // Arrow keys seek; keep the target inside the song.
    function seekBy(seconds) {
        if (Player.duration <= 0)
            return;
        Player.seek(Math.max(0, Math.min(Player.duration, Player.position + seconds)));
    }

    Item {
        anchors.fill: parent

        StackView {
            id: stack

            anchors.bottom: mini.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            initialItem: SongsPage {
                stackView: stack
            }
        }

        MiniPlayer {
            id: mini

            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            clip: true
            height: window.miniVisible ? 72 : 0
            opacity: window.miniVisible ? 1 : 0
            stackView: stack

            Behavior on height {
                NumberAnimation {
                    duration: 250
                    easing.type: Easing.InOutQuad
                }
            }

            Behavior on opacity {
                NumberAnimation {
                    duration: 200
                }
            }
        }
    }

    // Playback keys work anywhere in the window. A focused text field gets
    // first claim on them from Qt, so typing in the search box is unaffected.
    Shortcut {
        sequence: "Space"

        onActivated: Player.toggle()
    }

    // Seeking repeats while the key is held; changing tracks does not, so the
    // Ctrl combinations below keep their auto-repeat off.
    Shortcut {
        enabled: Player.duration > 0
        sequence: "Left"

        onActivated: window.seekBy(-window.seekStep)
    }

    Shortcut {
        enabled: Player.duration > 0
        sequence: "Right"

        onActivated: window.seekBy(window.seekStep)
    }

    Shortcut {
        autoRepeat: false
        enabled: Player.currentSong !== null
        sequence: "Ctrl+Left"

        onActivated: Player.previous()
    }

    Shortcut {
        autoRepeat: false
        enabled: Player.currentSong !== null
        sequence: "Ctrl+Right"

        onActivated: Player.next()
    }

    // Lyrics only exist on the now-playing screen; L is the mnemonic and does
    // not clash with anything else in the window.
    Shortcut {
        enabled: stack.depth > 1 && stack.currentItem !== null
            && typeof stack.currentItem.toggleLyrics === "function"
        sequence: "L"

        onActivated: stack.currentItem.toggleLyrics()
    }

    // Escape mirrors the "‹ Songs" link.
    Shortcut {
        enabled: stack.depth > 1
        sequence: "Escape"

        onActivated: stack.pop()
    }
}
