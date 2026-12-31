import QtQuick
import QtQuick.Window

// Apple Music-style blurred artwork background for the now-playing screen.
//
// Modelled on the tvOS backdrop pipeline in amlbg:
//
//   cover art -> 4 rotating/orbiting copies -> blur -> warp + colour grade
//
// The layer composition and separable Gaussian blur run in a 256 px square
// offscreen buffer. Only the final warped, graded pass runs at full resolution.
// The backdrop animates at 20 fps and only while playback is active, so a
// paused or stopped now-playing screen costs no rendering work.
Item {
    id: root

    // The final pass overscans in the vertex shader so warping never exposes
    // uncovered corners. Clip it here so that overscan cannot spill outside
    // the now-playing page during stack transitions.
    clip: true

    property var song
    property real time: 0
    // Set to Player.playing by the now-playing background; freezes the animation
    // when paused/stopped without changing the current frame.
    property bool animating: true
    // True once the current song's cover has decoded into a slot (or there is
    // no cover, so the gradient fallback is already ready). The now-playing page
    // waits for this before starting a track-change transition, so it can
    // cross-fade from the old backdrop instead of dipping through black.
    readonly property bool ready: artItem.ready

    // The virtual "artwork" fed to the shader: the embedded cover when there is
    // one, otherwise the same gradient fallback used by the cover widget.
    readonly property bool hasArtwork: root.song
        && root.song.artworkSource.toString().length > 0
    readonly property string artworkUrl: root.hasArtwork
        ? root.song.artworkSource.toString() : ""

    readonly property real dpr: Screen.devicePixelRatio > 0
        ? Screen.devicePixelRatio : 1.0
    // The reference pipeline renders its colour field into a 256 px square,
    // independent of the window aspect. Item sizes are logical, so divide by
    // dpr to keep the physical texture at 256 px on HiDPI screens.
    readonly property real bufferPixels: 256
    readonly property real bufferSize: bufferPixels / dpr

    // Blur standard deviation as a fraction of the square buffer side
    // (50/480 in the reference) and post-blur saturation.
    property real blurAmount: 20.0 / 480.0
    property real saturation: 1.0
    property real blackScrim: 0.4
    property real whiteScrim: 0.05
    property real grain: 0.02
    property real warpCrop: 0.8

    // Fallback colours, tweened when the track changes.
    property color fallbackColorA: root.song ? root.song.colorA : "#3a3a55"
    property color fallbackColorB: root.song ? root.song.colorB : "#141420"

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

        // Which image slot is on top (-1 = none, so the fallback shows).
        property int activeSlot: -1
        // Previous slot kept fully opaque beneath a new cover while it fades in.
        property int fadingSlot: -1
        // Slot currently loading the next cover, if any.
        property int pendingSlot: -1
        property string pendingUrl: ""
        property string url: root.artworkUrl
        property bool initialized: false
        // Let the very first cover appear immediately if it is already cached;
        // everything after starts cross-fading.
        property bool animateChanges: false
        // True when the requested cover is visible (or its gradient fallback
        // is the intended result and no cover needs to load).
        property bool ready: false

        function slotAt(index) {
            return index === 0 ? slotA : slotB;
        }

        function fadeAt(index) {
            return index === 0 ? fadeA : fadeB;
        }

        function snapTo(index, value) {
            fadeAt(index).stop();
            slotAt(index).opacity = value;
        }

        function fadeTo(index, value) {
            var image = slotAt(index);
            if (!animateChanges || image.opacity === value) {
                snapTo(index, value);
                return;
            }
            var fade = fadeAt(index);
            fade.stop();
            fade.from = image.opacity;
            fade.to = value;
            fade.start();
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
            if (previous !== -1 && previous !== index) {
                fadingSlot = previous;
                snapTo(index, 0);
                fadeTo(index, 1);
                if (!animateChanges) {
                    snapTo(previous, 0);
                    fadingSlot = -1;
                }
            } else {
                fadingSlot = -1;
                fadeTo(index, 1);
            }
            ready = true;
        }

        function fadeFinished(index) {
            if (index !== activeSlot || slotAt(index).opacity < 0.999)
                return;
            if (fadingSlot !== -1 && fadingSlot !== index) {
                snapTo(fadingSlot, 0);
                fadingSlot = -1;
            }
        }

        function fadeOutCovers() {
            var visible = [];
            if (activeSlot !== -1)
                visible.push(activeSlot);
            if (fadingSlot !== -1 && fadingSlot !== activeSlot)
                visible.push(fadingSlot);
            activeSlot = -1;
            fadingSlot = -1;
            for (var i = 0; i < 2; ++i) {
                if (visible.indexOf(i) !== -1 && slotAt(i).opacity > 0.001)
                    fadeTo(i, 0);
                else
                    snapTo(i, 0);
            }
        }

        function failPending(index) {
            if (pendingSlot !== index)
                return;
            pendingSlot = -1;
            pendingUrl = "";
            var image = slotAt(index);
            image.source = "";
            // No cover to show for this track: fall back to its gradient.
            fadeOutCovers();
            ready = true;
        }

        function updateArtwork(url) {
            // Drop any load that has not been promoted yet.
            if (pendingSlot !== -1) {
                var pendingIndex = pendingSlot;
                var pending = slotAt(pendingIndex);
                pendingSlot = -1;
                pendingUrl = "";
                snapTo(pendingIndex, 0);
                pending.source = "";
            }

            if (url.length === 0) {
                // Fall back to the tinted gradient; fades the cover out.
                fadeOutCovers();
                ready = true;
                return;
            }

            var active = activeSlot !== -1 ? slotAt(activeSlot) : null;
            if (active && active.source.toString() === url && active.status === Image.Ready) {
                ready = true;
                return;
            }

            // A rapid track change can arrive mid-fade. Finish the old fade
            // instantly so the new target starts from a clean, hidden slot and
            // still gets its own cross-fade instead of snapping into place.
            if (activeSlot === -1) {
                snapTo(0, 0);
                snapTo(1, 0);
            } else {
                snapTo(activeSlot, 1);
                snapTo(1 - activeSlot, 0);
                fadingSlot = -1;
            }

            // Load into the hidden slot so the current cover stays visible while
            // the next one decodes, then cross-fade once it is ready.
            ready = false;
            var targetIndex = activeSlot === 0 ? 1 : 0;
            var target = slotAt(targetIndex);
            pendingSlot = targetIndex;
            pendingUrl = url;
            snapTo(targetIndex, 0);
            if (target.source.toString() !== url)
                target.source = url;
            if (target.source.toString() === url) {
                if (target.status === Image.Ready)
                    promote(targetIndex);
                else if (target.status === Image.Error)
                    failPending(targetIndex);
            }
        }

        Component.onCompleted: {
            initialized = true;
            updateArtwork(url);
            Qt.callLater(function() {
                artItem.animateChanges = true;
            });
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

        NumberAnimation {
            id: fadeA

            duration: 500
            easing.type: Easing.InOutQuad
            property: "opacity"
            target: slotA

            onFinished: artItem.fadeFinished(0)
        }

        NumberAnimation {
            id: fadeB

            duration: 500
            easing.type: Easing.InOutQuad
            property: "opacity"
            target: slotB

            onFinished: artItem.fadeFinished(1)
        }

        Image {
            id: slotA

            anchors.fill: parent
            asynchronous: true
            cache: true
            fillMode: Image.PreserveAspectCrop
            opacity: 0
            sourceSize.height: 512
            sourceSize.width: 512
            z: artItem.activeSlot === 0 ? 2 : 1

            onStatusChanged: {
                if (artItem.pendingSlot !== 0)
                    return;
                if (status === Image.Ready)
                    artItem.promote(0);
                else if (status === Image.Error)
                    artItem.failPending(0);
            }
        }

        Image {
            id: slotB

            anchors.fill: parent
            asynchronous: true
            cache: true
            fillMode: Image.PreserveAspectCrop
            opacity: 0
            sourceSize.height: 512
            sourceSize.width: 512
            z: artItem.activeSlot === 1 ? 2 : 1

            onStatusChanged: {
                if (artItem.pendingSlot !== 1)
                    return;
                if (status === Image.Ready)
                    artItem.promote(1);
                else if (status === Image.Error)
                    artItem.failPending(1);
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

    // ---- pass 1: four rotating/orbiting cover layers ---------------------
    ShaderEffect {
        id: compose

        height: root.bufferSize
        width: root.bufferSize

        property real aspect: root.height > 0 ? root.width / root.height : 1.6
        property var art: artTexture
        property real time: root.time

        blending: false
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

        height: root.bufferSize
        width: root.bufferSize

        property real dirX: 1.0
        property real dirY: 0.0
        property real sigma: root.blurAmount * root.bufferPixels
        property var source: composeTexture
        property real texelX: 1.0 / root.bufferPixels
        property real texelY: 1.0 / root.bufferPixels

        blending: false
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

        height: root.bufferSize
        width: root.bufferSize

        property real dirX: 0.0
        property real dirY: 1.0
        property real sigma: blurH.sigma
        property var source: blurHTexture
        property real texelX: 1.0 / root.bufferPixels
        property real texelY: 1.0 / root.bufferPixels

        blending: false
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

    // ---- pass 4: warp + colour grade at full resolution ------------------
    ShaderEffect {
        anchors.fill: parent
        mesh: GridMesh {
            resolution: Qt.size(64, 64)
        }

        property real blackScrim: root.blackScrim
        property real crop: root.warpCrop
        property real frame: Math.floor(root.time * 60) % 997
        property real grain: root.grain
        property real saturation: root.saturation
        property var source: blurVTexture
        property real viewH: root.height
        property real viewW: root.width
        property real whiteScrim: root.whiteScrim

        blending: false
        fragmentShader: "qrc:/shaders/present.frag.qsb"
        vertexShader: "qrc:/shaders/present.vert.qsb"
    }

    // Run the backdrop at 20 fps instead of the display refresh rate. Setting
    // root.time is what invalidates the shader chain; with no time change, Qt
    // Quick leaves the scene untouched.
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
