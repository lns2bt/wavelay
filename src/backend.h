#pragma once

#include <QColor>
#include <QObject>
#include <QRectF>
#include <QSettings>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <qfloat16.h>
#include <vector>

#include "analyzer.h"
#include "ring.h"

// What the overlay shows and how: the user's settings, kept between runs, and
// the sound analyzed once per frame.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(int style READ style WRITE setStyle NOTIFY styleChanged)
    Q_PROPERTY(int palette READ palette WRITE setPalette NOTIFY paletteChanged)
    Q_PROPERTY(qreal opacity READ opacity WRITE setOpacity NOTIFY opacityChanged)
    Q_PROPERTY(qreal shade READ shade WRITE setShade NOTIFY shadeChanged)
    Q_PROPERTY(qreal sensitivity READ sensitivity WRITE setSensitivity NOTIFY sensitivityChanged)
    Q_PROPERTY(qreal smoothness READ smoothness WRITE setSmoothness NOTIFY smoothnessChanged)
    Q_PROPERTY(int delay READ delay WRITE setDelay NOTIFY delayChanged)
    Q_PROPERTY(QRectF region READ region WRITE setRegion NOTIFY regionChanged)
    Q_PROPERTY(QString screenName READ screenName WRITE setScreenName NOTIFY screenNameChanged)
    Q_PROPERTY(bool editing READ editing WRITE setEditing NOTIFY editingChanged)
    Q_PROPERTY(bool audible READ audible NOTIFY audibleChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)
    Q_PROPERTY(qreal bass READ bass NOTIFY analyzed)
    Q_PROPERTY(qreal mid READ mid NOTIFY analyzed)
    Q_PROPERTY(qreal treble READ treble NOTIFY analyzed)
    Q_PROPERTY(qreal level READ level NOTIFY analyzed)
    Q_PROPERTY(qreal beat READ beat NOTIFY analyzed)
    Q_PROPERTY(qreal time READ time NOTIFY analyzed)
    Q_PROPERTY(qreal historyHead READ historyHead NOTIFY analyzed)
    Q_PROPERTY(int styleCount READ styleCount CONSTANT)
    Q_PROPERTY(int paletteCount READ paletteCount NOTIFY customPalettesChanged)
    Q_PROPERTY(int builtInPalettes READ builtInPalettes CONSTANT)
    Q_PROPERTY(QVariantList customPalettes READ customPalettes NOTIFY customPalettesChanged)
    Q_PROPERTY(bool autoMode READ autoMode WRITE setAutoMode NOTIFY autoChanged)
    Q_PROPERTY(int autoSeconds READ autoSeconds WRITE setAutoSeconds NOTIFY autoChanged)
    Q_PROPERTY(bool autoShuffle READ autoShuffle WRITE setAutoShuffle NOTIFY autoChanged)
    Q_PROPERTY(bool autoColors READ autoColors WRITE setAutoColors NOTIFY autoChanged)
    Q_PROPERTY(bool autoOnBeat READ autoOnBeat WRITE setAutoOnBeat NOTIFY autoChanged)
    Q_PROPERTY(QList<int> autoStyles READ autoStyles NOTIFY autoChanged)
    Q_PROPERTY(bool autoHeld MEMBER m_autoHeld NOTIFY autoChanged)
    Q_PROPERTY(bool firstRun READ firstRun CONSTANT)

public:
    static constexpr int HistoryBands = 256, HistoryRows = 512, HistoryRate = 50;

    // Tests pass their own settings file.
    explicit Backend(const Ring *ring, const QString &settingsFile = {}, QObject *parent = nullptr);
    ~Backend() override;

    // The names the command line takes, in the order of the number keys.
    static QStringList styleNames();
    static QStringList paletteNames();
    int styleCount() const { return styleNames().size(); }
    int builtInPalettes() const { return paletteNames().size(); }
    int paletteCount() const { return builtInPalettes() + m_customPalettes.size(); }

    int style() const { return m_style; }
    void setStyle(int style);
    int palette() const { return m_palette; }
    void setPalette(int palette);
    qreal opacity() const { return m_opacity; }
    void setOpacity(qreal opacity);
    qreal shade() const { return m_shade; }
    void setShade(qreal shade);
    qreal sensitivity() const { return m_sensitivity; }
    void setSensitivity(qreal decibels);
    qreal smoothness() const { return m_smoothness; }
    void setSmoothness(qreal smoothness);
    int delay() const { return m_delay; }
    void setDelay(int milliseconds);
    // In fractions of the screen, so it fits any screen it moves to.
    QRectF region() const { return m_region; }
    void setRegion(const QRectF &region);
    QString screenName() const { return m_screenName; }
    void setScreenName(const QString &name);

    // The user's own palettes, each a name and five colors from bass to treble.
    // They come after the built-in ones, and are numbered here from 0.
    static constexpr int PaletteColors = 5;
    struct Palette {
        QString name;
        QList<QColor> colors;
    };
    QVariantList customPalettes() const;
    // Both return false and change nothing if that isn't possible.
    Q_INVOKABLE bool addPalette(const QString &name, const QVariantList &colors); // And picks it.
    Q_INVOKABLE bool renamePalette(int index, const QString &name);
    Q_INVOKABLE void setPaletteColor(int index, int slot, const QColor &color);
    Q_INVOKABLE void removePalette(int index);

    // Changes the picture by itself every so many seconds of sound.
    bool autoMode() const { return m_autoMode; }
    void setAutoMode(bool on);
    int autoSeconds() const { return m_autoSeconds; }
    void setAutoSeconds(int seconds);
    bool autoShuffle() const { return m_autoShuffle; }
    void setAutoShuffle(bool on);
    bool autoColors() const { return m_autoColors; }
    void setAutoColors(bool on);
    bool autoOnBeat() const { return m_autoOnBeat; }
    void setAutoOnBeat(bool on);
    QList<int> autoStyles() const { return m_autoStyles; }
    // Whether a picture takes part. The last one can't be taken out.
    Q_INVOKABLE void setAutoStyle(int style, bool on);

    bool editing() const { return m_editing; }
    void setEditing(bool editing);
    bool firstRun() const { return m_firstRun; }

    bool audible() const { return m_audible; }
    QString error() const { return m_error; }
    void setError(const QString &error);
    void wake(); // Sound started after a silence.

    qreal bass() const { return m_analyzer.bass(); }
    qreal mid() const { return m_analyzer.mid(); }
    qreal treble() const { return m_analyzer.treble(); }
    qreal level() const { return m_analyzer.level(); }
    qreal beat() const { return m_analyzer.beat(); }
    qreal time() const { return m_time; }
    qreal historyHead() const;

    // Called once per frame while there is something to show.
    Q_INVOKABLE void tick(qreal seconds);
    Q_INVOKABLE void resetSettings();

    // One line from the command line of a second wavelay, such as "opacity +10".
    // Returns false, and says why, when it makes no sense.
    bool command(const QString &line, QString *problem);

    quint64 historyCount() const { return m_historyCount; }
    const std::vector<qfloat16> &historyPixels() const { return m_history; }
    const std::vector<qfloat16> &livePixels() const { return m_live; }

signals:
    void styleChanged();
    void paletteChanged();
    void customPalettesChanged();
    void autoChanged();
    void opacityChanged();
    void shadeChanged();
    void sensitivityChanged();
    void smoothnessChanged();
    void delayChanged();
    void regionChanged();
    void screenNameChanged();
    void editingChanged();
    void audibleChanged();
    void errorChanged();
    void analyzed();
    void silenced();
    void nextScreenRequested();
    void quitRequested();

private:
    void load();
    void save();
    void fillLive();
    void addHistoryRow();
    void loadPalettes();
    QString freeName(const QString &wanted, int except = -1) const;
    void advanceAuto(double seconds);
    void autoNext();
    void changeAuto();

    const Ring *m_ring;
    Playhead m_playhead;
    Analyzer m_analyzer;
    std::vector<float> m_leftSamples, m_rightSamples;
    std::vector<qfloat16> m_live, m_history;
    quint64 m_historyCount = 0;
    double m_historyPhase = 0;
    double m_time = 0;
    double m_silence = 0;

    QSettings m_settings;
    QTimer m_saveSoon;
    bool m_firstRun;
    int m_style = 0, m_palette = 0, m_delay = 0;
    qreal m_opacity = .85, m_shade = 0, m_sensitivity = 0, m_smoothness = .5;
    QRectF m_region;
    QString m_screenName;
    QList<Palette> m_customPalettes;
    bool m_autoMode = false, m_autoShuffle = false, m_autoColors = false, m_autoOnBeat = true;
    bool m_autoHeld = false; // While a palette is being edited, say.
    int m_autoSeconds = 30;
    QList<int> m_autoStyles;
    QList<int> m_autoBag; // What's left of a shuffled round.
    double m_autoElapsed = 0;
    bool m_editing = false;
    bool m_audible = false;
    QString m_error;
};
