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
#include <QTemporaryDir>
#include <QtTest>
#include <cmath>
#include <thread>

#include "analyzer.h"
#include "audiotexture.h"
#include "backend.h"
#include "demo.h"
#include "instance.h"
#include "ring.h"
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
        QVERIFY(backend.command("style orbit", &problem));
        QCOMPARE(backend.style(), 6);
        QVERIFY(backend.command("style next", &problem));
        QCOMPARE(backend.style(), 0);
        QVERIFY(backend.command("style previous", &problem));
        QCOMPARE(backend.style(), 6);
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
        QVERIFY(backend.command("edit", &problem));
        QVERIFY(backend.editing());
        QSignalSpy quit(&backend, &Backend::quitRequested);
        QVERIFY(backend.command("quit", &problem));
        QCOMPARE(quit.count(), 1);
        for (const char *wrong : {"", "style", "style 8", "style 0", "style blob", "opacity", "opacity much", "opacity nan", "dance"}) {
            problem.clear();
            QVERIFY2(!backend.command(wrong, &problem), wrong);
            QVERIFY(!problem.isEmpty());
        }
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

        QQmlApplicationEngine engine;
        QStringList warnings;
        connect(&engine, &QQmlEngine::warnings, this, [&](const QList<QQmlError> &errors) {
            for (const auto &error : errors)
                warnings << error.toString();
        });
        engine.rootContext()->setContextProperty("translator", &translator);
        engine.rootContext()->setContextProperty("theme", &theme);
        engine.rootContext()->setContextProperty("backend", &backend);
        engine.load(QUrl("qrc:/Main.qml"));
        QVERIFY(!engine.rootObjects().isEmpty());
        auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
        QVERIFY(window);
        window->resize(1200, 800);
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
        backend.setRegion(QRectF(.25, .5, .4, .3)); // 300, 400, 480 by 240
        // The slider changes the opacity, and still follows the keys after.
        auto *slider = item(item(root, "opacity"), "slider");
        QVERIFY(slider);
        drag(slider->mapToScene(slider->boundingRect().center()), {200, 0});
        QCOMPARE(backend.opacity(), 1.);
        QTest::keyClick(window, Qt::Key_Minus);
        QCOMPARE(slider->property("value").toDouble(), .95);

        // Inside, it moves; at an edge or a corner it resizes, with the
        // opposite side staying put.
        drag({500, 520}, {60, 40});
        QCOMPARE(QRectF(stage->position(), stage->size()).toRect(), QRect(360, 440, 480, 240));
        drag({840, 680}, {90, 60});
        QCOMPARE(QRectF(stage->position(), stage->size()).toRect(), QRect(360, 440, 570, 300));
        drag({361, 590}, {-110, 0});
        QCOMPARE(QRectF(stage->position(), stage->size()).toRect(), QRect(250, 440, 680, 300));
        drag({929, 600}, {-2000, 0}); // Not past the smallest size.
        QCOMPARE(QRectF(stage->position(), stage->size()).toRect(), QRect(250, 440, 120, 300));
        drag({300, 500}, {-240, 0}); // Close to the edge, it snaps.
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
