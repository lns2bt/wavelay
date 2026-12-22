import QtQuick

// The words over the picture: the song in one block, the moon and the time in
// another. Each has a place of its own on the screen, whatever the picture does.
// A place runs from 0, flush with the left or the top, to 1, flush with the
// other side, so a longer title or larger letters never leave the screen.
Item {
    id: words

    required property var stage
    readonly property alias song: song
    readonly property alias clockBlock: clockBlock
    readonly property real textSize: Math.max(13, height * 0.028) * backend.titleSize

    visible: stage.drawing

    Caption {
        id: song
        objectName: "songTitle"
        stage: words.stage
        textSize: words.textSize
        most: words.width * 0.94
        x: backend.titlePlace.x * (words.width - width)
        y: backend.titlePlace.y * (words.height - height)
        lean: backend.titlePlace.x < 0.12 ? 0 : backend.titlePlace.x > 0.88 ? 1 : 0.5
        wanted: backend.showTitle
        // While editing there has to be something to judge the settings by.
        title: nowPlaying.title !== "" ? nowPlaying.title : backend.editing ? qsTr("No song is playing") : ""
        artist: nowPlaying.artist
        measured: backend.showProgress && nowPlaying.measured
        progress: nowPlaying.progress
    }

    Item {
        id: clockBlock
        objectName: "clockBlock"
        // Either of the two can be missing, and the block closes up over it.
        width: 2 * clock.room + moon.disc * moon.shown + (clock.width - 2 * clock.room) * clock.shown
               + words.textSize * 0.6 * moon.shown * clock.shown
        height: Math.max(clock.height, moon.disc + 2 * clock.room)
        x: backend.clockPlace.x * (words.width - width)
        y: backend.clockPlace.y * (words.height - height)

        Caption {
            id: clock
            objectName: "clock"
            stage: words.stage
            textSize: words.textSize
            most: words.width
            x: clockBlock.width - width
            anchors.verticalCenter: parent.verticalCenter
            wanted: backend.showClock

            property date now: new Date()
            // Written as Omarchy's own clock does it, in every language.
            title: Qt.formatTime(now, "HH:mm")
            // Once a minute, on the minute, and only while it can be seen.
            readonly property bool ticking: (backend.showClock || backend.showMoon) && words.stage.drawing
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
        Picture {
            id: moon
            objectName: "moon"
            stage: words.stage
            source: "moon"
            reveal: backend.moonPhase(clock.now)
            shade: backend.titleShade
            pulse: clock.swell
            readonly property real disc: words.textSize * 1.5
            property real shown: backend.showMoon ? 1 : 0
            Behavior on shown { NumberAnimation { duration: 500 } }
            visible: opacity > 0
            opacity: shown * words.stage.presence * backend.titleOpacity
            width: disc / 0.6 // The disc takes that much of it; the rest is its glow.
            height: width
            x: clock.room + (disc - width) / 2
            anchors.verticalCenter: parent.verticalCenter
        }
    }
}
