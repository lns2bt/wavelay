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

    readonly property var sources: ["aurora", "bars", "line", "wave", "spectrogram", "horizon", "orbit"]
    function paletteColors(index) {
        if (index >= backend.builtInPalettes) {
            const own = backend.customPalettes[index - backend.builtInPalettes];
            if (own)
                return own.colors;
        }
        switch (index) {
        case 1: return ["#2458ff", "#35b6ff", "#ffe9b8", "#ff9a3d", "#ff4a4a"];
        case 2: return [stageItem.accent, themeColors.cyan, themeColors.blue, themeColors.magenta, themeColors.foreground];
        case 3: return ["#b9c6d6", "#d5dee9", "#ecf1f7", "#ffffff", "#ffffff"];
        case 4: return ["#ff3d55", "#ffb52e", "#3dffa0", "#2fa6ff", "#b05bff"];
        case 5: if (cover.colors.length === 5) return cover.colors;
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
            visible: stageItem.showing === second || role !== 0
        }
    }

    // Beside the pictures' opacity, not under it: the words have their own.
    Caption {
        objectName: "songTitle"
        stage: stageItem
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        width: parent.width * 0.94
        wanted: backend.showTitle
        // While editing there has to be something to judge the settings by.
        title: nowPlaying.title !== "" ? nowPlaying.title : backend.editing ? qsTr("No song is playing") : ""
        artist: nowPlaying.artist
        measured: backend.showProgress && nowPlaying.measured
        progress: nowPlaying.progress
    }
    // In the corner, clear of a long title.
    Caption {
        id: clock
        objectName: "clock"
        stage: stageItem
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        width: parent.width * 0.98
        toTheRight: true
        wanted: backend.showClock

        property date now: new Date()
        // Written as Omarchy's own clock does it, in every language.
        title: Qt.formatTime(now, "HH:mm")
        // Once a minute, on the minute, and only while it can be seen.
        readonly property bool ticking: (backend.showClock || backend.showMoon) && stageItem.drawing
        onTickingChanged: tick()
        function tick() {
            now = new Date();
            minute.interval = 60050 - now.getTime() % 60000;
            if (ticking)
                minute.restart();
            else
                minute.stop();
        }
        Timer { id: minute; running: clock.ticking; onTriggered: clock.tick() }
    }
    // Beside the clock, or in its place.
    Picture {
        objectName: "moon"
        stage: stageItem
        source: "moon"
        reveal: backend.moonPhase(clock.now)
        shade: backend.titleShade
        pulse: clock.pulse
        readonly property real disc: clock.textSize * 1.5
        property real aside: backend.showClock ? clock.span - 2 * clock.room + clock.textSize * 0.6 : 0
        Behavior on aside { NumberAnimation { duration: 700; easing.type: Easing.InOutSine } }
        property real shown: backend.showMoon ? 1 : 0
        Behavior on shown { NumberAnimation { duration: 500 } }
        visible: opacity > 0
        opacity: shown * stageItem.presence * backend.titleOpacity
        width: disc / 0.6 // The disc takes that much of it; the rest is its glow.
        height: width
        x: clock.x + clock.width - clock.room - aside - disc / 2 - width / 2
        y: clock.y + (clock.height - height) / 2
    }
}
