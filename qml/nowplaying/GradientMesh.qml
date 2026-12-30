import QtQuick

// Animated gradient mesh painted from the current song's cover palette.
//
// The palette lives on Song (extracted once from the cached cover, with a
// deterministic fallback for tracks that have no art). Colour changes are
// tweened, so moving to the next track cross-fades the mesh into its new
// colours while the bands keep drifting.
ShaderEffect {
    id: root

    property var song
    property real time: 0
    property real aspect: height > 0 ? width / height : 1.6
    // Set to Player.playing by the now-playing background; freezes the drift
    // when paused/stopped.
    property bool animating: true

    readonly property var coverPalette: root.song ? root.song.palette : []
    readonly property var coverWeights: root.song ? root.song.paletteWeights : []

    property color color1: coverPalette.length > 0 ? coverPalette[0] : "#3b2d5c"
    property color color2: coverPalette.length > 1 ? coverPalette[1] : "#1d2b4f"
    property color color3: coverPalette.length > 2 ? coverPalette[2] : "#5b2a4a"
    property color color4: coverPalette.length > 3 ? coverPalette[3] : "#24425a"
    property color color5: coverPalette.length > 4 ? coverPalette[4] : "#402f66"
    property real weight1: coverWeights.length > 0 ? coverWeights[0] : 0.30
    property real weight2: coverWeights.length > 1 ? coverWeights[1] : 0.25
    property real weight3: coverWeights.length > 2 ? coverWeights[2] : 0.20
    property real weight4: coverWeights.length > 3 ? coverWeights[3] : 0.15
    property real weight5: coverWeights.length > 4 ? coverWeights[4] : 0.10

    fragmentShader: "qrc:/shaders/gradientmesh.frag.qsb"
    vertexShader: "qrc:/shaders/gradientmesh.vert.qsb"

    Behavior on color1 { ColorAnimation { duration: 900; easing.type: Easing.InOutQuad } }
    Behavior on color2 { ColorAnimation { duration: 900; easing.type: Easing.InOutQuad } }
    Behavior on color3 { ColorAnimation { duration: 900; easing.type: Easing.InOutQuad } }
    Behavior on color4 { ColorAnimation { duration: 900; easing.type: Easing.InOutQuad } }
    Behavior on color5 { ColorAnimation { duration: 900; easing.type: Easing.InOutQuad } }
    Behavior on weight1 { NumberAnimation { duration: 900; easing.type: Easing.InOutQuad } }
    Behavior on weight2 { NumberAnimation { duration: 900; easing.type: Easing.InOutQuad } }
    Behavior on weight3 { NumberAnimation { duration: 900; easing.type: Easing.InOutQuad } }
    Behavior on weight4 { NumberAnimation { duration: 900; easing.type: Easing.InOutQuad } }
    Behavior on weight5 { NumberAnimation { duration: 900; easing.type: Easing.InOutQuad } }

    // Cap the slow drift at 20 fps, matching the blurred backdrop, and stop it
    // entirely when playback is paused or stopped.
    property double lastTick: 0
    Timer {
        interval: 50
        repeat: true
        running: root.visible && root.animating
        triggeredOnStart: true

        onRunningChanged: {
            if (!running)
                root.lastTick = 0;
        }

        onTriggered: {
            var now = Date.now();
            if (root.lastTick > 0)
                root.time += Math.min(0.1, (now - root.lastTick) / 1000);
            root.lastTick = now;
        }
    }
}
