// wavelay — live sound, drawn as light over whatever is on the screen.

#include <QGuiApplication>
#include <QIcon>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>
#include <cstdio>

#include "audiotexture.h"
#include "backend.h"
#include "capture.h"
#include "cover.h"
#include "demo.h"
#include "instance.h"
#include "nowplaying.h"
#include "overlay.h"
#include "theme.h"
#include "translator.h"

namespace {

const char Usage[] =
    R"(Usage: wavelay [command]

Draws the sound that is playing as light over the screen, fullscreen windows included.
Started again, it switches the running overlay to edit mode and back.

Commands for a running overlay:
  edit              switch edit mode on or off (starts wavelay if it isn't running)
  style <name>      aurora, bars, line, wave, spectrogram, horizon, orbit, eclipse,
                    galaxy, meteors, blackhole, saturn, nebula, warp, next, previous
  palette <name>    aurora, sunrise, theme, rainbow, cover, next, previous, or your own
  auto <n>          change the picture every n seconds; also: on, off
  opacity <n>       in percent: 70, +10, -10
  title <n>         show the song's title at this opacity in percent; also: on, off
  title-size <n>    the size of title and clock in percent, 100 being the usual
  title-shade <n>   how dark it is behind title and clock, in percent
  title-place <x> <y>  where the title stands on the screen, in percent
  clock-place <x> <y>  the same for clock and moon
  pulse <on|off>    let the colors of title and clock pulse with the music
  beat <on|off>     let them swell and glow on the beat as well
  progress <on|off> show how far the song is
  progress-pulse <on|off>  let that line move with the music
  clock <on|off>    show the time
  moon <on|off>     show the moon and its phase
  shade <n>         how much to darken the video behind, in percent
  delay <n>         hold the picture back by milliseconds, for slow speakers
  screen            move to the next screen
  quit              close the overlay

Options:
  --demo            draw a made-up tune instead of listening, for trying it in silence
  --help, --version
)";

int fail(const QString &problem) {
    fprintf(stderr, "wavelay: %s\n", qPrintable(problem));
    return 1;
}

} // namespace

int main(int argc, char *argv[]) {
    QStringList words;
    for (int i = 1; i < argc; ++i)
        words << QString::fromLocal8Bit(argv[i]);
    if (words.contains("--help") || words.contains("-h")) {
        fputs(Usage, stdout);
        return 0;
    }
    if (words.contains("--version")) {
        puts("wavelay " WAVELAY_VERSION);
        return 0;
    }
    const bool demo = words.removeAll("--demo") > 0;
    if (!words.isEmpty() && words.first().startsWith('-'))
        return fail("unknown option " + words.first() + "; see wavelay --help");

    // `omarchy agent look app` draws the app offscreen, beside a running one.
    const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT");
    if (shot.isEmpty()) {
        // Before QGuiApplication, so steering a running overlay needs no display of its own.
        QString problem;
        const QString line = words.isEmpty() ? "edit" : words.join(' ');
        switch (Instance::send(line, &problem)) {
        case Instance::Done:
            return 0;
        case Instance::Refused:
            return fail(problem);
        case Instance::NotRunning:
            if (line != "edit")
                return fail("not running; start it with: wavelay");
        }
    }

    QGuiApplication app(argc, argv);
    app.setApplicationName("wavelay");
    app.setApplicationVersion(WAVELAY_VERSION);
    app.setQuitOnLastWindowClosed(false); // It hides for a moment to change screens.
    if (shot.isEmpty() && !QGuiApplication::platformName().startsWith("wayland"))
        return fail("needs a Wayland desktop with layer-shell, such as Hyprland");

    // Matches the window to wavelay.desktop, so the compositor (Wayland app_id)
    // and the launcher pick up the installed icon. The compiled-in copy covers
    // a run from build/, and needs qt6-svg's icon engine.
    app.setDesktopFileName("wavelay");
    app.setWindowIcon(QIcon::fromTheme("wavelay", QIcon(":/wavelay.svg")));

    QQuickStyle::setStyle("Material");
    qmlRegisterType<AudioTexture>("Wavelay", 1, 0, "AudioTexture");
    qmlRegisterUncreatableType<Backend>("Wavelay", 1, 0, "Backend", "made in C++");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
    Capture capture;
    Demo tune;
    NowPlaying nowPlaying;
    Cover cover;
    Backend backend(demo ? &tune.ring() : &capture.ring());
    QObject::connect(&cover, &Cover::changed, &backend, [&] { backend.setCoverReady(!cover.colors().isEmpty()); });
    QObject::connect(&backend, &Backend::quitRequested, &app, &QCoreApplication::quit);
    if (demo) {
        tune.start();
        // Made-up songs too: a screenshot shouldn't tell what its maker listens to.
        auto play = [&nowPlaying, &cover](int song) {
            static const char *const songs[] = {"Polar Night", "Sunrise over the Pacific", "Ninety Minutes Around"};
            static const QColor covers[][3] = {{"#0b3a5e", "#17b890", "#5a2a9c"}, {"#ff7b2e", "#c2185b", "#ffd166"}, {"#123c9c", "#e8e4d8", "#e0452b"}};
            nowPlaying.setSong(songs[song % 3], "The Demo Tapes", {}, 14);
            QImage image(3, 1, QImage::Format_RGB32);
            for (int x = 0; x < 3; ++x)
                image.setPixelColor(x, 0, covers[song % 3][x]);
            cover.setImage(image);
        };
        play(0);
        auto *next = new QTimer(&app);
        QObject::connect(next, &QTimer::timeout, &nowPlaying, [play, song = 0]() mutable { play(++song); });
        next->start(9000);
        backend.wake();
    } else {
        QObject::connect(&capture, &Capture::failed, &backend, &Backend::setError);
        QObject::connect(&capture, &Capture::running, &backend, [&backend] { backend.setError({}); });
        QObject::connect(&capture, &Capture::soundStarted, &backend, &Backend::wake);
        QObject::connect(&backend, &Backend::silenced, &capture, &Capture::listenForSound);
        capture.listenForSound();
        capture.start();
        // Fetched only while its colors are used, may come up by themselves, or can
        // be seen to choose them, and kept through a pause.
        auto follow = [&] {
            const bool wanted = backend.palette() == Backend::CoverPalette || backend.editing()
                                || (backend.autoMode() && backend.autoColors());
            if (wanted && !nowPlaying.title().isEmpty())
                cover.setUrl(QUrl(nowPlaying.art()));
        };
        QObject::connect(&nowPlaying, &NowPlaying::changed, &cover, follow);
        QObject::connect(&backend, &Backend::paletteChanged, &cover, follow);
        QObject::connect(&backend, &Backend::editingChanged, &cover, follow);
        QObject::connect(&backend, &Backend::autoChanged, &cover, follow);
        nowPlaying.start(QDBusConnection::sessionBus());
    }
    // The first start opens ready to be placed, later ones just play.
    if (backend.firstRun() || !words.isEmpty())
        backend.setEditing(true);

    // The overlay is mostly transparent, which the surface has to allow for.
    QQuickWindow::setDefaultAlphaBuffer(true);
    // What AudioTexture uploads with, whatever the environment prefers.
    if (QQuickWindow::graphicsApi() != QSGRendererInterface::Software)
        QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("backend", &backend);
    engine.rootContext()->setContextProperty("nowPlaying", &nowPlaying);
    engine.rootContext()->setContextProperty("cover", &cover);
    engine.load(QUrl("qrc:/Main.qml"));
    auto *window = engine.rootObjects().isEmpty() ? nullptr
                                                  : qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
    if (!window)
        return 1;

    // Runs the app offscreen: size the window to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through its Shortcuts, save it once
    // it has settled, and quit.
    if (!shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        window->show();
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [window, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : window->findChildren<QObject *>()) {
                    if (shortcut->inherits("QQuickShortcut")
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [window, shot] {
            window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
        return app.exec();
    }

    Instance instance;
    if (!instance.listen([&backend](const QString &line, QString *problem) { return backend.command(line, problem); }))
        fprintf(stderr, "wavelay: can't listen on %s, so `wavelay edit` won't reach this one\n",
                qPrintable(Instance::defaultSocket()));
    Overlay overlay(window, &backend);
    overlay.show();
    return app.exec();
}
