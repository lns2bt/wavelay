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
#include "demo.h"
#include "instance.h"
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
  style <name>      aurora, bars, line, wave, spectrogram, horizon, orbit, next, previous
  palette <name>    aurora, sunrise, theme, white, rainbow, next, previous, or your own
  auto <n>          change the picture every n seconds; also: on, off
  opacity <n>       in percent: 70, +10, -10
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
    Backend backend(demo ? &tune.ring() : &capture.ring());
    QObject::connect(&backend, &Backend::quitRequested, &app, &QCoreApplication::quit);
    if (demo) {
        tune.start();
        backend.wake();
    } else {
        QObject::connect(&capture, &Capture::failed, &backend, &Backend::setError);
        QObject::connect(&capture, &Capture::running, &backend, [&backend] { backend.setError({}); });
        QObject::connect(&capture, &Capture::soundStarted, &backend, &Backend::wake);
        QObject::connect(&backend, &Backend::silenced, &capture, &Capture::listenForSound);
        capture.listenForSound();
        capture.start();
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
