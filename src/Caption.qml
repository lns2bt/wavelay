import QtQuick

// A few words over the picture: the song that's playing, or the time. When they
// change, the old ones scatter into sparks and the new ones gather out of them.
Item {
    id: caption

    required property var stage
    required property string title
    property string artist: ""
    property bool wanted: true
    property real most: 1000 // As wide as it may get.
    property real lean: 0.5  // Which side the words keep to: 0 left, 1 right.
    Behavior on lean { NumberAnimation { duration: 400; easing.type: Easing.InOutSine } }
    // Under the words, how far the song is, from 0 to 1.
    property bool measured: false
    property real progress: 0
    required property real textSize
    readonly property int room: 28 // Around the letters, for shadow and sparks.

    // Room for the line under the words, and how long it is under short ones.
    property real foot: measured ? textSize * 0.6 : 0
    Behavior on foot { NumberAnimation { duration: 700; easing.type: Easing.InOutSine } }
    readonly property real leastWidth: measured ? Math.min(most, textSize * 9 + 2 * room) : 0
    // From one title to the next it stretches or shrinks.
    property real span: Math.max(showing.width, leastWidth)
    Behavior on span { NumberAnimation { duration: 1500; easing.type: Easing.InOutSine } }

    width: span
    height: showing.height + foot
    visible: opacity > 0
    opacity: stage.presence * shown
    property real shown: wanted ? 1 : 0
    Behavior on shown { NumberAnimation { duration: 500 } }
    // The words take part in the music with their colors, or with their size and
    // glow as well, or stand still.
    property real pulse: backend.titleColors || backend.titlePulse ? 1 : 0
    property real swell: backend.titlePulse ? 1 : 0
    Behavior on pulse { NumberAnimation { duration: 700 } }
    Behavior on swell { NumberAnimation { duration: 700 } }

    property bool swapped: false
    readonly property Card showing: swapped ? second : first
    readonly property bool changing: change.running

    function show() {
        if (showing.title === title && showing.artist === artist)
            return;
        change.stop();
        settle();
        const going = showing, coming = swapped ? first : second;
        coming.title = title;
        coming.artist = artist;
        going.role = -1;
        coming.role = 1;
        going.progress = 0;
        coming.progress = 0;
        going.seed = Math.random() * 40;
        coming.seed = Math.random() * 40;
        swapped = !swapped;
        leave.target = going;
        arrive.target = coming;
        change.start();
    }
    function settle() {
        first.role = 0;
        second.role = 0;
    }
    onTitleChanged: later.start()
    onArtistChanged: later.start()
    Component.onCompleted: show()
    // Title and artist change one after the other, and are shown together.
    Timer { id: later; interval: 0; onTriggered: caption.show() }

    SequentialAnimation {
        id: change
        ParallelAnimation {
            NumberAnimation { id: leave; property: "progress"; from: 0; to: 1; duration: 1300; easing.type: Easing.InOutSine }
            SequentialAnimation {
                PauseAnimation { duration: 450 }
                NumberAnimation { id: arrive; property: "progress"; from: 0; to: 1; duration: 1900; easing.type: Easing.InOutSine }
            }
        }
        ScriptAction { script: caption.settle() }
    }

    // One cloud of darkness for both, growing and shrinking from one to the
    // next, so it doesn't flicker while the words change. It has the full say
    // over how dark it gets, however faint the words are.
    Picture {
        id: cloud
        objectName: "cloud"
        readonly property real margin: caption.textSize * 1.9
        property real there: caption.title !== "" ? 1 : 0
        Behavior on there { NumberAnimation { duration: 1200 } }

        stage: caption.stage
        source: "cloud"
        shade: backend.titleShade
        visible: opacity > 0 && backend.titleShade > 0
        opacity: there
        width: caption.span + 2 * margin
        height: caption.showing.height + caption.foot + 2 * margin
        x: -margin
        y: -margin
    }

    Picture {
        objectName: "progress"
        stage: caption.stage
        source: "progress"
        reveal: caption.progress
        // On its own, as a line can move where letters had better keep still.
        pulse: backend.progressPulse ? 1 : 0
        Behavior on pulse { NumberAnimation { duration: 700 } }
        readonly property real unit: Math.max(0.8, caption.textSize / 24)
        property real there: caption.measured && caption.title !== "" ? 1 : 0
        Behavior on there { NumberAnimation { duration: 900 } }
        visible: opacity > 0
        opacity: there * backend.titleOpacity
        width: caption.span - 2 * caption.room + height
        height: 26 * unit
        x: (caption.width - width) / 2
        y: caption.height - caption.room - height / 2
    }

    component Card: Item {
        id: card
        property string title
        property string artist
        property real role: 0
        property real progress: 1
        property real seed: 0

        x: caption.lean * (caption.width - width)
        anchors.bottom: parent.bottom
        anchors.bottomMargin: caption.foot
        width: words.width
        height: words.height
        visible: title !== "" && (caption.showing === card || role !== 0)

        Item {
            id: words
            readonly property real most: Math.max(1, caption.most - 2 * caption.room)
            width: Math.ceil(Math.max(titleText.width, artistText.width)) + 2 * caption.room
            height: Math.ceil(titleText.height + (card.artist !== "" ? artistText.height + 2 : 0)) + 2 * caption.room
            // A song's name is anything at all, so never markup.
            Text {
                id: titleText
                anchors.horizontalCenter: parent.horizontalCenter
                y: caption.room
                width: Math.min(implicitWidth, words.most)
                text: card.title
                textFormat: Text.PlainText
                elide: Text.ElideRight
                maximumLineCount: 1
                color: "white"
                font.pixelSize: Math.round(caption.textSize)
                font.letterSpacing: caption.textSize * 0.03
                font.weight: Font.Medium
            }
            Text {
                id: artistText
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: titleText.bottom
                anchors.topMargin: 2
                width: Math.min(implicitWidth, words.most)
                text: card.artist
                textFormat: Text.PlainText
                elide: Text.ElideRight
                maximumLineCount: 1
                color: "white"
                opacity: 0.85
                font.pixelSize: Math.round(caption.textSize * 0.68)
                font.letterSpacing: caption.textSize * 0.04
            }
        }
        ShaderEffectSource {
            id: wordsTexture
            sourceItem: words
            hideSource: true
            visible: false
        }
        Picture {
            anchors.fill: parent
            stage: caption.stage
            source: "title"
            opacity: backend.titleOpacity
            role: card.role
            reveal: card.progress
            kind: 0
            seed: card.seed
            pulse: caption.pulse
            swell: caption.swell
            property var words: wordsTexture
        }
    }
    Card { id: first; objectName: "firstTitle" }
    Card { id: second; objectName: "secondTitle" }
}
