import QtQuick

// One shader over the whole region, fed by the backend.
ShaderEffect {
    id: picture

    required property var stage
    property string source
    property int style: 0
    // The aurora is soft all over, so half the resolution draws the same
    // picture for a quarter of the work.
    property bool soft: false
    // How much there is to compute for every pixel; the more, the fewer it gets.
    property real effort: 1
    // An old laptop's GPU has a video to show as well. Beyond this many pixels
    // the picture is drawn a little smaller and scaled up, and during a change,
    // when two pictures share the work and nothing stands still, a bit more so.
    readonly property real budget: (stage.changing ? 0.75e6 : 1.2e6) / effort
    readonly property real wanted: Math.max(1, width * height * Screen.devicePixelRatio * Screen.devicePixelRatio)
    readonly property real detail: Math.min(soft ? 0.5 : 1, Math.sqrt(budget / wanted))

    layer.enabled: detail < 1
    layer.smooth: true
    layer.textureSize: Qt.size(Math.max(1, Math.ceil(width * dpr)), Math.max(1, Math.ceil(height * dpr)))

    property real time: backend.time
    property real bass: backend.bass
    property real mid: backend.mid
    property real treble: backend.treble
    property real level: backend.level
    property real beat: backend.beat
    property real head: backend.historyHead
    property real shade: backend.shade
    property real dpr: Screen.devicePixelRatio * detail
    property size size: Qt.size(Math.max(1, width), Math.max(1, height))
    // The upper part of the opacity makes the shapes solid; see Stage.fade.
    property real solid: Math.max(0, Math.min(1, (backend.opacity - 0.4) / 0.6))
    property real role: 0
    property real reveal: stage.reveal
    property real kind: stage.transitionKind
    property real seed: stage.transitionSeed
    property real pulse: 0
    property real swell: 0
    property real travel: backend.travel
    property color color0: stage.color0
    property color color1: stage.color1
    property color color2: stage.color2
    property color color3: stage.color3
    property color color4: stage.color4
    property var live: stage.liveTexture
    property var history: stage.historyTexture

    fragmentShader: "qrc:/shaders/" + source + ".frag.qsb"
}
