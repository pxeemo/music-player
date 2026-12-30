pragma ComponentBehavior: Bound

import Karaoke 1.0
import QtQuick
import QtQuick.Layouts

// The now-playing screen.
//
// Three columns: the queue on the left, the cover/transport in the middle and
// the lyrics on the right. The two side panes are mutually exclusive - opening
// one closes the other - and each animates its width in or out.
Item {
    id: page

    property var stackView
    property Song song: Player.currentSong

    // During a track change the outgoing summary slides and fades away while
    // the incoming one takes its place. `transitionDirection` is the visual
    // motion: -1 slides left for next, +1 slides right for previous.
    property Song shownSong: null
    property Song outgoingSong: null
    // The next track waiting for its backdrop to decode before the transition
    // starts. `backgroundSong` starts loading it immediately while the current
    // artwork stays on screen.
    property Song pendingSong: null
    property Song backgroundSong: null
    property int transitionDirection: -1
    readonly property real trackSlideDistance: 32

    property bool lyricsOpen: true
    property bool queueOpen: false
    // When true the lyrics pane shows the raw dump of the parsed document.
    property bool showRaw: false

    // Animated 0..1 open fractions. Driving layout from these (rather than
    // animating widths directly) keeps resizes correct.
    property real lyricsFrac: lyricsOpen ? 1 : 0
    property real queueFrac: queueOpen ? 1 : 0

    readonly property real sideWidth: Math.min(380, layout.width * 0.5)
    readonly property real infoWidth: 280
    readonly property real maxLyricsWidth: 760
    // With the info fixed and lyrics capped, share leftover width evenly
    // between the two outer margins and the column gap so they stay similar.
    readonly property real minSpacing: 48
    readonly property real layoutSpacing: Math.max(minSpacing,
                                                   (width - infoWidth - maxLyricsWidth) / 3)
    // Width of the lyrics pane when fully open on the current screen size.
    readonly property real lyricsPaneWidth: Math.max(0, Math.min(maxLyricsWidth,
                                                                  layout.width - layoutSpacing - infoWidth))
    readonly property bool repeatActive: Player.repeatMode !== Player.RepeatOff
    readonly property var lyricsDocument: page.song ? page.song.document : null
    // Names the kind of sync the current document actually has.
    readonly property string lyricsTitle: {
        if (!lyricsDocument || !lyricsDocument.timed)
            return "Lyrics";
        return lyricsDocument.karaoke ? "Karaoke Lyrics" : "Synced Lyrics";
    }

    Behavior on lyricsFrac {
        NumberAnimation {
            duration: 250
            easing.type: Easing.InOutQuad
        }
    }

    Behavior on queueFrac {
        NumberAnimation {
            duration: 250
            easing.type: Easing.InOutQuad
        }
    }

    Component.onCompleted: {
        page.shownSong = page.song;
        page.backgroundSong = page.song;
    }
    onSongChanged: page.changeSong()

    function changeSong() {
        if (!page.song) {
            songTransition.stop();
            page.pendingSong = null;
            page.outgoingSong = null;
            page.shownSong = null;
            page.backgroundSong = null;
            currentSummary.x = 0;
            currentSummary.opacity = 1;
            return;
        }
        if (!page.shownSong) {
            page.shownSong = page.song;
            page.backgroundSong = page.song;
            page.pendingSong = null;
            return;
        }
        if (page.song === page.shownSong) {
            page.pendingSong = null;
            if (page.backgroundSong !== page.shownSong)
                page.backgroundSong = page.shownSong;
            return;
        }

        // Load the next backdrop first. The current art and metadata stay on
        // screen until it is ready, then both transition together.
        page.pendingSong = page.song;
        page.backgroundSong = page.song;
        Qt.callLater(page.checkTrackReady);
    }

    function checkTrackReady() {
        var target = page.pendingSong;
        if (!target || target !== page.song)
            return;
        if (page.shownSong === target) {
            page.pendingSong = null;
            return;
        }
        if (!background.ready)
            return;
        page.pendingSong = null;
        page.startSongTransition(target);
    }

    function startSongTransition(target) {
        songTransition.stop();

        // Player reports +1 for next and -1 for previous; the artwork and
        // metadata slide the opposite way: left for next, right for previous.
        page.transitionDirection = Player.trackChangeDirection < 0 ? 1 : -1;
        page.outgoingSong = page.shownSong;
        page.shownSong = target;

        outgoingSummary.x = 0;
        outgoingSummary.opacity = 1;
        currentSummary.x = -page.transitionDirection * page.trackSlideDistance;
        currentSummary.opacity = 0;

        songTransition.restart();
    }

    function toggleLyrics() {
        lyricsOpen = !lyricsOpen;
        if (lyricsOpen)
            queueOpen = false;
    }

    function toggleQueue() {
        queueOpen = !queueOpen;
        if (queueOpen)
            lyricsOpen = false;
    }

    function formatTime(seconds) {
        var s = Math.max(0, seconds);
        var m = Math.floor(s / 60);
        var r = Math.floor(s % 60);
        return m + ":" + (r < 10 ? "0" : "") + r;
    }

    Rectangle {
        anchors.fill: parent
        color: "#08080c"
    }

    // Animated background chosen in Settings. A faint dark scrim keeps the
    // white foreground legible when the artwork is bright.
    LyricsBackground {
        id: background

        anchors.fill: parent
        song: page.backgroundSong
    }

    Connections {
        target: background

        function onReadyChanged() {
            if (background.ready)
                page.checkTrackReady();
        }
    }

    Rectangle {
        anchors.fill: parent
        color: "#2b000000"
    }

    // ---- back ------------------------------------------------------------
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

    // ---- queue | cover | lyrics -----------------------------------------
    RowLayout {
        id: layout

        anchors.bottom: parent.bottom
        anchors.bottomMargin: 40
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: back.bottom
        anchors.topMargin: 20
        width: Math.max(0, page.width - 2 * page.layoutSpacing)
        // Side-pane gaps are part of the animated fractions below, so panels
        // and their gaps grow and collapse together.
        spacing: 0

        // Left: the queue.
        Item {
            id: queuePanel

            Layout.fillHeight: true
            Layout.fillWidth: false
            Layout.preferredWidth: page.sideWidth * page.queueFrac
            Layout.rightMargin: page.layoutSpacing * page.queueFrac
            clip: true
            opacity: page.queueFrac
            visible: page.queueFrac > 0

            QueuePanel {
                anchors.fill: parent

                onSongChosen: function (index) {
                    Player.playQueueIndex(index);
                }
            }
        }

        // Centre: cover, metadata and controls. The info keeps its fixed width
        // while lyrics are open so the lyrics can use all the remaining space;
        // with lyrics hidden it expands to stay centred.
        Item {
            id: infoPanel

            Layout.fillHeight: true
            Layout.fillWidth: true
            Layout.minimumWidth: 0

            Column {
                id: info

                anchors.centerIn: parent
                spacing: 16
                width: Math.min(page.infoWidth, infoPanel.width)

                Item {
                    id: summarySlot

                    height: Math.max(currentSummary.implicitHeight,
                                     outgoingSummary.implicitHeight)
                    width: parent.width

                    TrackSummary {
                        id: currentSummary

                        maxArtworkSize: infoPanel.height * 0.42
                        song: page.shownSong
                        width: summarySlot.width
                    }

                    TrackSummary {
                        id: outgoingSummary

                        maxArtworkSize: infoPanel.height * 0.42
                        opacity: 0
                        song: page.outgoingSong
                        visible: page.outgoingSong !== null
                        width: summarySlot.width
                    }

                    ParallelAnimation {
                        id: songTransition

                        NumberAnimation {
                            duration: 340
                            easing.type: Easing.OutCubic
                            property: "x"
                            target: currentSummary
                            to: 0
                        }

                        NumberAnimation {
                            duration: 260
                            easing.type: Easing.OutQuad
                            property: "opacity"
                            target: currentSummary
                            to: 1
                        }

                        NumberAnimation {
                            duration: 300
                            easing.type: Easing.InCubic
                            property: "x"
                            target: outgoingSummary
                            to: page.transitionDirection * page.trackSlideDistance
                        }

                        NumberAnimation {
                            duration: 220
                            easing.type: Easing.OutQuad
                            property: "opacity"
                            target: outgoingSummary
                            to: 0
                        }

                        onFinished: {
                            page.outgoingSong = null;
                            outgoingSummary.x = 0;
                            outgoingSummary.opacity = 0;
                            currentSummary.x = 0;
                            currentSummary.opacity = 1;
                        }
                    }
                }

                Text {
                    color: "white"
                    elide: Text.ElideRight
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    opacity: 0.8
                    text: Player.errorString
                    visible: Player.errorString.length > 0
                    width: parent.width
                }

                // ---- seek bar ----
                Item {
                    id: seekbar

                    height: 20
                    width: parent.width

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        color: "white"
                        height: 4
                        opacity: 0.2
                        radius: 2
                        width: parent.width
                    }

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        color: "white"
                        height: 4
                        radius: 2
                        width: parent.width * (Player.duration > 0 ? Math.min(1, Player.position / Player.duration) : 0)
                    }

                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor

                        onClicked: function (mouse) {
                            if (Player.duration > 0)
                                Player.seek(mouse.x / width * Player.duration);
                        }
                    }
                }

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    color: "white"
                    font.family: "monospace"
                    font.pixelSize: 13
                    opacity: 0.5
                    text: page.formatTime(Player.position) + " / " + page.formatTime(Player.duration)
                }

                // ---- previous / play / next ----
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 28

                    Text {
                        color: "white"
                        font.pixelSize: 15
                        opacity: 0.8
                        text: "Prev"

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: Player.previous()
                        }
                    }

                    Text {
                        color: "white"
                        font.pixelSize: 16
                        font.weight: Font.Bold
                        text: Player.playing ? "Pause" : "Play"

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: Player.toggle()
                        }
                    }

                    Text {
                        color: "white"
                        font.pixelSize: 15
                        opacity: 0.8
                        text: "Next"

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: Player.next()
                        }
                    }
                }

                // ---- volume ----
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 10

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        color: "white"
                        font.pixelSize: 12
                        opacity: 0.55
                        text: "Vol"
                    }

                    Item {
                        id: volumeSlider

                        anchors.verticalCenter: parent.verticalCenter
                        height: 20
                        width: 140

                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            color: "white"
                            height: 4
                            opacity: 0.2
                            radius: 2
                            width: parent.width
                        }

                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            color: "white"
                            height: 4
                            radius: 2
                            width: parent.width * Player.volume
                        }

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor

                            function setVolume(x) {
                                Player.volume = Math.max(0, Math.min(1, x / width));
                            }

                            onPressed: function (mouse) {
                                setVolume(mouse.x);
                            }
                            onPositionChanged: function (mouse) {
                                if (pressed)
                                    setVolume(mouse.x);
                            }
                        }
                    }
                }

                // ---- lyrics / queue / repeat / shuffle / raw ----
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 14

                    Text {
                        color: "white"
                        font.pixelSize: 13
                        opacity: page.lyricsOpen ? 1.0 : 0.55
                        text: "Lyrics"

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: page.toggleLyrics()
                        }
                    }

                    Text {
                        color: "white"
                        font.pixelSize: 13
                        opacity: page.queueOpen ? 1.0 : 0.55
                        text: "Queue"

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: page.toggleQueue()
                        }
                    }

                    Text {
                        color: "white"
                        font.pixelSize: 13
                        opacity: page.repeatActive ? 1.0 : 0.55
                        text: Player.repeatMode === Player.RepeatOne ? "Repeat 1" : (Player.repeatMode === Player.RepeatAll ? "Repeat all" : "Repeat")

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: Player.cycleRepeat()
                        }
                    }

                    Text {
                        color: "white"
                        font.pixelSize: 13
                        opacity: Player.shuffle ? 1.0 : 0.55
                        text: "Shuffle"

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                Player.toggleShuffle();


                            }
                        }
                    }

                    Text {
                        color: "white"
                        font.pixelSize: 13
                        opacity: page.showRaw ? 1.0 : 0.55
                        text: "Raw"

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: page.showRaw = !page.showRaw
                        }
                    }
                }
            }
        }

        // Right: the lyrics.
        Item {
            id: lyricsPanel

            Layout.fillHeight: true
            Layout.fillWidth: false
            Layout.preferredWidth: page.lyricsPaneWidth * page.lyricsFrac
            Layout.leftMargin: page.layoutSpacing * page.lyricsFrac
            clip: true
            opacity: page.lyricsFrac
            visible: page.lyricsFrac > 0

            Text {
                anchors.left: parent.left
                anchors.top: parent.top
                color: "white"
                font.pixelSize: 13
                opacity: 0.5
                text: page.lyricsTitle + (page.showRaw ? " \u00b7 raw" : "")
            }

            // Keep the lyrics at their fully-open width while the pane itself
            // clips open or closed. Following the panel width would re-wrap
            // every line (and resize the shader textures) on every frame of
            // the animation.
            LyricsView {
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.topMargin: 26
                song: page.song
                visible: !page.showRaw
                width: page.lyricsPaneWidth
            }

            // Raw lyrics for debug
            RawLyricsView {
                anchors.bottom: parent.bottom
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.topMargin: 26
                emptyText: "(no parsed lyrics document)"
                monospace: true
                text: page.song && page.song.document ? page.song.document.debugText : ""
                visible: page.showRaw
                width: page.lyricsPaneWidth
            }
        }
    }
}
