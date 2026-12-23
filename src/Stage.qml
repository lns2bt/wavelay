import QtQuick
import Wavelay

// The pictures: one shader at a time, changing over in a front of light when
// the style changes, and fading away when the sound stops.
Item {
    id: stageItem

    required property color accent
    required property var themeColors
    property bool active: backend.audible || backend.editing
    readonly property bool drawing: active || presence > 0
    // 0 while there's nothing to hear, 1 while there is.
    property real presence: active ? 1 : 0

    readonly property var sources: ["aurora", "bars", "line", "wave", "spectrogram", "horizon", "orbit", "eclipse", "galaxy", "meteors", "blackhole", "saturn", "nebula", "warp"]
    // What a pixel of a picture costs, where that's more than usual.
    readonly property var efforts: ({12: 1.6, 13: 1.25})
    // Theme colors are made for text, and as light the pale ones look white.
    function vivid(color) {
        return color.hsvHue < 0 ? color : Qt.hsva(color.hsvHue, Math.max(0.68, color.hsvSaturation), 1, 1)
    }

    function paletteColors(index) {
        if (index >= backend.builtInPalettes) {
            const own = backend.customPalettes[index - backend.builtInPalettes];
            if (own)
                return own.colors;
        }
        switch (index) {
        case 1: return ["#2458ff", "#35b6ff", "#ffcf6b", "#ff9a3d", "#ff4a4a"];
        case 2: return [themeColors.green, themeColors.cyan, stageItem.accent, themeColors.magenta, themeColors.red].map(stageItem.vivid);
        case 3: return ["#ff3d55", "#ffb52e", "#3dffa0", "#2fa6ff", "#b05bff"];
        case 4: if (cover.colors.length === 5) return cover.colors;
        }
        return ["#35ff9b", "#14e8c4", "#2fa6ff", "#8a5bff", "#ff62cf"];
    }
    readonly property var colors: paletteColors(backend.palette)
    property color color0: colors[0]
    property color color1: colors[1]
    property color color2: colors[2]
    property color color3: colors[3]
    property color color4: colors[4]
    // At once while a color is being picked, so it follows the mouse.
    readonly property int colorFade: backend.autoHeld ? 0 : 1100
    Behavior on color0 { ColorAnimation { duration: stageItem.colorFade } }
    Behavior on color1 { ColorAnimation { duration: stageItem.colorFade } }
    Behavior on color2 { ColorAnimation { duration: stageItem.colorFade } }
    Behavior on color3 { ColorAnimation { duration: stageItem.colorFade } }
    Behavior on color4 { ColorAnimation { duration: stageItem.colorFade } }

    visible: drawing
    Behavior on presence { NumberAnimation { duration: 1400; easing.type: Easing.InOutQuad } }

    // One analysis per drawn frame; in a silence nothing runs at all.
    FrameAnimation {
        running: stageItem.drawing
        onTriggered: {
            backend.tick(frameTime);
            nowPlaying.tick(frameTime);
        }
    }

    readonly property Backend feed: backend
    property alias liveTexture: live
    property alias historyTexture: past
    AudioTexture { id: live; width: 1; height: 1; backend: stageItem.feed }
    AudioTexture { id: past; width: 1; height: 1; backend: stageItem.feed; history: true }

    // Two pictures take turns: the one showing, and the one that comes next.
    property int shownStyle: backend.style
    property bool swapped: false
    readonly property Picture showing: swapped ? second : first
    readonly property bool changing: change.running
    property real reveal: 1
    property int transitionKind: 3
    property real transitionSeed: 0

    function show(style) {
        // A change in the middle of another begins from that one's end.
        change.stop();
        settle();
        const going = showing, coming = swapped ? first : second;
        coming.style = style;
        going.role = -1;
        coming.role = 1;
        reveal = 0;
        transitionKind = (transitionKind + 1) % 4;
        transitionSeed = Math.random() * 40;
        swapped = !swapped;
        shownStyle = style;
        change.start();
    }
    function settle() {
        first.role = 0;
        second.role = 0;
    }
    Connections {
        target: backend
        function onStyleChanged() { stageItem.show(backend.style); }
    }
    SequentialAnimation {
        id: change
        NumberAnimation { target: stageItem; property: "reveal"; from: 0; to: 1; duration: 1900; easing.type: Easing.InOutSine }
        ScriptAction { script: stageItem.settle() }
    }

    Item {
        anchors.fill: parent
        // The lower part of the opacity fades everything; the upper part makes
        // the shapes solid instead, so 100 % really covers the video.
        readonly property real fade: Math.min(1, backend.opacity / 0.7)
        opacity: fade * stageItem.presence

        Picture {
            objectName: "shade"
            anchors.fill: parent
            stage: stageItem
            source: "shade"
            visible: backend.shade > 0
        }
        Picture {
            id: first
            objectName: "first"
            anchors.fill: parent
            stage: stageItem
            source: stageItem.sources[style]
            soft: style === 0
            effort: stageItem.efforts[style] ?? 1
            visible: stageItem.showing === first || role !== 0
            Component.onCompleted: style = backend.style
        }
        Picture {
            id: second
            objectName: "second"
            anchors.fill: parent
            stage: stageItem
            source: stageItem.sources[style]
            soft: style === 0
            effort: stageItem.efforts[style] ?? 1
            visible: stageItem.showing === second || role !== 0
        }
    }
}
