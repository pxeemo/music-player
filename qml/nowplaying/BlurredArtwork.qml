import QtQuick
import QtQuick.Window

// Apple Music-style blurred artwork background for the now-playing screen.
//
// The effect works from the actual cover art rather than a derived palette:
//
//   cover art -> 4 rotating/orbiting copies -> twist -> blur -> saturate
//
// All stages are GPU shaders. The composite, blur and twist run at a reduced
// resolution so even a wide blur stays cheap; only the final saturation pass
// runs at full resolution.
Item {
    id: root

    property var song
    property real time: 0

    // The virtual "artwork" fed to the shader: the embedded cover when there is
    // one, otherwise the same gradient fallback used by the cover widget.
    readonly property bool hasArtwork: root.song
        && root.song.artworkSource.toString().length > 0
    readonly property string artworkUrl: root.hasArtwork
        ? root.song.artworkSource.toString() : ""

    readonly property real dpr: Screen.devicePixelRatio > 0
        ? Screen.devicePixelRatio : 1.0
    // Long edge of the offscreen colour-field textures, in physical pixels.
    // The Gaussian blur is very wide, so a small field holds all the detail
    // that survives it and lets the kernel sample every texel.
    readonly property real renderLongEdge: 192
    readonly property real renderScale: Math.min(1.0,
        renderLongEdge / (Math.max(1, root.width, root.height) * root.dpr))
    readonly property real renderW: Math.max(1, root.width * renderScale)
    readonly property real renderH: Math.max(1, root.height * renderScale)
    readonly property real textureW: Math.max(1, root.renderW * root.dpr)
    readonly property real textureH: Math.max(1, root.renderH * root.dpr)

    // Blur standard deviation as a fraction of the viewport's long edge.
    property real blurAmount: 0.115
    // Reference effect's AdjustmentFilter value.
    property real saturation: 2.75

    // Fallback colours, tweened when the track changes.
    property color fallbackColorA: root.song ? root.song.colorA : "#3a3a55"
    property color fallbackColorB: root.song ? root.song.colorB : "#141420"
    readonly property color baseColor: fallbackColorA

    Behavior on fallbackColorA {
        ColorAnimation { duration: 500; easing.type: Easing.InOutQuad }
    }
    Behavior on fallbackColorB {
        ColorAnimation { duration: 500; easing.type: Easing.InOutQuad }
    }

    // ---- cover texture ---------------------------------------------------
    Item {
        id: artItem

        height: 512
        width: 512

        // Which image slot is visible (-1 = none, so the fallback shows).
        property int activeSlot: -1
        // Previous slot kept fully opaque beneath a new cover while it fades in.
        property int fadingSlot: -1
        // Slot currently loading the next cover, if any.
        property int pendingSlot: -1
        property string pendingUrl: ""
        property string url: root.artworkUrl
        property bool initialized: false
        // Let the very first cover appear immediately; animate later changes.
        property bool animateChanges: false
        property bool hasShownArt: false

        function slotAt(index) {
            return index === 0 ? slotA : slotB;
        }

        function promote(index) {
            if (pendingSlot !== index || pendingUrl.length === 0)
                return;
            var image = slotAt(index);
            if (image.status !== Image.Ready || image.source.toString() !== pendingUrl)
                return;
            var previous = activeSlot;
            pendingSlot = -1;
            pendingUrl = "";
            activeSlot = index;
            if (hasShownArt) {
                if (previous !== -1 && previous !== index)
                    fadingSlot = previous;
            } else {
                hasShownArt = true;
                Qt.callLater(function() {
                    artItem.animateChanges = true;
                });
            }
        }

        function updateArtwork(url) {
            // Drop any load that has not been promoted yet.
            if (pendingSlot !== -1) {
                var pending = slotAt(pendingSlot);
                pendingSlot = -1;
                pendingUrl = "";
                pending.source = "";
            }

            if (url.length === 0) {
                // Fall back to the tinted gradient; fades the cover out.
                activeSlot = -1;
                fadingSlot = -1;
                return;
            }

            var active = activeSlot !== -1 ? slotAt(activeSlot) : null;
            if (active && active.source.toString() === url && active.status === Image.Ready)
                return;

            // Load into the hidden slot so the current cover stays visible while
            // the next one decodes, then cross-fade once it is ready.
            var targetIndex = activeSlot === 0 ? 1 : 0;
            var target = slotAt(targetIndex);
            pendingSlot = targetIndex;
            pendingUrl = url;
            if (target.source.toString() !== url)
                target.source = url;
            if (target.status === Image.Ready)
                promote(targetIndex);
        }

        Component.onCompleted: {
            initialized = true;
            updateArtwork(url);
        }

        onUrlChanged: {
            if (initialized)
                updateArtwork(url);
        }

        // Shared backdrop: a gradient from the track's generated colours.
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop {
                    color: root.fallbackColorA
                    position: 0.0
                }
                GradientStop {
                    color: root.fallbackColorB
                    position: 1.0
                }
            }
        }

        Image {
            id: slotA

            anchors.fill: parent
            asynchronous: true
            cache: true
            fillMode: Image.PreserveAspectCrop
            opacity: (artItem.activeSlot === 0 || artItem.fadingSlot === 0) ? 1 : 0
            sourceSize.height: 512
            sourceSize.width: 512
            z: artItem.activeSlot === 0 ? 2 : 1

            Behavior on opacity {
                enabled: artItem.animateChanges
                NumberAnimation {
                    duration: 500
                    easing.type: Easing.InOutQuad
                }
            }

            onOpacityChanged: {
                if (opacity >= 0.999 && artItem.activeSlot === 0
                        && artItem.fadingSlot === 0)
                    artItem.fadingSlot = -1;
            }

            onStatusChanged: {
                if (artItem.pendingSlot !== 0)
                    return;
                if (status === Image.Ready)
                    artItem.promote(0);
                else if (status === Image.Error || status === Image.Null)
                    artItem.pendingSlot = -1;
            }
        }

        Image {
            id: slotB

            anchors.fill: parent
            asynchronous: true
            cache: true
            fillMode: Image.PreserveAspectCrop
            opacity: (artItem.activeSlot === 1 || artItem.fadingSlot === 1) ? 1 : 0
            sourceSize.height: 512
            sourceSize.width: 512
            z: artItem.activeSlot === 1 ? 2 : 1

            Behavior on opacity {
                enabled: artItem.animateChanges
                NumberAnimation {
                    duration: 500
                    easing.type: Easing.InOutQuad
                }
            }

            onOpacityChanged: {
                if (opacity >= 0.999 && artItem.activeSlot === 1
                        && artItem.fadingSlot === 1)
                    artItem.fadingSlot = -1;
            }

            onStatusChanged: {
                if (artItem.pendingSlot !== 1)
                    return;
                if (status === Image.Ready)
                    artItem.promote(1);
                else if (status === Image.Error || status === Image.Null)
                    artItem.pendingSlot = -1;
            }
        }
    }

    ShaderEffectSource {
        id: artTexture

        hideSource: true
        live: true
        opacity: 0
        smooth: true
        sourceItem: artItem
        wrapMode: ShaderEffectSource.ClampToEdge
    }

    // ---- pass 1: layered covers + twist ----------------------------------
    ShaderEffect {
        id: compose

        height: root.renderH
        width: root.renderW

        property var art: artTexture
        property color baseColor: root.baseColor
        property real time: root.time
        property real viewH: root.height
        property real viewW: root.width

        fragmentShader: "qrc:/shaders/mesh.frag.qsb"
        vertexShader: "qrc:/shaders/mesh.vert.qsb"
    }

    ShaderEffectSource {
        id: composeTexture

        hideSource: true
        live: true
        opacity: 0
        smooth: true
        sourceItem: compose
        wrapMode: ShaderEffectSource.ClampToEdge
    }

    // ---- pass 2: horizontal blur -----------------------------------------
    ShaderEffect {
        id: blurH

        height: root.renderH
        width: root.renderW

        property real dirX: 1.0
        property real dirY: 0.0
        property real sigma: root.blurAmount * Math.max(root.textureW,
                                                        root.textureH)
        property var source: composeTexture
        property real texelX: 1.0 / root.textureW
        property real texelY: 1.0 / root.textureH

        fragmentShader: "qrc:/shaders/blur.frag.qsb"
        vertexShader: "qrc:/shaders/blur.vert.qsb"
    }

    ShaderEffectSource {
        id: blurHTexture

        hideSource: true
        live: true
        opacity: 0
        smooth: true
        sourceItem: blurH
        wrapMode: ShaderEffectSource.ClampToEdge
    }

    // ---- pass 3: vertical blur -------------------------------------------
    ShaderEffect {
        id: blurV

        height: root.renderH
        width: root.renderW

        property real dirX: 0.0
        property real dirY: 1.0
        property real sigma: blurH.sigma
        property var source: blurHTexture
        property real texelX: 1.0 / root.textureW
        property real texelY: 1.0 / root.textureH

        fragmentShader: "qrc:/shaders/blur.frag.qsb"
        vertexShader: "qrc:/shaders/blur.vert.qsb"
    }

    ShaderEffectSource {
        id: blurVTexture

        hideSource: true
        live: true
        opacity: 0
        smooth: true
        sourceItem: blurV
        wrapMode: ShaderEffectSource.ClampToEdge
    }

    // ---- pass 4: saturation + vignette at full resolution ----------------
    ShaderEffect {
        anchors.fill: parent

        property real saturation: root.saturation
        property var source: blurVTexture

        fragmentShader: "qrc:/shaders/present.frag.qsb"
        vertexShader: "qrc:/shaders/present.vert.qsb"
    }

    FrameAnimation {
        running: root.visible

        onTriggered: root.time += frameTime
    }
}
