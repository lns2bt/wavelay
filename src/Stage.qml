import QtQuick
import Wavelay

// The picture itself: one shader at a time, fed by the backend, fading over
// when the style changes and away when the sound stops.
Item {
    id: stage

    required property color accent
    required property var themeColors
    property bool active: backend.audible || backend.editing
    readonly property bool drawing: active || presence > 0
    // 0 while there's nothing to hear, 1 while there is.
    property real presence: active ? 1 : 0
    property int shownStyle: backend.style

    readonly property var sources: ["aurora", "bars", "line", "wave", "spectrogram", "horizon", "orbit"]
    function paletteColors(index) {
        switch (index) {
        case 1: return ["#2458ff", "#35b6ff", "#ffe9b8", "#ff9a3d", "#ff4a4a"];
        case 2: return [stage.accent, themeColors.cyan, themeColors.blue, themeColors.magenta, themeColors.foreground];
        case 3: return ["#b9c6d6", "#d5dee9", "#ecf1f7", "#ffffff", "#ffffff"];
        case 4: return ["#ff3d55", "#ffb52e", "#3dffa0", "#2fa6ff", "#b05bff"];
        }
        return ["#35ff9b", "#14e8c4", "#2fa6ff", "#8a5bff", "#ff62cf"];
    }
    readonly property var colors: paletteColors(backend.palette)

    visible: drawing
    Behavior on presence { NumberAnimation { duration: 1400; easing.type: Easing.InOutQuad } }

    // One analysis per drawn frame; in a silence nothing runs at all.
    FrameAnimation {
        running: stage.drawing
        onTriggered: backend.tick(frameTime)
    }

    AudioTexture { id: liveTexture; width: 1; height: 1; backend: stage.source }
    AudioTexture { id: historyTexture; width: 1; height: 1; backend: stage.source; history: true }
    readonly property Backend source: backend

    Connections {
        target: backend
        function onStyleChanged() { change.restart(); }
    }
    SequentialAnimation {
        id: change
        NumberAnimation { target: effect; property: "opacity"; to: 0; duration: 180; easing.type: Easing.InQuad }
        ScriptAction { script: stage.shownStyle = backend.style }
        NumberAnimation { target: effect; property: "opacity"; to: 1; duration: 420; easing.type: Easing.OutQuad }
    }

    Item {
        anchors.fill: parent
        opacity: backend.opacity * stage.presence

        ShaderEffect {
            id: effect
            objectName: "effect"
            anchors.fill: parent
            // The aurora is soft all over, so half the pixels draw the same
            // picture for a quarter of the work.
            layer.enabled: stage.shownStyle === 0
            layer.smooth: true
            layer.textureSize: Qt.size(Math.max(1, Math.ceil(width * dpr / 2)), Math.max(1, Math.ceil(height * dpr / 2)))

            property real time: backend.time
            property real bass: backend.bass
            property real mid: backend.mid
            property real treble: backend.treble
            property real level: backend.level
            property real beat: backend.beat
            property real head: backend.historyHead
            property real shade: backend.shade
            property real dpr: Screen.devicePixelRatio
            property size size: Qt.size(Math.max(1, width), Math.max(1, height))
            property color color0: stage.colors[0]
            property color color1: stage.colors[1]
            property color color2: stage.colors[2]
            property color color3: stage.colors[3]
            property color color4: stage.colors[4]
            property var live: liveTexture
            property var history: historyTexture

            Behavior on color0 { ColorAnimation { duration: 600 } }
            Behavior on color1 { ColorAnimation { duration: 600 } }
            Behavior on color2 { ColorAnimation { duration: 600 } }
            Behavior on color3 { ColorAnimation { duration: 600 } }
            Behavior on color4 { ColorAnimation { duration: 600 } }

            fragmentShader: "qrc:/shaders/" + stage.sources[stage.shownStyle] + ".frag.qsb"
        }
    }
}
