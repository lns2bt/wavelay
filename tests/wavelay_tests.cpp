#include <QBuffer>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QDBusVirtualObject>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QtTest>
#include <cmath>
#include <thread>

#include "analyzer.h"
#include "audiotexture.h"
#include "backend.h"
#include "cover.h"
#include "demo.h"
#include "instance.h"
#include "moon.h"
#include "nowplaying.h"
#include "ring.h"
#include "strikes.h"
#include "theme.h"
#include "translator.h"

namespace {

bool write(const QString &path, const QByteArray &contents) {
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

int lines(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll().count('\n') : 0;
}

// The window's item with this objectName. What a Repeater, ListView or Loader
// makes isn't a QObject child of the window, so findChild never finds it; walk
// the items instead. Popups aren't items: find those with findChild.
QQuickItem *item(QQuickItem *from, const QString &name) {
    for (auto *child : from->childItems()) {
        if (child->objectName() == name)
            return child;
        if (auto *found = item(child, name))
            return found;
    }
    return nullptr;
}

// A hyprctl that answers with response.json beside it and counts its calls.
QString fakeHyprctl(const QString &directory) {
    const QString command = directory + "/hyprctl";
    write(command, "#!/bin/bash\necho >> '" + directory.toUtf8() + "/calls'\ncat '" + directory.toUtf8()
                       + "/response.json'\n");
    QFile::setPermissions(command, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    return command;
}

QJsonObject readCatalog(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(file.readAll()).object() : QJsonObject();
}

// Frames of a tone, with its own loudness on each side.
void tone(std::vector<float> *left, std::vector<float> *right, double hz, float leftLoud, float rightLoud, int from = 0) {
    left->resize(Analyzer::Window);
    right->resize(Analyzer::Window);
    for (int i = 0; i < Analyzer::Window; ++i) {
        const float v = std::sin(2 * M_PI * hz * (from + i) / 48000);
        (*left)[i] = v * leftLoud;
        (*right)[i] = v * rightLoud;
    }
}

int strongest(const Analyzer::Spectrum &bands) {
    return std::max_element(bands.begin(), bands.end()) - bands.begin();
}

// The placeholders in a text, sorted: %1 to %99, and the count (%n, %Ln).
QStringList placeholders(const QString &text) {
    static const QRegularExpression placeholder("%L?(?:[1-9][0-9]?|n)");
    QStringList found;
    for (auto it = placeholder.globalMatch(text); it.hasNext();)
        found << it.next().captured();
    found.sort();
    return found;
}

// Every text the sources hand to qsTr() or tr(), and whether a call passes it
// a count. It walks the code a token at a time, so a string never hides a
// comment or the other way round, C++'s adjacent literals join, and QML's
// single quotes count. A text that isn't a literal can't be in a catalog.
QMap<QString, bool> translatables(const QString &folder, QStringList *problems) {
    QMap<QString, bool> found;
    for (const QFileInfo &info : QDir(folder).entryInfoList({"*.qml", "*.js", "*.cpp", "*.h"}, QDir::Files)) {
        QFile file(info.filePath());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QString code = QString::fromUtf8(file.readAll());
        qsizetype i = 0;
        auto literal = [&](QString *text) {
            const QChar quote = code[i++];
            for (; i < code.size() && code[i] != quote; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    const QChar escaped = code[++i];
                    const int digits = escaped == 'u' ? 4 : escaped == 'x' ? 2 : 0;
                    bool hex = false;
                    const ushort unit = code.mid(i + 1, digits).toUShort(&hex, 16);
                    if (digits && hex) {
                        *text += QChar(unit);
                        i += digits;
                    } else {
                        *text += escaped == 'n' ? QChar('\n') : escaped == 't' ? QChar('\t') : escaped;
                    }
                } else {
                    *text += code[i];
                }
            }
            ++i;
        };
        auto skipSpace = [&] {
            while (i < code.size() && code[i].isSpace())
                ++i;
        };
        while (i < code.size()) {
            const QChar c = code[i];
            if (code.mid(i, 2) == "//") {
                i = code.indexOf('\n', i);
                if (i < 0)
                    break;
            } else if (code.mid(i, 2) == "/*") {
                i = code.indexOf("*/", i + 2);
                if (i < 0)
                    break;
                i += 2;
            } else if (c == '"' || c == '\'') {
                QString skipped;
                literal(&skipped);
            } else if (c.isLetter() || c == '_') {
                const qsizetype start = i;
                while (i < code.size() && (code[i].isLetterOrNumber() || code[i] == '_'))
                    ++i;
                const QString word = code.mid(start, i - start);
                skipSpace();
                if ((word != "qsTr" && word != "tr") || i >= code.size() || code[i] != '(')
                    continue;
                ++i;
                skipSpace();
                if (i >= code.size() || (code[i] != '"' && code[i] != '\'')) {
                    *problems << info.fileName() + ": not a literal: " + code.mid(start, 40);
                    continue;
                }
                QString text;
                do {
                    literal(&text);
                    skipSpace();
                } while (i < code.size() && code[i] == '"');
                // The arguments after the text, to the call's closing parenthesis.
                int depth = 0, commas = 0;
                while (i < code.size()) {
                    const QChar d = code[i];
                    if (d == '"' || d == '\'') {
                        QString skipped;
                        literal(&skipped);
                        continue;
                    }
                    if (d == '(' || d == '[' || d == '{')
                        ++depth;
                    else if ((d == ')' || d == ']' || d == '}') && depth-- == 0)
                        break;
                    else if (d == ',' && depth == 0)
                        ++commas;
                    ++i;
                }
                found[text] = found.value(text) || commas >= 2;
            } else {
                ++i;
            }
        }
    }
    return found;
}

// A session bus of its own, so the tests neither see the desktop's players nor
// show up among them.
class PrivateBus {
public:
    PrivateBus() {
        m_daemon.start("dbus-daemon", {"--session", "--nofork", "--print-address"});
        if (m_daemon.waitForStarted() && m_daemon.waitForReadyRead())
            m_address = QString::fromUtf8(m_daemon.readLine()).trimmed();
    }
    ~PrivateBus() {
        for (const QString &name : m_names)
            QDBusConnection::disconnectFromBus(name);
        m_daemon.kill();
        m_daemon.waitForFinished();
    }
    QDBusConnection connect() {
        static int count = 0;
        m_names << "test" + QString::number(++count);
        return QDBusConnection::connectToBus(m_address, m_names.last());
    }

private:
    QProcess m_daemon;
    QString m_address;
    QStringList m_names;
};

class FakePlayer : public QDBusVirtualObject {
public:
    FakePlayer(const QDBusConnection &bus, const QString &name) : m_bus(bus), m_service("org.mpris.MediaPlayer2." + name) {
        m_bus.registerVirtualObject("/org/mpris/MediaPlayer2", this);
        m_bus.registerService(m_service);
    }
    void leave() { m_bus.unregisterService(m_service); }
    void setTimes(double position, double length) {
        m_position = qlonglong(position * 1e6);
        m_length = qlonglong(length * 1e6);
    }
    void seek(double position) {
        m_position = qlonglong(position * 1e6);
        auto signal = QDBusMessage::createSignal("/org/mpris/MediaPlayer2", "org.mpris.MediaPlayer2.Player", "Seeked");
        signal << m_position;
        m_bus.send(signal);
    }
    void play(const QString &title, const QStringList &artists) {
        m_values["Metadata"] = QVariantMap{{"xesam:title", title}, {"xesam:artist", artists}, {"mpris:length", m_length}, {"mpris:artUrl", "file:///" + title}};
        m_values["PlaybackStatus"] = "Playing";
        tell(m_values);
    }
    void setStatus(const QString &status) {
        m_values["PlaybackStatus"] = status;
        tell({{"PlaybackStatus", status}});
    }
    QString introspect(const QString &) const override { return {}; }
    bool handleMessage(const QDBusMessage &message, const QDBusConnection &bus) override {
        if (message.member() == "Get")
            return bus.send(message.createReply(QVariant::fromValue(QDBusVariant(m_position))));
        return message.member() == "GetAll" && bus.send(message.createReply(m_values));
    }

private:
    void tell(const QVariantMap &values) {
        auto signal = QDBusMessage::createSignal("/org/mpris/MediaPlayer2", "org.freedesktop.DBus.Properties", "PropertiesChanged");
        signal << "org.mpris.MediaPlayer2.Player" << values << QStringList();
        m_bus.send(signal);
    }
    QDBusConnection m_bus;
    QString m_service;
    qlonglong m_position = 0, m_length = 0;
    QVariantMap m_values{{"PlaybackStatus", "Stopped"}};
};

} // namespace

class WavelayTests : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        QQuickStyle::setStyle("Material");
        qmlRegisterType<AudioTexture>("Wavelay", 1, 0, "AudioTexture");
        qmlRegisterUncreatableType<Backend>("Wavelay", 1, 0, "Backend", "made in C++");
    }

    void fftFindsATone() {
        const Fft fft(1024);
        std::vector<std::complex<float>> data(1024);
        for (int i = 0; i < 1024; ++i)
            data[i] = std::cos(2 * float(M_PI) * 37 * i / 1024);
        fft.run(data);
        for (int i = 0; i < 1024; ++i)
            QVERIFY(std::abs(std::abs(data[i]) - (i == 37 || i == 1024 - 37 ? 512 : 0)) < .05);
    }

    void analyzerPlacesTones_data() {
        QTest::addColumn<double>("hz");
        for (double hz : {60., 220., 440., 900., 3000., 9000.})
            QTest::addRow("%.0f Hz", hz) << hz;
    }
    void analyzerPlacesTones() {
        QFETCH(double, hz);
        Analyzer analyzer;
        std::vector<float> left, right;
        for (int frame = 0; frame < 40; ++frame) {
            tone(&left, &right, hz, .5f, 0, frame * 800);
            analyzer.update(left.data(), right.data(), 1 / 60.f);
        }
        const float found = Analyzer::bandFrequency(strongest(analyzer.left()));
        QVERIFY2(std::abs(std::log2(found / hz)) < .2, qPrintable(QString::number(found)));
        QVERIFY(analyzer.left()[strongest(analyzer.left())] > .7f);
        // Nothing leaks into the silent channel.
        QVERIFY(analyzer.right()[strongest(analyzer.right())] < .01f);
    }

    void analyzerEvensOutTheVolume() {
        float height[2];
        for (int quiet = 0; quiet < 2; ++quiet) {
            Analyzer analyzer;
            std::vector<float> left, right;
            for (int frame = 0; frame < 120; ++frame) {
                tone(&left, &right, 440, quiet ? .05f : .8f, quiet ? .05f : .8f, frame * 800);
                analyzer.update(left.data(), right.data(), 1 / 60.f);
            }
            height[quiet] = analyzer.mono()[strongest(analyzer.mono())];
        }
        QVERIFY2(std::abs(height[0] - height[1]) < .05f, qPrintable(QString("%1 %2").arg(height[0]).arg(height[1])));
    }

    void analyzerRestsInSilence() {
        Analyzer analyzer;
        std::vector<float> left, right;
        tone(&left, &right, 440, .5f, .5f);
        for (int frame = 0; frame < 30; ++frame)
            analyzer.update(left.data(), right.data(), 1 / 60.f);
        tone(&left, &right, 440, 0, 0);
        for (int frame = 0; frame < 600; ++frame)
            analyzer.update(left.data(), right.data(), 1 / 60.f);
        QVERIFY(analyzer.mono()[strongest(analyzer.mono())] < .001f);
        QVERIFY(analyzer.peaks()[strongest(analyzer.peaks())] < .001f);
        QVERIFY(analyzer.loudness() < -100);
        for (float v : analyzer.waveLeft())
            QVERIFY(std::isfinite(v) && std::abs(v) < .001f);
    }

    void analyzerFeelsTheBeat() {
        Demo demo;
        Analyzer analyzer;
        std::vector<float> left(Analyzer::Window), right(Analyzer::Window);
        int beats = 0;
        for (int frame = 0; frame < 360; ++frame) { // Six seconds, a kick every .6.
            demo.write(800);
            demo.ring().read(demo.ring().written(), Analyzer::Window, left.data(), right.data());
            const float before = analyzer.beat();
            analyzer.update(left.data(), right.data(), 1 / 60.f);
            beats += analyzer.beat() == 1 && before < 1;
        }
        QVERIFY2(beats >= 8 && beats <= 12, qPrintable(QString::number(beats)));
    }

    void ringRemembersAndWrapsAround() {
        Ring ring;
        std::vector<float> chunk(2 * 1000);
        for (int64_t at = 0; at < Ring::Frames + 5000; at += 1000) {
            for (int i = 0; i < 1000; ++i) {
                chunk[i * 2] = float(at + i);
                chunk[i * 2 + 1] = -float(at + i);
            }
            ring.write(chunk.data(), 1000);
        }
        const int64_t end = ring.written();
        float left[4], right[4];
        ring.read(end, 4, left, right);
        QCOMPARE(left[3], float(end - 1));
        QCOMPARE(right[0], -float(end - 4));
        // Past the end, and before what it still holds, is silence.
        ring.read(end + 2, 4, left, right);
        QCOMPARE(left[1], float(end - 1));
        QCOMPARE(left[2], 0.f);
        ring.read(1000, 4, left, right);
        QCOMPARE(left[0], 0.f);
    }

    void playheadMovesEvenlyThroughChunks() {
        Playhead playhead;
        int64_t written = 0, last = 0;
        double due = 0;
        for (int frame = 0; frame < 600; ++frame) {
            due += 800;
            while (written + 2048 <= due) // Every 43 ms, not every frame.
                written += 2048;
            const int64_t at = playhead.advance(1 / 60., written);
            if (frame > 200) {
                QVERIFY2(std::abs(at - last - 800) < 120, qPrintable(QString::number(at - last)));
                QVERIFY(at <= written + 800);
                QVERIFY(at > written - 6000);
            }
            last = at;
        }
        // The player stops: on into silence, and back once it plays again.
        for (int frame = 0; frame < 60; ++frame)
            last = playhead.advance(1 / 60., written);
        QVERIFY(last > written + 4096);
        last = playhead.advance(1 / 60., written + 2048);
        QVERIFY(last <= written + 2048);
    }

    void backendKeepsItsSettings() {
        QTemporaryDir dir;
        const Ring ring;
        {
            Backend backend(&ring, dir.filePath("wavelay.conf"));
            QVERIFY(backend.firstRun());
            backend.setStyle(3);
            backend.setPalette(2);
            backend.setOpacity(.4);
            backend.setDelay(250);
            backend.setRegion(QRectF(.1, .2, .3, .4));
            backend.setScreenName("HDMI-A-2");
        }
        Backend backend(&ring, dir.filePath("wavelay.conf"));
        QVERIFY(!backend.firstRun());
        QCOMPARE(backend.style(), 3);
        QCOMPARE(backend.palette(), 2);
        QCOMPARE(backend.opacity(), .4);
        QCOMPARE(backend.delay(), 250);
        QCOMPARE(backend.region(), QRectF(.1, .2, .3, .4));
        QCOMPARE(backend.screenName(), QString("HDMI-A-2"));
    }

    void backendSurvivesABrokenFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.filePath("wavelay.conf"), "[General]\nstyle=nonsense\nopacity=nan\ndelay=-5\nx=7\nwidth=inf\n"));
        const Ring ring;
        Backend backend(&ring, dir.filePath("wavelay.conf"));
        QCOMPARE(backend.style(), 0);
        QCOMPARE(backend.opacity(), .85);
        QCOMPARE(backend.delay(), 0);
        QVERIFY(QRectF(0, 0, 1.0001, 1.0001).contains(backend.region()));
        QVERIFY(backend.region().width() >= .1);
    }

    void backendKeepsTheRegionOnTheScreen() {
        QTemporaryDir dir;
        const Ring ring;
        Backend backend(&ring, dir.filePath("wavelay.conf"));
        backend.setRegion(QRectF(.9, -.5, .5, 3));
        QCOMPARE(backend.region(), QRectF(.5, 0, .5, 1));
        backend.setRegion(QRectF(.5, .5, 0, 0));
        QCOMPARE(backend.region().size(), QSizeF(.1, .08));
    }

    void backendTakesCommands() {
        QTemporaryDir dir;
        const Ring ring;
        Backend backend(&ring, dir.filePath("wavelay.conf"));
        QString problem;
        QVERIFY(backend.command("style warp", &problem));
        QCOMPARE(backend.style(), 13);
        QVERIFY(backend.command("style next", &problem));
        QCOMPARE(backend.style(), 0);
        QVERIFY(backend.command("style previous", &problem));
        QCOMPARE(backend.style(), 13);
        QVERIFY(backend.command("style 2", &problem));
        QCOMPARE(backend.style(), 1);
        QVERIFY(backend.command("opacity 50", &problem));
        QCOMPARE(backend.opacity(), .5);
        QVERIFY(backend.command("opacity +10", &problem));
        QCOMPARE(backend.opacity(), .6);
        QVERIFY(backend.command("opacity -200", &problem));
        QCOMPARE(backend.opacity(), .05);
        QVERIFY(backend.command("delay 99999", &problem));
        QCOMPARE(backend.delay(), 3000);
        QVERIFY(backend.command("title 30", &problem));
        QCOMPARE(backend.titleOpacity(), .3);
        QVERIFY(backend.command("title off", &problem));
        QVERIFY(!backend.showTitle());
        QVERIFY(!backend.command("title loud", &problem));
        QVERIFY(backend.command("title-size 150", &problem));
        QCOMPARE(backend.titleSize(), 1.5);
        QVERIFY(backend.command("title-size 900", &problem));
        QCOMPARE(backend.titleSize(), 3.);
        QVERIFY(backend.command("title-shade 100", &problem));
        QCOMPARE(backend.titleShade(), 1.);
        QVERIFY(backend.command("pulse off", &problem));
        QVERIFY(!backend.titleColors());
        QVERIFY(!backend.titlePulse()); // Only for those who ask for it.
        QVERIFY(backend.command("beat on", &problem));
        QVERIFY(backend.titlePulse());
        QVERIFY(backend.progressPulse());
        QVERIFY(backend.command("progress-pulse off", &problem));
        QVERIFY(!backend.progressPulse() && backend.showProgress() && backend.titlePulse());
        QVERIFY(backend.command("title-place 50 120", &problem));
        QCOMPARE(backend.titlePlace(), QPointF(.5, 1));
        QVERIFY(backend.command("clock-place 0 25", &problem));
        QCOMPARE(backend.clockPlace(), QPointF(0, .25));
        QVERIFY(!backend.command("clock-place 10", &problem));
        QVERIFY(backend.command("clock", &problem));
        QVERIFY(!backend.showClock());
        QVERIFY(!backend.command("clock noon", &problem));
        QVERIFY(backend.command("progress off", &problem));
        QVERIFY(!backend.showProgress());
        QVERIFY(backend.command("moon off", &problem));
        QVERIFY(!backend.showMoon());
        QVERIFY(backend.command("palette cover", &problem));
        QCOMPARE(backend.palette(), int(Backend::CoverPalette));
        QVERIFY(backend.command("edit", &problem));
        QVERIFY(backend.editing());
        QSignalSpy quit(&backend, &Backend::quitRequested);
        QVERIFY(backend.command("quit", &problem));
        QCOMPARE(quit.count(), 1);
        for (const char *wrong : {"", "style", "style 15", "style 0", "style blob", "opacity", "opacity much", "opacity nan", "dance"}) {
            problem.clear();
            QVERIFY2(!backend.command(wrong, &problem), wrong);
            QVERIFY(!problem.isEmpty());
        }
    }

    void bassSpeedsUpTheFlight() {
        QTemporaryDir dir;
        auto flown = [&](float loud) {
            Ring ring;
            Backend backend(&ring, dir.filePath("wavelay.conf"));
            std::vector<float> tone(800 * 2);
            double last = 0;
            for (int frame = 0; frame < 180; ++frame) {
                for (int i = 0; i < 800; ++i)
                    tone[i * 2] = tone[i * 2 + 1] = loud * std::sin(2 * float(M_PI) * 60 * (frame * 800 + i) / 48000);
                ring.write(tone.data(), 800);
                backend.tick(1 / 60.);
                if (backend.travel() <= last)
                    return -1.; // Never back, never still.
                last = backend.travel();
            }
            return last;
        };
        const double quiet = flown(0), loud = flown(.6f);
        QVERIFY(quiet > 0);
        QVERIFY2(loud > quiet * 2, qPrintable(QStringLiteral("%1 %2").arg(quiet).arg(loud)));
    }

    void newPicturesJoinTheOthers() {
        QTemporaryDir dir;
        const QString path = dir.filePath("wavelay.conf");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("[General]\nautoStyles=aurora, wave\n"); // As 0.3 wrote it.
        file.close();
        const Ring ring;
        {
            Backend backend(&ring, path);
            QCOMPARE(backend.autoStyles(), QList<int>({0, 3, 7, 8, 9, 10, 11, 12, 13}));
            backend.setAutoStyle(8, false);
        }
        Backend again(&ring, path); // Taken out once, it stays out.
        QCOMPARE(again.autoStyles(), QList<int>({0, 3, 7, 9, 10, 11, 12, 13}));
    }

    void strikesFollowTheHits() {
        // Four seconds of a kick every half second, and then a steady tone.
        Analyzer analyzer;
        Strikes strikes;
        std::vector<float> left(Analyzer::Window), right(Analyzer::Window);
        int low = 0, started = 0;
        auto play = [&](int frames, bool kicks) {
            low = started = 0;
            for (int frame = 0; frame < frames; ++frame) {
                const bool loud = kicks && frame % 30 < 6;
                tone(&left, &right, 60, loud ? .8f : .002f, loud ? .8f : .002f, frame * 800);
                analyzer.update(left.data(), right.data(), 1 / 60.f);
                strikes.update(analyzer, true, 1 / 60.f);
                for (const Strikes::Strike &strike : strikes.all()) {
                    if (strike.progress == 0) {
                        ++started;
                        low += strike.tone < .2f;
                    }
                }
            }
        };
        play(240, true);
        QVERIFY2(low >= 6 && low <= 9, qPrintable(QString::number(low)));
        // Without hits only one now and then, and each one ends.
        play(60 * 9, false);
        QVERIFY2(started >= 1 && started <= 5, qPrintable(QString::number(started)));
        // In a silence none.
        for (int frame = 0; frame < 60 * 8; ++frame)
            strikes.update(analyzer, false, 1 / 60.f);
        for (const Strikes::Strike &strike : strikes.all())
            QVERIFY(strike.progress > 1);
    }

    void wordsStartWhereTheyWere() {
        // Settings from 0.3 have no places, so they come from the picture's.
        QTemporaryDir dir;
        const QString path = dir.path() + "/wavelay.conf";
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("[General]\nx=0.1\ny=0.3\nwidth=0.6\nheight=0.5\ntitlePulse=false\n");
        file.close();
        Ring ring;
        {
            Backend backend(&ring, path);
            QCOMPARE(backend.titlePlace().x(), .4);
            QVERIFY(backend.titlePlace().y() > .7 && backend.titlePlace().y() < .8);
            QVERIFY(backend.clockPlace().x() > .6 && backend.clockPlace().x() < .7);
            QVERIFY(backend.titleColors() && !backend.titlePulse());
            backend.setTitlePlace({.2, .3});
            backend.setTitlePlace({qQNaN(), .5});
        }
        Backend again(&ring, path);
        QCOMPARE(again.titlePlace(), QPointF(.2, .3));
    }

    void backendKeepsPalettesOfItsOwn() {
        QTemporaryDir dir;
        const Ring ring;
        const QVariantList colors{QColor("red"), QColor("#123456"), QColor("blue"), QColor("lime"), QColor("white")};
        const int first = Backend::paletteNames().size();
        {
            Backend backend(&ring, dir.filePath("wavelay.conf"));
            QVERIFY(!backend.addPalette("Too few", {QColor("red")}));
            QVERIFY(!backend.addPalette("  ", colors));
            QVERIFY(backend.addPalette("Lagerfeuer, Nacht", colors));
            QCOMPARE(backend.palette(), first); // Making one picks it.
            QVERIFY(backend.addPalette("lagerfeuer, nacht", colors)); // A name is only there once.
            QVERIFY(backend.addPalette("Aurora", colors));
            QCOMPARE(backend.paletteCount(), first + 3);
            QCOMPARE(backend.customPalettes()[1].toMap()["name"].toString(), QString("lagerfeuer, nacht 2"));
            QCOMPARE(backend.customPalettes()[2].toMap()["name"].toString(), QString("Aurora 2"));
            backend.setPaletteColor(0, 2, QColor("#abcdef"));
            backend.setPaletteColor(0, 9, QColor("red"));
            backend.setPaletteColor(7, 0, QColor("red"));
            QVERIFY(backend.renamePalette(1, "Meer"));
            QVERIFY(!backend.renamePalette(1, " "));
            QString problem;
            QVERIFY(backend.command("palette lagerfeuer, nacht", &problem));
            QCOMPARE(backend.palette(), first);
            QVERIFY(backend.command("palette meer", &problem));
            QCOMPARE(backend.palette(), first + 1);
        }
        {
            Backend backend(&ring, dir.filePath("wavelay.conf"));
            QCOMPARE(backend.paletteCount(), first + 3);
            QCOMPARE(backend.palette(), first + 1);
            const QVariantMap kept = backend.customPalettes()[0].toMap();
            QCOMPARE(kept["name"].toString(), QString("Lagerfeuer, Nacht"));
            QCOMPARE(kept["colors"].toList()[2].value<QColor>(), QColor("#abcdef"));
            // Resetting leaves them alone.
            backend.resetSettings();
            QCOMPARE(backend.paletteCount(), first + 3);
            // Removing one before the current keeps the current; removing the current goes to the first.
            backend.setPalette(first + 1);
            backend.removePalette(0);
            QCOMPARE(backend.palette(), first);
            backend.removePalette(0);
            QCOMPARE(backend.palette(), 0);
            QCOMPARE(backend.paletteCount(), first + 1);
        }
        Backend backend(&ring, dir.filePath("wavelay.conf"));
        QCOMPARE(backend.paletteCount(), first + 1);
        QCOMPARE(backend.customPalettes()[0].toMap()["name"].toString(), QString("Aurora 2"));
    }

    void autoModeChangesThePicture() {
        QTemporaryDir dir;
        Ring ring;
        Backend backend(&ring, dir.filePath("wavelay.conf"));
        std::vector<float> tone(800 * 2); // Cheaper than a whole tune.
        for (int i = 0; i < 800; ++i)
            tone[i * 2] = tone[i * 2 + 1] = .3f * std::sin(2 * float(M_PI) * i / 100);
        auto play = [&](double seconds) {
            for (int frame = 0; frame < seconds * 60; ++frame) {
                ring.write(tone.data(), 800);
                backend.tick(1 / 60.);
            }
        };
        backend.setAutoSeconds(1);
        QCOMPARE(backend.autoSeconds(), 5);
        backend.setAutoOnBeat(false);
        play(6);
        QCOMPARE(backend.style(), 0); // Off until it's switched on.
        backend.setAutoMode(true);
        play(4.5);
        QCOMPARE(backend.style(), 0);
        play(1);
        QCOMPARE(backend.style(), 1);
        // A picture picked by hand gets its full time too.
        backend.setStyle(3);
        play(4.5);
        QCOMPARE(backend.style(), 3);
        // Only the chosen ones, and around from the last to the first.
        for (int style = 7; style < backend.styleCount(); ++style)
            backend.setAutoStyle(style, false);
        for (int style : {0, 3, 4, 5})
            backend.setAutoStyle(style, false);
        QCOMPARE(backend.autoStyles(), QList<int>({1, 2, 6}));
        play(1);
        QCOMPARE(backend.style(), 6);
        play(5.1);
        QCOMPARE(backend.style(), 1);
        for (int style : {1, 2, 6})
            backend.setAutoStyle(style, false);
        QCOMPARE(backend.autoStyles(), QList<int>({6})); // The last one stays.
        for (int style = 0; style < 7; ++style)
            backend.setAutoStyle(style, true);

        // Shuffled, each comes up once a round, and the colors change along.
        backend.setAutoShuffle(true);
        backend.setAutoColors(true);
        QSignalSpy changes(&backend, &Backend::styleChanged);
        QSet<int> met;
        for (int i = 0; i < 6; ++i) {
            const int palette = backend.palette();
            play(5.05);
            met << backend.style();
            QVERIFY(backend.palette() != palette);
        }
        QCOMPARE(changes.count(), 6);
        QCOMPARE(met.size(), 6);

        // The cover's colors take their turn, but only when there is a cover.
        auto seen = [&] {
            QSet<int> palettes;
            for (int i = 0; i < backend.paletteCount(); ++i) {
                play(5.05);
                palettes << backend.palette();
            }
            return palettes;
        };
        backend.setAutoShuffle(false);
        QVERIFY(!seen().contains(Backend::CoverPalette));
        backend.setCoverReady(true);
        QCOMPARE(seen().size(), backend.paletteCount());
        changes.clear();

        // Held while a palette is being edited, and still in a silence.
        backend.setProperty("autoHeld", true);
        play(6);
        QCOMPARE(changes.count(), 0);
    }

    void autoModeWaitsForTheBeat() {
        QTemporaryDir dir;
        Demo demo;
        Backend backend(&demo.ring(), dir.filePath("wavelay.conf"));
        backend.setAutoSeconds(5);
        backend.setAutoMode(true);
        bool onBeat = false;
        connect(&backend, &Backend::styleChanged, this, [&] { onBeat = backend.beat() == 1; });
        int frames = 0;
        for (; frames < 60 * 7 && backend.style() == 0; ++frames) {
            demo.write(800);
            backend.tick(1 / 60.);
        }
        QCOMPARE(backend.style(), 1);
        QVERIFY(onBeat);
        QVERIFY(frames >= 60 * 5);
        // The settings come back.
        QString problem;
        QVERIFY(backend.command("auto 45", &problem));
        QCOMPARE(backend.autoSeconds(), 45);
        QVERIFY(backend.command("auto off", &problem));
        QVERIFY(!backend.autoMode());
        QVERIFY(backend.command("auto", &problem));
        QVERIFY(backend.autoMode());
        QVERIFY(!backend.command("auto maybe", &problem));
    }

    void backendFallsAsleepAndWakes() {
        QTemporaryDir dir;
        Demo demo;
        Backend backend(&demo.ring(), dir.filePath("wavelay.conf"));
        QSignalSpy silenced(&backend, &Backend::silenced);
        QVERIFY(!backend.audible());
        for (int frame = 0; frame < 60; ++frame) {
            demo.write(800);
            backend.tick(1 / 60.);
        }
        QVERIFY(backend.audible());
        QCOMPARE(int(backend.historyCount()), 50);
        silenced.clear();
        for (int frame = 0; frame < 120; ++frame)
            backend.tick(1 / 60.);
        QVERIFY(backend.audible()); // A pause between songs isn't the end.
        for (int frame = 0; frame < 120; ++frame)
            backend.tick(1 / 60.);
        QVERIFY(!backend.audible());
        QVERIFY(silenced.count() > 0);
        backend.wake();
        QVERIFY(backend.audible());
    }

    void backendHoldsThePictureBack() {
        QTemporaryDir dir;
        Demo demo;
        Backend backend(&demo.ring(), dir.filePath("wavelay.conf"));
        backend.setDelay(1000);
        for (int frame = 0; frame < 50; ++frame) {
            demo.write(800);
            backend.tick(1 / 60.);
        }
        QVERIFY(backend.level() < .001);
        for (int frame = 0; frame < 50; ++frame) {
            demo.write(800);
            backend.tick(1 / 60.);
        }
        QVERIFY(backend.level() > .05);
    }

    void songComesFromMusicPlayersOnly() {
        for (const char *name : {"spotifast", "spotify", "mpv", "vlc.instance12"})
            QVERIFY2(NowPlaying::isMusicPlayer(QString("org.mpris.MediaPlayer2.") + name), name);
        for (const char *name : {"chromium.instance7", "firefox.instance_1", "brave.instance3", "playerctld"})
            QVERIFY2(!NowPlaying::isMusicPlayer(QString("org.mpris.MediaPlayer2.") + name), name);
        QVERIFY(!NowPlaying::isMusicPlayer("org.example.spotifast"));
    }

    void songFollowsThePlayers() {
        PrivateBus bus;
        FakePlayer browser(bus.connect(), "chromium.instance1"), music(bus.connect(), "spotifast");
        browser.play("ISS live", {"Someone"});
        music.play("First  Song", {"Ann", "Ben", "Ben"}); // Already playing when it's asked.
        NowPlaying now;
        QSignalSpy changes(&now, &NowPlaying::changed);
        now.start(bus.connect());
        QTRY_COMPARE(now.title(), QString("First Song"));
        QCOMPARE(now.artist(), QString("Ann, Ben"));

        // Between two songs the player stops for a moment; that's one change.
        music.setStatus("Stopped");
        QTest::qWait(100);
        music.play("Second <b>Song</b>", {"Cleo"});
        QTRY_COMPARE(now.title(), QString("Second <b>Song</b>"));
        QCOMPARE(now.artist(), QString("Cleo"));
        QCOMPARE(changes.count(), 2);

        // A second player takes over, and gives back when it pauses.
        FakePlayer other(bus.connect(), "mpv");
        other.play("Film music", {});
        QTRY_COMPARE(now.title(), QString("Film music"));
        QCOMPARE(now.artist(), QString());
        other.setStatus("Paused");
        QTRY_COMPARE(now.title(), QString("Second <b>Song</b>"));

        // Never the browser, not even when it's the only one left.
        music.leave();
        QTRY_COMPARE_WITH_TIMEOUT(now.title(), QString(), 4000);
    }

    void songSaysHowFarItIs() {
        PrivateBus bus;
        FakePlayer music(bus.connect(), "spotifast");
        music.setTimes(50, 200);
        music.play("Song", {"Ann"});
        NowPlaying now;
        now.start(bus.connect());
        QTRY_VERIFY(now.measured());
        QCOMPARE(now.art(), QString("file:///Song"));
        // The position is asked for a moment after the song.
        auto near = [&](double progress) {
            now.tick(10);
            return std::abs(now.progress() - progress) < .02;
        };
        QTRY_VERIFY(near(.25));
        music.seek(150);
        QTRY_VERIFY(near(.75));
        music.setTimes(150, 200);
        music.setStatus("Paused");
        QTRY_VERIFY(now.title().isEmpty());
        QVERIFY(!now.measured());

        // It counts on by itself, glides back for the next song, and says
        // nothing about a stream without an end.
        NowPlaying alone;
        alone.setSong("One", "", {}, 10);
        for (int i = 0; i < 90; ++i)
            alone.tick(.1);
        QVERIFY(std::abs(alone.progress() - .9) < .01);
        alone.setSong("Two", "", {}, 100);
        alone.tick(.02);
        QVERIFY(alone.progress() > .5);
        for (int i = 0; i < 40; ++i)
            alone.tick(.05);
        QVERIFY(alone.progress() < .05);
        alone.setSong("Radio", "");
        QVERIFY(!alone.measured());
    }

    void coverGivesItsColors() {
        auto painted = [](const QList<QColor> &stripes) {
            QImage image(300, 300, QImage::Format_RGB32);
            for (int x = 0; x < 300; ++x)
                for (int y = 0; y < 300; ++y)
                    image.setPixelColor(x, y, stripes[x * stripes.size() / 300]);
            return image;
        };
        auto hasHue = [](const QStringList &colors, int hue) {
            return std::any_of(colors.begin(), colors.end(), [&](const QString &name) {
                const int apart = std::abs(QColor(name).hsvHue() - hue);
                return std::min(apart, 360 - apart) < 20;
            });
        };
        const QStringList three = Cover::colorsOf(painted({QColor("#7a1010"), QColor("#0a5a20"), QColor("#101a70")}));
        QCOMPARE(three.size(), 5);
        for (int hue : {0, 135, 234})
            QVERIFY2(hasHue(three, hue), qPrintable(three.join(' ')));
        // Any cover glows, a gloomy one too, and a gray one stays without color.
        for (const QStringList &colors : {three, Cover::colorsOf(painted({QColor("#200404")})), Cover::colorsOf(painted({Qt::black, Qt::gray}))}) {
            QCOMPARE(colors.size(), 5);
            for (const QString &name : colors)
                QVERIFY2(QColor(name).value() > 190, qPrintable(name));
        }
        // And whatever the cover, it's a gradient, never plain white: not from
        // black and white, nor from colors that would mix to it.
        for (const QList<QColor> &stripes : QList<QList<QColor>>{{Qt::black, Qt::gray}, {Qt::white}, {QColor("#d01010"), QColor("#10d0d0")},
                                                                 {QColor("#e0c020"), QColor("#2030e0")}, {QColor("#200404")}}) {
            const QStringList colors = Cover::colorsOf(painted(stripes));
            for (const QString &name : colors)
                QVERIFY2(QColor(name).hsvSaturation() > 70, qPrintable(colors.join(' ')));
            const int apart = std::abs(QColor(colors.first()).hsvHue() - QColor(colors.last()).hsvHue());
            QVERIFY2(std::min(apart, 360 - apart) > 30, qPrintable(colors.join(' ')));
        }
        QCOMPARE(Cover::colorsOf(painted({Qt::black, Qt::gray})), Cover::colorsOf(painted({Qt::black, Qt::gray})));
        QVERIFY(Cover::colorsOf({}).isEmpty());

        // Over the network, as Spotify's come.
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        painted({QColor("#d02020")}).save(&buffer, "PNG");
        bool up = true;
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        connect(&server, &QTcpServer::newConnection, &server, [&] {
            QTcpSocket *socket = server.nextPendingConnection();
            connect(socket, &QTcpSocket::readyRead, socket, [&png, &up, socket] {
                const bool found = up && socket->readAll().startsWith("GET /cover ");
                socket->write(found ? "HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " + QByteArray::number(png.size()) + "\r\n\r\n" + png
                                    : QByteArray("HTTP/1.1 404 Not Found\r\nConnection: close\r\nContent-Length: 0\r\n\r\n"));
                socket->disconnectFromHost();
            });
        });
        const QString address = QString("http://127.0.0.1:%1/").arg(server.serverPort());
        Cover cover;
        cover.setUrl(QUrl(address + "missing"));
        cover.setUrl(QUrl(address + "cover")); // Skipped to the next song.
        QTRY_COMPARE(cover.colors().size(), 5);
        QVERIFY(hasHue(cover.colors(), 0));
        // Skipping on while one is loading doesn't flash other colors, and what
        // can't be loaded now is tried again.
        QSignalSpy changes(&cover, &Cover::changed);
        cover.setUrl(QUrl(address + "missing"));
        up = false;
        cover.setUrl(QUrl(address + "cover"));
        QTest::qWait(300);
        QCOMPARE(changes.count(), 0);
        QCOMPARE(cover.colors().size(), 5);
        painted({QColor("#2040e0")}).save([&] { png.clear(); buffer.seek(0); return &buffer; }(), "PNG");
        up = true;
        QTRY_COMPARE_WITH_TIMEOUT(changes.count(), 1, 6000);
        QVERIFY(!hasHue(cover.colors(), 0));
        cover.setUrl(QUrl("ftp://example.invalid/cover"));
        QVERIFY(cover.colors().isEmpty());
    }

    void moonKeepsItsPhases() {
        auto at = [](int y, int m, int d, int h, int min) { return moonPhase(QDateTime(QDate(y, m, d), QTime(h, min), QTimeZone::UTC)); };
        auto apart = [](double a, double b) { return std::abs(a - b - std::round(a - b)); };
        // Known new moons, a first quarter, and full moons; an hour is 0.0014.
        QVERIFY(apart(at(2000, 1, 6, 18, 14), 0) < .003);
        QVERIFY(apart(at(2000, 1, 14, 13, 34), .25) < .003);
        QVERIFY(apart(at(2000, 1, 21, 4, 40), .5) < .003);
        QVERIFY(apart(at(2024, 4, 8, 18, 21), 0) < .003); // An eclipse of the sun.
        QVERIFY(apart(at(2024, 4, 23, 23, 49), .5) < .003);
    }

    void instanceAnswers() {
        QTemporaryDir dir;
        const QString socket = dir.filePath("wavelay.sock");
        QString problem;
        QCOMPARE(Instance::send("edit", &problem, socket), Instance::NotRunning);
        QStringList heard;
        Instance instance(socket);
        QVERIFY(instance.listen([&](const QString &line, QString *why) {
            heard << line;
            *why = "no such thing";
            return line == "opacity +10";
        }));
        // send() blocks, as it does in the process it's made for.
        auto ask = [&](const QString &line) {
            std::atomic<int> answer{-1};
            std::thread asking([&] { answer = Instance::send(line, &problem, socket); });
            while (answer < 0)
                QTest::qWait(5);
            asking.join();
            return answer.load();
        };
        QCOMPARE(ask("opacity +10"), int(Instance::Done));
        QCOMPARE(ask("dance"), int(Instance::Refused));
        QCOMPARE(problem, QString("no such thing"));
        QCOMPARE(heard, QStringList({"opacity +10", "dance"}));
    }

    void everyStyleHasItsShader() {
        for (const QString &name : Backend::styleNames())
            QVERIFY2(QFile::exists(":/shaders/" + name + ".frag.qsb"), qPrintable(name));
    }

    void themeFallsBack() {
        QTemporaryDir dir;
        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#FFD60A"));
        QCOMPARE(theme.accentForeground(), QColor("black"));
        QVERIFY(!theme.light());
        QCOMPARE(theme.radius(), 0);
    }

    void themeReadsThePalette() {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath("theme"));
        QVERIFY(write(dir.path() + "/theme/colors.toml", "mode = \"light\"\n"
                                                         "theme_type = \"dark\"\n"
                                                         "accent = \"#112233\"\n"
                                                         "bg = #fafafa # paper\n"
                                                         "foreground = '#202020'\n"
                                                         "color1 = \"#aa0000\"\n"));

        Theme theme(dir.path());
        QCOMPARE(theme.accent(), QColor("#112233"));
        QCOMPARE(theme.accentForeground(), QColor("white"));
        QCOMPARE(theme.background(), QColor("#fafafa"));
        QCOMPARE(theme.foreground(), QColor("#202020"));
        QCOMPARE(theme.colors().value("red").value<QColor>(), QColor("#aa0000"));
        QVERIFY(theme.light());
    }

    void themeAsksHyprlandAgainOnlyWhenItReloads() {
        // The fake Hyprland lives outside the theme directory, whose changes
        // the Theme also follows.
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));

        // Once on start, and once more when the event socket connects.
        Theme theme(dir.path(), nullptr, command, events.fullServerName());
        QTRY_VERIFY(events.hasPendingConnections());
        QLocalSocket *hyprland = events.nextPendingConnection();
        QTRY_COMPARE(lines(hypr.filePath("calls")), 2);
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":10}"));
        QTest::qWait(300);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        // Events arrive in pieces; only a whole configreloaded line counts.
        hyprland->write("activewindow>>kitty,~\nconfigrel");
        hyprland->flush();
        QTest::qWait(100);
        QCOMPARE(lines(hypr.filePath("calls")), 2);
        hyprland->write("oaded>>\n");
        QTRY_COMPARE(theme.radius(), 10);
        QCOMPARE(lines(hypr.filePath("calls")), 3);
    }

    void themeReachesHyprlandOnceItListens() {
        QTemporaryDir dir, hypr;
        const QString command = fakeHyprctl(hypr.path());
        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":4}"));
        Theme theme(dir.path(), nullptr, command, hypr.filePath("events.sock"));
        QTRY_COMPARE(theme.radius(), 4);

        QVERIFY(write(hypr.filePath("response.json"), "{\"int\":8}"));
        QLocalServer events;
        QVERIFY(events.listen(hypr.filePath("events.sock")));
        QTRY_VERIFY_WITH_TIMEOUT(events.hasPendingConnections(), 5000);
        QTRY_COMPARE(theme.radius(), 8);
    }

    void translatorFallsBackToEnglish() {
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("en"));
        QVERIFY(translator.translate("Main", "Save").isNull());
    }

    void translatorFollowsTheLanguageFile() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "pt-BR\n"));
        QVERIFY(write(dir.path() + "/pt.json", R"({"Save": "Guardar", "Open": "Abrir"})"));
        QVERIFY(write(dir.path() + "/pt-BR.json", R"({"Save": "Salvar"})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.language(), QString("pt-BR"));
        QCOMPARE(translator.translate("Main", "Save"), QString("Salvar"));
        QCOMPARE(translator.translate("Main", "Open"), QString("Abrir"));
        QVERIFY(translator.translate("Main", "Quit").isNull());
    }

    void translatorSeesAFirstPick() {
        // Before the first pick there is no ~/.config/omarchy to watch.
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/da.json", R"({"Save": "Gem"})"));
        Translator translator(dir.path() + "/omarchy/language", dir.path());
        QVERIFY(QDir(dir.path()).mkpath("omarchy"));
        QVERIFY(write(dir.path() + "/omarchy/language", "da\n"));
        QTRY_COMPARE(translator.translate("Main", "Save"), QString("Gem"));
    }

    void translatorPicksPluralForms() {
        QTemporaryDir dir;
        QVERIFY(write(dir.path() + "/language", "ru\n"));
        QVERIFY(write(dir.path() + "/en.json", R"({"%n clips": {"one": "%n clip", "other": "%n clips"},
                                                   "%n files": {"one": "%n file", "other": "%n files"}})"));
        QVERIFY(write(dir.path() + "/ru.json", R"({"%n clips": {"one": "%n клип", "few": "%n клипа", "many": "%n клипов", "other": "%n клипа"}})"));

        Translator translator(dir.path() + "/language", dir.path());
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 21), QString("%n клип"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 22), QString("%n клипа"));
        QCOMPARE(translator.translate("Main", "%n clips", nullptr, 25), QString("%n клипов"));
        // An untranslated counted string falls back to English, with English rules.
        QCOMPARE(translator.translate("Main", "%n files", nullptr, 21), QString("%n files"));
    }

    void englishCatalogListsEveryString() {
        // en.json is what translators work from: every text the sources
        // translate is in it, as itself or, when counted, as its English
        // plural forms, and nothing else is.
        const QString sources = QFileInfo(QFINDTESTDATA("../src/Main.qml")).absolutePath();
        QStringList problems;
        const QMap<QString, bool> used = translatables(sources, &problems);
        const QJsonObject english = readCatalog(sources + "/i18n/en.json");
        for (auto it = used.begin(); it != used.end(); ++it) {
            const QJsonValue value = english.value(it.key());
            if (value.isUndefined())
                problems << "missing from en.json: " + it.key();
            else if (it.value() && (value.toObject().keys() != QStringList{"one", "other"}
                                    || value.toObject().value("other").toString() != it.key()))
                problems << "counted, so needs its one and other forms: " + it.key();
            else if (!it.value() && value.toString() != it.key())
                problems << "should be itself: " + it.key();
        }
        for (const QString &key : english.keys())
            if (!used.contains(key))
                problems << "in en.json but no source translates it: " + key;
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void catalogsMatchTheEnglishOne() {
        // A catalog may lack a string (it shows in English meanwhile), but what
        // it has translates something in en.json, with the same placeholders,
        // and a counted string has every form its language uses.
        const QString folder = QFileInfo(QFINDTESTDATA("../src/i18n/en.json")).absolutePath();
        const QJsonObject english = readCatalog(folder + "/en.json");
        QStringList problems;
        for (const QFileInfo &file : QDir(folder).entryInfoList({"*.json"}, QDir::Files)) {
            const QString code = file.completeBaseName();
            const QJsonObject catalog = readCatalog(file.filePath());
            if (catalog.isEmpty())
                problems << code + ": not a JSON object, or empty";
            // Some languages reach a form only at a million ("many" in French).
            QSet<QString> categories{"other", Translator::pluralCategory(code, 1000000)};
            for (long long n = 0; n <= 1000; ++n)
                categories << Translator::pluralCategory(code, n);
            for (auto it = catalog.begin(); it != catalog.end(); ++it) {
                const QString where = code + ": " + it.key() + ": ";
                const QJsonValue source = english.value(it.key());
                if (source.isUndefined()) {
                    problems << where + "not in en.json";
                } else if (source.isString()) {
                    if (!it.value().isString() || it.value().toString().isEmpty())
                        problems << where + "needs a translation";
                    else if (placeholders(it.value().toString()) != placeholders(it.key()))
                        problems << where + "has other placeholders than the English";
                } else {
                    const QJsonObject forms = it.value().toObject();
                    const QStringList wanted = placeholders(source.toObject().value("other").toString());
                    for (const QString &category : categories)
                        if (forms.value(category).toString().isEmpty())
                            problems << where + "needs its " + category + " form";
                    // A form other than "other" may say its number in words.
                    for (auto form = forms.begin(); form != forms.end(); ++form) {
                        const QStringList has = placeholders(form.value().toString());
                        QStringList needed = wanted;
                        if (form.key() != "other")
                            needed.removeIf([&](const QString &p) { return p.endsWith('n') && !has.contains(p); });
                        if (has != needed)
                            problems << where + form.key() + " has other placeholders than the English";
                    }
                }
            }
        }
        QVERIFY2(problems.isEmpty(), qPrintable(problems.join('\n')));
    }

    void windowIsEditedByMouseAndKeyboard() {
        // A temp language and theme, so the test never depends on the desktop's.
        QTemporaryDir dir;
        Translator translator(dir.path() + "/language");
        QCoreApplication::installTranslator(&translator);
        Theme theme(dir.path());
        Demo demo;
        demo.start();
        Backend backend(&demo.ring(), dir.filePath("wavelay.conf"));
        backend.wake();

        NowPlaying nowPlaying;
        nowPlaying.setSong("One", "Somebody", {}, 60);
        Cover cover;
        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.rootContext()->setContextProperty("nowPlaying", &nowPlaying);
        engine.rootContext()->setContextProperty("cover", &cover);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        window->resize(1200, 1000);
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window));
        window->requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(window));
        auto *root = window->contentItem();
        auto *panel = item(root, "panel"), *stage = item(root, "stage"), *frame = item(root, "frame");
        QVERIFY(panel && stage && frame);

        // The picture runs on its own, and the keys belong to whatever is below.
        QVERIFY(!panel->isVisible() && !frame->isVisible());
        QTRY_VERIFY(backend.historyCount() > 5);
        QTest::keyClick(window, Qt::Key_3);
        QCOMPARE(backend.style(), 0);

        backend.setEditing(true);
        QTRY_VERIFY(panel->isVisible() && frame->isVisible());
        // Every picture draws; the engine reports a shader that fails.
        for (int i = 6; i >= 0; --i) {
            QTest::keyClick(window, Qt::Key(Qt::Key_1 + i));
            QCOMPARE(backend.style(), i);
            QTRY_COMPARE(stage->property("shownStyle").toInt(), i);
        }
        QTest::keyClick(window, Qt::Key_C);
        QCOMPARE(backend.palette(), 1);
        QTest::keyClick(window, Qt::Key_Minus);
        QCOMPARE(backend.opacity(), .8);

        auto click = [&](const char *name) {
            auto *button = item(root, name);
            QVERIFY(button);
            QTest::mouseClick(window, Qt::LeftButton, {}, button->mapToScene(button->boundingRect().center()).toPoint());
        };
        click("style1");
        QCOMPARE(backend.style(), 1);
        click("palette3");
        QCOMPARE(backend.palette(), 3);

        auto drag = [&](QPointF from, QPointF by) {
            QTest::mousePress(window, Qt::LeftButton, {}, from.toPoint());
            QTest::mouseMove(window, (from + by / 2).toPoint());
            QTest::mouseMove(window, (from + by).toPoint());
            QTest::mouseRelease(window, Qt::LeftButton, {}, (from + by).toPoint());
        };
        backend.setRegion(QRectF(.25, .6, .4, .24)); // 300, 600, 480 by 240
        // The slider changes the opacity, and still follows the keys after.
        auto *slider = item(item(root, "opacity"), "slider");
        QVERIFY(slider);
        drag(slider->mapToScene(slider->boundingRect().center()), {200, 0});
        QCOMPARE(backend.opacity(), 1.);
        QTest::keyClick(window, Qt::Key_Minus);
        QCOMPARE(slider->property("value").toDouble(), 95.);

        // Inside, it moves; at an edge or a corner it resizes, with the
        // opposite side staying put.
        auto shown = [&] { return QRectF(stage->position(), stage->size()).toRect(); };
        drag({500, 720}, {60, 40});
        QCOMPARE(shown(), QRect(360, 640, 480, 240));
        drag({840, 880}, {90, 60});
        QCOMPARE(shown(), QRect(360, 640, 570, 300));
        drag({361, 790}, {-110, 0});
        QCOMPARE(shown(), QRect(250, 640, 680, 300));
        drag({929, 800}, {-2000, 0}); // Not past the smallest size.
        QCOMPARE(shown(), QRect(250, 640, 120, 300));
        drag({300, 700}, {-240, 0}); // Close to the edge, it snaps.
        QCOMPARE(stage->x(), 0.);

        QTest::keyClick(window, Qt::Key_F);
        QCOMPARE(backend.region(), QRectF(0, 0, 1, 1));
        QTest::keyClick(window, Qt::Key_F);
        QCOMPARE(stage->width(), 120.);
        QTest::keyClick(window, Qt::Key_Right, Qt::ShiftModifier);
        QCOMPARE(stage->width(), 132.);

        auto *help = item(root, "help");
        QTest::keyClick(window, '?');
        QVERIFY(help->isVisible());

        // Numbers can be typed. Tab goes to the first field, and while one has
        // the keys, digits and letters don't pick pictures.
        auto type = [&](const char *text) {
            for (const char *c = text; *c; ++c)
                QTest::keyClick(window, *c);
        };
        const int style = backend.style(), palette = backend.palette();
        QTest::keyClick(window, Qt::Key_Tab);
        type("72");
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(backend.opacity(), .72);
        QTest::keyClick(window, Qt::Key_Up);
        QCOMPARE(backend.opacity(), .77);
        QTest::keyClick(window, Qt::Key_Tab); // On to darkening, which leaving takes too.
        type("35");
        QTest::keyClick(window, Qt::Key_Tab);
        QCOMPARE(backend.shade(), .35);
        type("-4");
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(backend.sensitivity(), -4.);
        type("9");
        QTest::keyClick(window, Qt::Key_Escape); // Never mind.
        QCOMPARE(backend.sensitivity(), -4.);
        QVERIFY(backend.editing());
        QCOMPARE(backend.style(), style);
        QCOMPARE(backend.palette(), palette);
        click("region-width");
        type("50,5");
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(backend.region().width(), .505);
        type("999");
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(backend.region().width(), 1.);
        QCOMPARE(item(item(root, "region-width"), "input")->property("text").toString(), QString("100"));
        QTest::keyClick(window, Qt::Key_Escape);

        // The auto mode has its options in the panel once it's on.
        QVERIFY(!item(root, "autoOptions")->isVisible());
        QTest::keyClick(window, Qt::Key_A);
        QVERIFY(backend.autoMode());
        QTRY_VERIFY(item(root, "autoSeconds")->width() > 0 && item(root, "autoOptions")->isVisible());
        QTest::qWait(50);
        click("autoSeconds");
        type("45");
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(backend.autoSeconds(), 45);
        QTest::keyClick(window, Qt::Key_Escape);
        click("autoShuffle");
        QVERIFY(backend.autoShuffle());
        click("rotate2");
        QVERIFY(!backend.autoStyles().contains(2));
        QTest::keyClick(window, Qt::Key_A);

        // A palette of one's own: made, picked by eye, typed in, named, deleted.
        QTest::keyClick(window, Qt::Key_N);
        QCOMPARE(backend.palette(), 5);
        QTRY_VERIFY(item(root, "editor"));
        QTest::qWait(50);
        QVERIFY(!item(root, "styles") && !item(root, "style0")->isVisible());
        auto color = [&](int slot) {
            return backend.customPalettes()[0].toMap()["colors"].toList()[slot].value<QColor>();
        };
        click("slot2");
        click("code");
        type("#3366cc");
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(color(2), QColor("#3366cc"));
        QTRY_COMPARE_WITH_TIMEOUT(stage->property("color2").value<QColor>(), QColor("#3366cc"), 3000);
        type("nope"); // Not a color, so it goes back.
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(color(2), QColor("#3366cc"));
        QTest::keyClick(window, Qt::Key_Escape);
        QVERIFY(item(root, "editor"));
        auto *square = item(root, "square");
        QTest::mouseClick(window, Qt::LeftButton, {}, square->mapToScene({square->width() - 1, 1}).toPoint());
        QVERIFY(color(2).hsvSaturationF() > .97 && color(2).valueF() > .97);
        const qreal before = backend.region().x();
        QTest::keyClick(window, Qt::Key_Left); // The picker's, not the frame's.
        QVERIFY(color(2).hsvSaturationF() < .985);
        QCOMPARE(backend.region().x(), before);
        QTest::mouseClick(window, Qt::LeftButton, {}, item(root, "hue")->mapToScene({10, 1}).toPoint());
        QVERIFY(color(2).red() > 240 && color(2).blue() < 40);
        click("paletteName");
        QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
        type("Lava");
        QTest::keyClick(window, Qt::Key_Return);
        QCOMPARE(backend.customPalettes()[0].toMap()["name"].toString(), QString("Lava"));
        click("editorDone");
        QTRY_VERIFY(!item(root, "editor"));
        QVERIFY(backend.editing());
        QTest::keyClick(window, Qt::Key_E);
        QTRY_VERIFY(item(root, "removePalette"));
        QTest::qWait(50);
        click("removePalette");
        QCOMPARE(backend.paletteCount(), 6); // It asks first.
        click("removePalette");
        QCOMPARE(backend.paletteCount(), 5);
        QCOMPARE(backend.palette(), 0);
        QTRY_VERIFY(!item(root, "editor"));

        // Pictures change over one at a time, however fast they are picked.
        for (int i = 0; i < 9; ++i)
            QTest::keyClick(window, Qt::Key(Qt::Key_1 + i));
        QCOMPARE(backend.style(), 8);
        QTest::keyClick(window, Qt::Key_0);
        QCOMPARE(backend.style(), 9);
        for (int i = 0; i < 4; ++i) {
            QTest::keyClick(window, Qt::Key(Qt::Key_1 + i), Qt::ShiftModifier);
            QCOMPARE(backend.style(), 10 + i);
        }
        auto *first = item(root, "first"), *second = item(root, "second");
        QVERIFY(first->isVisible() && second->isVisible());
        QTRY_VERIFY_WITH_TIMEOUT(!stage->property("changing").toBool(), 4000);
        QVERIFY(first->isVisible() != second->isVisible());
        QCOMPARE((first->isVisible() ? first : second)->property("style").toInt(), 13);

        // The song's name has an opacity of its own, and changes with the song.
        auto *song = item(root, "songTitle"), *one = item(song, "firstTitle"), *two = item(song, "secondTitle");
        QVERIFY(song && one && two);
        QTRY_VERIFY(!song->property("changing").toBool());
        auto reading = [&] { return (one->isVisible() ? one : two)->property("title").toString(); };
        QCOMPARE(reading(), QString("One"));
        backend.setOpacity(.2);
        backend.setTitleOpacity(.4);
        QTRY_COMPARE(song->opacity(), 1.);
        // Larger words, and darkness behind them.
        const double small = one->isVisible() ? one->height() : two->height();
        backend.setTitleSize(2);
        QTRY_VERIFY((one->isVisible() ? one : two)->height() > small + 10);
        backend.setTitleSize(1);
        auto *cloud = item(song, "cloud");
        QVERIFY(cloud && cloud->isVisible() && cloud->width() > one->width());
        backend.setTitleShade(0);
        QTRY_VERIFY(!cloud->isVisible());
        // Colors that pulse, and the strong way on top of them.
        QCOMPARE(song->property("pulse").toDouble(), 1.);
        QCOMPARE(song->property("swell").toDouble(), 0.);
        QTest::keyClick(window, Qt::Key_B);
        QTRY_COMPARE(song->property("swell").toDouble(), 1.);
        QTest::keyClick(window, Qt::Key_B);
        QTest::keyClick(window, Qt::Key_P);
        QVERIFY(!backend.titlePulse() && !backend.titleColors());
        QTRY_COMPARE(song->property("pulse").toDouble(), 0.);
        QTRY_COMPARE(song->property("swell").toDouble(), 0.);
        // The line under the title moves on its own, whatever the words do.
        auto *line = item(song, "progress");
        QVERIFY(line && line->property("pulse").toDouble() == 1);
        QTest::keyClick(window, Qt::Key_Z);
        QTRY_COMPARE(line->property("pulse").toDouble(), 0.);
        QTest::keyClick(window, Qt::Key_B);
        QTRY_COMPARE(song->property("swell").toDouble(), 1.);
        QCOMPARE(line->property("pulse").toDouble(), 0.);
        QTest::keyClick(window, Qt::Key_B);
        QTest::keyClick(window, Qt::Key_Z);
        QVERIFY(backend.progressPulse() && !backend.titlePulse());

        // Song and clock are dragged on their own, and stay where they are
        // whatever the picture does.
        backend.setRegion(QRectF(.04, .52, .92, .44));
        backend.setClockPlace({.9, .1});
        backend.setTitlePlace({.5, .9});
        auto *titleFrame = item(root, "titleFrame"), *clockFrame = item(root, "clockFrame"), *block = item(root, "clockBlock");
        QVERIFY(titleFrame && clockFrame && block && titleFrame->isVisible() && clockFrame->isVisible());
        QTRY_COMPARE(song->width(), song->property("span").toDouble());
        auto middle = [](QQuickItem *of) { return of->mapToScene({of->width() / 2, of->height() / 2}); };
        panel->setZ(-5); // It may be in front of them.
        const QRectF region = backend.region();
        const QPointF clockAt = block->position(), titleAt = song->position();
        drag(middle(titleFrame), {-150, -60});
        QVERIFY(QLineF(song->position(), titleAt + QPointF(-150, -60)).length() < 2);
        QCOMPARE(block->position(), clockAt);
        drag(middle(clockFrame), {-300, 90});
        QVERIFY(QLineF(block->position(), clockAt + QPointF(-300, 90)).length() < 2);
        QCOMPARE(backend.region(), region);
        // Into the corner and beyond, it stops at the edge of the screen.
        drag(middle(clockFrame), {-3000, -3000});
        QCOMPARE(backend.clockPlace(), QPointF(0, 0));
        const QPointF kept = song->position();
        backend.setRegion(QRectF(.2, .1, .5, .3));
        QCOMPARE(song->position(), kept);
        QCOMPARE(block->position(), QPointF(0, 0));
        panel->setZ(0);

        // Typed in, and the panel itself can be dragged aside.
        QVERIFY(item(root, "titlePlace-x"));
        QMetaObject::invokeMethod(item(root, "titlePlace-x"), "committed", Q_ARG(double, 25.));
        QCOMPARE(backend.titlePlace().x(), .25);
        const QPointF panelAt = panel->position();
        drag(panel->mapToScene({6, 6}), {40, 0});
        QVERIFY(std::abs(panel->x() - panelAt.x() - 40) < 2);

        // A line for how far the song is, as long as somebody knows.
        QVERIFY(line && line->isVisible());
        nowPlaying.setSong("Radio", "Everybody");
        QTRY_VERIFY(!line->isVisible());
        nowPlaying.setSong("Four", "Everybody", {}, 60);
        QTRY_VERIFY(line->isVisible());
        QTRY_VERIFY(line->property("reveal").toDouble() > 0);
        QTest::keyClick(window, Qt::Key_L);
        QVERIFY(!backend.showProgress());
        QTRY_VERIFY(!line->isVisible());

        // The cover's colors come and go with the cover.
        backend.setPalette(Backend::CoverPalette);
        QImage red(8, 8, QImage::Format_RGB32);
        red.fill(QColor("#c01010"));
        cover.setImage(red);
        QTRY_COMPARE_WITH_TIMEOUT(stage->property("color2").value<QColor>(), QColor(cover.colors()[2]), 3000);
        cover.setImage({});
        QTRY_COMPARE_WITH_TIMEOUT(stage->property("color2").value<QColor>(), QColor("#2fa6ff"), 3000);

        // The moon moves into the corner when the clock leaves it.
        auto *moon = item(root, "moon");
        QVERIFY(moon && moon->isVisible());
        backend.setClockPlace({1, 0});
        const double beside = moon->mapToScene({}).x();

        // The time stands in the corner.
        auto *clock = item(root, "clock");
        QVERIFY(clock && clock->isVisible());
        QVERIFY(clock->property("title").toString().contains(':'));
        QTest::keyClick(window, Qt::Key_K);
        QVERIFY(!backend.showClock());
        QTRY_VERIFY(!clock->isVisible());
        QTRY_VERIFY(moon->mapToScene({}).x() > beside + 20);
        QTest::keyClick(window, Qt::Key_O);
        QTRY_VERIFY(!moon->isVisible());

        nowPlaying.setSong("Two", "");
        QTRY_VERIFY(one->isVisible() && two->isVisible());
        nowPlaying.setSong("Three", "Everybody"); // In the middle of the change.
        QTRY_VERIFY_WITH_TIMEOUT(one->isVisible() != two->isVisible(), 6000);
        QCOMPARE(reading(), QString("Three"));
        QTest::keyClick(window, Qt::Key_T);
        QVERIFY(!backend.showTitle());
        QTRY_VERIFY(!song->isVisible());
        QTest::keyClick(window, Qt::Key_T);
        QTRY_VERIFY(song->isVisible());

        QSignalSpy quit(&backend, &Backend::quitRequested);
        QTest::keyClick(window, Qt::Key_Q);
        QCOMPARE(quit.count(), 1);
        QTest::keyClick(window, Qt::Key_Escape);
        QVERIFY(!backend.editing());
        QTRY_VERIFY(!panel->isVisible());

        QVERIFY2(warnings.isEmpty(), qPrintable(warnings.join('\n')));
        QCoreApplication::removeTranslator(&translator);
    }
};

QTEST_MAIN(WavelayTests)
#include "wavelay_tests.moc"
