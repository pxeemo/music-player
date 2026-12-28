import QtQuick

// Animated gradient mesh painted from the current song's cover palette.
//
// The palette lives on Song (extracted once from the cached cover, with a
// deterministic fallback for tracks that have no art). Colour changes are
// tweened, so moving to the next track cross-fades the mesh into its new
// colours while the blobs keep drifting.
ShaderEffect {
    id: root

    property var song
    property real time: 0
    property real aspect: height > 0 ? width / height : 1.6
    // Random per-launch seed so the field never starts in the same state.
    property real seed: 0

    Component.onCompleted: seed = Math.random() * 100.0

    readonly property var palette: root.song ? root.song.palette : []
    readonly property var weights: root.song ? root.song.paletteWeights : []

    property color color1: palette.length > 0 ? palette[0] : "#3b2d5c"
    property color color2: palette.length > 1 ? palette[1] : "#1d2b4f"
    property color color3: palette.length > 2 ? palette[2] : "#5b2a4a"
    property color color4: palette.length > 3 ? palette[3] : "#24425a"
    property color color5: palette.length > 4 ? palette[4] : "#402f66"
    property real weight1: weights.length > 0 ? weights[0] : 0.30
    property real weight2: weights.length > 1 ? weights[1] : 0.25
    property real weight3: weights.length > 2 ? weights[2] : 0.20
    property real weight4: weights.length > 3 ? weights[3] : 0.15
    property real weight5: weights.length > 4 ? weights[4] : 0.10

    fragmentShader: "qrc:/shaders/mesh.frag.qsb"
    vertexShader: "qrc:/shaders/mesh.vert.qsb"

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

    FrameAnimation {
        running: root.visible
        onTriggered: root.time += frameTime
    }
}
