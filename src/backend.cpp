#include "backend.h"

#include <QRandomGenerator>
#include <QStandardPaths>
#include <QVariantMap>
#include <algorithm>
#include <cmath>

namespace {

constexpr double SilenceDb = -72;
constexpr double SilenceSeconds = 2.5;
constexpr double BeatPatience = 4; // Seconds; some music has no beat to wait for.
const QString CustomPrefix = "custom:";
const QRectF DefaultRegion(.04, .52, .92, .44);

// A band of the spectrum at 0..1, through a Catmull-Rom curve, so that the 160
// bands draw as a smooth line at any width.
float smoothAt(const Analyzer::Spectrum &bands, float at) {
    const float x = at * (Analyzer::Bands - 1);
    const int i = int(x);
    const float t = x - i;
    auto band = [&](int n) { return bands[std::clamp(n, 0, Analyzer::Bands - 1)]; };
    const float a = band(i - 1), b = band(i), c = band(i + 1), d = band(i + 2);
    const float value = b + .5f * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
    return std::max(0.f, value);
}

// Where the words stand in a picture: the song in the middle at the bottom, the
// clock in the upper right corner. Their own size is only roughly known here.
QPointF titleIn(const QRectF &region) { return {region.center().x(), (region.bottom() - .14) / .86}; }
QPointF clockIn(const QRectF &region) { return {(region.right() - .14) / .86, region.top() / .9}; }

} // namespace

Backend::Backend(const Ring *ring, const QString &settingsFile, QObject *parent)
    : QObject(parent), m_ring(ring), m_leftSamples(Analyzer::Window), m_rightSamples(Analyzer::Window),
      m_live(Analyzer::Points * 2 * 4, qfloat16(0.f)), m_history(HistoryBands * HistoryRows, qfloat16(0.f)),
      m_settings(!settingsFile.isEmpty()
                     ? settingsFile
                     : QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/wavelay/wavelay.conf",
                 QSettings::IniFormat),
      m_firstRun(!m_settings.contains("style")) {
    // A drag changes the region on every mouse move; write once it rests.
    m_saveSoon.setSingleShot(true);
    m_saveSoon.setInterval(400);
    connect(&m_saveSoon, &QTimer::timeout, this, &Backend::save);
    load();
}

Backend::~Backend() {
    if (m_saveSoon.isActive())
        save();
}

QStringList Backend::styleNames() {
    return {"aurora", "bars", "line", "wave", "spectrogram", "horizon", "orbit", "eclipse", "galaxy", "meteors",
            "blackhole", "saturn", "nebula", "warp"};
}

QStringList Backend::paletteNames() { return {"aurora", "sunrise", "theme", "rainbow", "cover"}; }

void Backend::load() {
    // Whatever a hand-edited file holds goes through the same limits as the UI.
    setStyle(styleNames().indexOf(m_settings.value("style", "aurora").toString()));
    loadPalettes();
    const QString palette = m_settings.value("palette", "aurora").toString();
    int index = paletteNames().indexOf(palette);
    for (int i = 0; i < m_customPalettes.size(); ++i)
        if (palette == CustomPrefix + m_customPalettes[i].name)
            index = builtInPalettes() + i;
    setPalette(index);
    setAutoMode(m_settings.value("auto", false).toBool());
    setAutoSeconds(m_settings.value("autoSeconds", 30).toInt());
    setAutoShuffle(m_settings.value("autoShuffle", false).toBool());
    setAutoColors(m_settings.value("autoColors", false).toBool());
    setAutoOnBeat(m_settings.value("autoOnBeat", true).toBool());
    m_autoStyles.clear();
    const QStringList chosen = m_settings.value("autoStyles", styleNames()).toStringList();
    // Pictures that came with an update take part until they are taken out. Up
    // to 0.3 there were seven, and no list of them.
    const QStringList known = m_settings.value("knownStyles", styleNames().first(7)).toStringList();
    for (int i = 0; i < styleCount(); ++i)
        if (chosen.contains(styleNames().at(i)) || !known.contains(styleNames().at(i)))
            m_autoStyles << i;
    if (m_autoStyles.isEmpty())
        for (int i = 0; i < styleCount(); ++i)
            m_autoStyles << i;
    setOpacity(m_settings.value("opacity", .85).toDouble());
    setShade(m_settings.value("shade", 0).toDouble());
    setSensitivity(m_settings.value("sensitivity", 0).toDouble());
    setSmoothness(m_settings.value("smoothness", .5).toDouble());
    setDelay(m_settings.value("delay", 0).toInt());
    setShowTitle(m_settings.value("title", true).toBool());
    setTitleOpacity(m_settings.value("titleOpacity", .8).toDouble());
    setTitleSize(m_settings.value("titleSize", 1).toDouble());
    setTitleShade(m_settings.value("titleShade", .4).toDouble());
    setTitleColors(m_settings.value("titleColors", true).toBool());
    setTitlePulse(m_settings.value("titlePulse", false).toBool());
    setProgressPulse(m_settings.value("progressPulse", true).toBool());
    setShowClock(m_settings.value("clock", true).toBool());
    setShowProgress(m_settings.value("progress", true).toBool());
    setShowMoon(m_settings.value("moon", true).toBool());
    setRegion(QRectF(m_settings.value("x", DefaultRegion.x()).toDouble(),
                     m_settings.value("y", DefaultRegion.y()).toDouble(),
                     m_settings.value("width", DefaultRegion.width()).toDouble(),
                     m_settings.value("height", DefaultRegion.height()).toDouble()));
    // Before 0.4 the words stood in the picture's corners, so they start there.
    const QPointF title = titleIn(m_region), clock = clockIn(m_region);
    setTitlePlace({m_settings.value("titleX", title.x()).toDouble(), m_settings.value("titleY", title.y()).toDouble()});
    setClockPlace({m_settings.value("clockX", clock.x()).toDouble(), m_settings.value("clockY", clock.y()).toDouble()});
    setScreenName(m_settings.value("screen").toString());
    m_saveSoon.stop();
}

void Backend::save() {
    m_settings.setValue("style", styleNames().at(m_style));
    m_settings.setValue("palette", m_palette < builtInPalettes()
                                       ? paletteNames().at(m_palette)
                                       : CustomPrefix + m_customPalettes.at(m_palette - builtInPalettes()).name);
    // Removed first, or a shorter list would leave the end of the old one behind.
    m_settings.remove("palettes");
    m_settings.beginWriteArray("palettes", m_customPalettes.size());
    for (int i = 0; i < m_customPalettes.size(); ++i) {
        m_settings.setArrayIndex(i);
        QStringList colors;
        for (const QColor &color : m_customPalettes[i].colors)
            colors << color.name();
        m_settings.setValue("name", m_customPalettes[i].name);
        m_settings.setValue("colors", colors);
    }
    m_settings.endArray();
    m_settings.setValue("auto", m_autoMode);
    m_settings.setValue("autoSeconds", m_autoSeconds);
    m_settings.setValue("autoShuffle", m_autoShuffle);
    m_settings.setValue("autoColors", m_autoColors);
    m_settings.setValue("autoOnBeat", m_autoOnBeat);
    QStringList chosen;
    for (int style : m_autoStyles)
        chosen << styleNames().at(style);
    m_settings.setValue("autoStyles", chosen);
    m_settings.setValue("knownStyles", styleNames());
    m_settings.setValue("opacity", m_opacity);
    m_settings.setValue("shade", m_shade);
    m_settings.setValue("sensitivity", m_sensitivity);
    m_settings.setValue("smoothness", m_smoothness);
    m_settings.setValue("delay", m_delay);
    m_settings.setValue("title", m_showTitle);
    m_settings.setValue("titleOpacity", m_titleOpacity);
    m_settings.setValue("titleSize", m_titleSize);
    m_settings.setValue("titleShade", m_titleShade);
    m_settings.setValue("titleColors", m_titleColors);
    m_settings.setValue("titlePulse", m_titlePulse);
    m_settings.setValue("progressPulse", m_progressPulse);
    m_settings.setValue("titleX", m_titlePlace.x());
    m_settings.setValue("titleY", m_titlePlace.y());
    m_settings.setValue("clockX", m_clockPlace.x());
    m_settings.setValue("clockY", m_clockPlace.y());
    m_settings.setValue("clock", m_showClock);
    m_settings.setValue("progress", m_showProgress);
    m_settings.setValue("moon", m_showMoon);
    m_settings.setValue("x", m_region.x());
    m_settings.setValue("y", m_region.y());
    m_settings.setValue("width", m_region.width());
    m_settings.setValue("height", m_region.height());
    m_settings.setValue("screen", m_screenName);
    m_settings.sync();
}

// Everything but the user's own palettes, which would be work to make again.
void Backend::resetSettings() {
    setPalette(0);
    setOpacity(.85);
    setShade(0);
    setSensitivity(0);
    setSmoothness(.5);
    setDelay(0);
    setShowTitle(true);
    setTitleOpacity(.8);
    setTitleSize(1);
    setTitleShade(.4);
    setTitleColors(true);
    setTitlePulse(false);
    setProgressPulse(true);
    setTitlePlace(titleIn(DefaultRegion));
    setClockPlace(clockIn(DefaultRegion));
    setShowClock(true);
    setShowProgress(true);
    setShowMoon(true);
    setRegion(DefaultRegion);
    setAutoMode(false);
    setAutoSeconds(30);
    setAutoShuffle(false);
    setAutoColors(false);
    setAutoOnBeat(true);
    for (int i = 0; i < styleCount(); ++i)
        setAutoStyle(i, true);
}

void Backend::setStyle(int style) {
    style = std::clamp(style, 0, styleCount() - 1);
    if (style == m_style)
        return;
    m_style = style;
    m_autoElapsed = 0; // Picked by hand or not, each picture gets its full time.
    m_saveSoon.start();
    emit styleChanged();
}

void Backend::setPalette(int palette) {
    palette = std::clamp(palette, 0, paletteCount() - 1);
    if (palette == m_palette)
        return;
    m_palette = palette;
    m_saveSoon.start();
    emit paletteChanged();
}

void Backend::loadPalettes() {
    const int count = m_settings.beginReadArray("palettes");
    for (int i = 0; i < count; ++i) {
        m_settings.setArrayIndex(i);
        Palette palette;
        for (const QString &text : m_settings.value("colors").toStringList())
            if (const QColor color = QColor::fromString(text); color.isValid())
                palette.colors << color;
        const QString name = m_settings.value("name").toString().simplified();
        if (palette.colors.size() != PaletteColors || name.isEmpty())
            continue;
        palette.name = freeName(name);
        m_customPalettes << palette;
    }
    m_settings.endArray();
}

// The name, or the name with a number if another palette has it already.
QString Backend::freeName(const QString &wanted, int except) const {
    auto taken = [&](const QString &name) {
        for (int i = 0; i < m_customPalettes.size(); ++i)
            if (i != except && m_customPalettes[i].name.compare(name, Qt::CaseInsensitive) == 0)
                return true;
        return paletteNames().contains(name, Qt::CaseInsensitive);
    };
    QString name = wanted;
    for (int n = 2; taken(name); ++n)
        name = wanted + ' ' + QString::number(n);
    return name;
}

QVariantList Backend::customPalettes() const {
    QVariantList list;
    for (const Palette &palette : m_customPalettes) {
        QVariantList colors;
        for (const QColor &color : palette.colors)
            colors << color;
        list << QVariantMap{{"name", palette.name}, {"colors", colors}};
    }
    return list;
}

bool Backend::addPalette(const QString &name, const QVariantList &colors) {
    Palette palette;
    for (const QVariant &value : colors) {
        QColor color = value.value<QColor>();
        color.setAlpha(255);
        if (color.isValid())
            palette.colors << color;
    }
    if (palette.colors.size() != PaletteColors || name.simplified().isEmpty())
        return false;
    palette.name = freeName(name.simplified());
    m_customPalettes << palette;
    m_saveSoon.start();
    emit customPalettesChanged();
    setPalette(paletteCount() - 1);
    return true;
}

bool Backend::renamePalette(int index, const QString &name) {
    if (index < 0 || index >= m_customPalettes.size() || name.simplified().isEmpty())
        return false;
    m_customPalettes[index].name = freeName(name.simplified(), index);
    m_saveSoon.start();
    emit customPalettesChanged();
    return true;
}

void Backend::setPaletteColor(int index, int slot, const QColor &color) {
    if (index < 0 || index >= m_customPalettes.size() || slot < 0 || slot >= PaletteColors || !color.isValid()
        || m_customPalettes[index].colors[slot] == color)
        return;
    m_customPalettes[index].colors[slot] = QColor(color.rgb());
    m_saveSoon.start();
    emit customPalettesChanged();
}

void Backend::removePalette(int index) {
    if (index < 0 || index >= m_customPalettes.size())
        return;
    // Whatever is showing stays, unless it's the one that goes.
    const int removed = builtInPalettes() + index;
    const bool moved = m_palette >= removed;
    if (moved)
        m_palette = m_palette == removed ? 0 : m_palette - 1;
    m_customPalettes.removeAt(index);
    m_saveSoon.start();
    emit customPalettesChanged();
    if (moved)
        emit paletteChanged();
}

void Backend::changeAuto() {
    m_saveSoon.start();
    emit autoChanged();
}

void Backend::setAutoMode(bool on) {
    if (on == m_autoMode)
        return;
    m_autoMode = on;
    m_autoElapsed = 0;
    changeAuto();
}

void Backend::setAutoSeconds(int seconds) {
    // Shorter, and one transition would run into the next.
    seconds = std::clamp(seconds, 5, 3600);
    if (seconds == m_autoSeconds)
        return;
    m_autoSeconds = seconds;
    changeAuto();
}

void Backend::setAutoShuffle(bool on) {
    if (on == m_autoShuffle)
        return;
    m_autoShuffle = on;
    changeAuto();
}

void Backend::setAutoColors(bool on) {
    if (on == m_autoColors)
        return;
    m_autoColors = on;
    changeAuto();
}

void Backend::setAutoOnBeat(bool on) {
    if (on == m_autoOnBeat)
        return;
    m_autoOnBeat = on;
    changeAuto();
}

void Backend::setAutoStyle(int style, bool on) {
    if (style < 0 || style >= styleCount() || on == m_autoStyles.contains(style) || (!on && m_autoStyles.size() == 1))
        return;
    if (on)
        m_autoStyles << style;
    else
        m_autoStyles.removeOne(style);
    std::sort(m_autoStyles.begin(), m_autoStyles.end());
    m_autoBag.clear();
    changeAuto();
}

void Backend::advanceAuto(double seconds) {
    // Time only runs while there's something to see.
    if (!m_autoMode || m_autoHeld || !m_audible)
        return;
    m_autoElapsed += seconds;
    if (m_autoElapsed < m_autoSeconds)
        return;
    const bool beat = m_analyzer.beat() == 1;
    if (!m_autoOnBeat || beat || m_autoElapsed >= m_autoSeconds + BeatPatience)
        autoNext();
}

void Backend::autoNext() {
    m_autoElapsed = 0;
    int next = m_autoStyles.first();
    if (m_autoShuffle) {
        // Like shuffled cards: every picture comes up once before any comes
        // again, and never the same one twice in a row.
        m_autoBag.removeAll(m_style);
        if (m_autoBag.isEmpty()) {
            m_autoBag = m_autoStyles;
            m_autoBag.removeAll(m_style);
        }
        next = m_autoBag.isEmpty() ? m_style : m_autoBag.takeAt(QRandomGenerator::global()->bounded(m_autoBag.size()));
    } else {
        for (int style : m_autoStyles) {
            if (style > m_style) {
                next = style;
                break;
            }
        }
    }
    setStyle(next);
    // Without a cover its colors would only be the northern lights once more.
    if (m_autoColors) {
        QList<int> palettes;
        for (int i = 1; i < paletteCount(); ++i)
            if (const int palette = (m_palette + i) % paletteCount(); palette != CoverPalette || m_coverReady)
                palettes << palette;
        setPalette(m_autoShuffle ? palettes.at(QRandomGenerator::global()->bounded(palettes.size())) : palettes.first());
    }
}

void Backend::setOpacity(qreal opacity) {
    // Never quite invisible: an overlay that can't be seen looks broken.
    opacity = std::isfinite(opacity) ? std::clamp(opacity, .05, 1.) : .85;
    if (opacity == m_opacity)
        return;
    m_opacity = opacity;
    m_saveSoon.start();
    emit opacityChanged();
}

void Backend::setShade(qreal shade) {
    shade = std::isfinite(shade) ? std::clamp(shade, 0., 1.) : 0;
    if (shade == m_shade)
        return;
    m_shade = shade;
    m_saveSoon.start();
    emit shadeChanged();
}

void Backend::setSensitivity(qreal decibels) {
    decibels = std::isfinite(decibels) ? std::clamp(decibels, -15., 15.) : 0;
    m_analyzer.sensitivity = decibels;
    if (decibels == m_sensitivity)
        return;
    m_sensitivity = decibels;
    m_saveSoon.start();
    emit sensitivityChanged();
}

void Backend::setSmoothness(qreal smoothness) {
    smoothness = std::isfinite(smoothness) ? std::clamp(smoothness, 0., 1.) : .5;
    m_analyzer.smoothness = smoothness;
    if (smoothness == m_smoothness)
        return;
    m_smoothness = smoothness;
    m_saveSoon.start();
    emit smoothnessChanged();
}

void Backend::setShowTitle(bool show) {
    if (show == m_showTitle)
        return;
    m_showTitle = show;
    m_saveSoon.start();
    emit titleChanged();
}

void Backend::setTitleOpacity(qreal opacity) {
    opacity = std::isfinite(opacity) ? std::clamp(opacity, .05, 1.) : .8;
    if (opacity == m_titleOpacity)
        return;
    m_titleOpacity = opacity;
    m_saveSoon.start();
    emit titleChanged();
}

void Backend::setTitleSize(qreal size) {
    size = std::isfinite(size) ? std::clamp(size, .5, 3.) : 1;
    if (size == m_titleSize)
        return;
    m_titleSize = size;
    m_saveSoon.start();
    emit titleChanged();
}

void Backend::setTitleShade(qreal shade) {
    shade = std::isfinite(shade) ? std::clamp(shade, 0., 1.) : .4;
    if (shade == m_titleShade)
        return;
    m_titleShade = shade;
    m_saveSoon.start();
    emit titleChanged();
}

void Backend::setTitlePulse(bool pulse) {
    if (pulse == m_titlePulse)
        return;
    m_titlePulse = pulse;
    m_saveSoon.start();
    emit titleChanged();
}

void Backend::setProgressPulse(bool pulse) {
    if (pulse == m_progressPulse)
        return;
    m_progressPulse = pulse;
    m_saveSoon.start();
    emit titleChanged();
}

void Backend::setTitleColors(bool colors) {
    if (colors == m_titleColors)
        return;
    m_titleColors = colors;
    m_saveSoon.start();
    emit titleChanged();
}

void Backend::setTitlePlace(const QPointF &wanted) {
    if (!std::isfinite(wanted.x() + wanted.y()))
        return;
    const QPointF place(std::clamp(wanted.x(), 0., 1.), std::clamp(wanted.y(), 0., 1.));
    if (place == m_titlePlace)
        return;
    m_titlePlace = place;
    m_saveSoon.start();
    emit titleChanged();
}

void Backend::setClockPlace(const QPointF &wanted) {
    if (!std::isfinite(wanted.x() + wanted.y()))
        return;
    const QPointF place(std::clamp(wanted.x(), 0., 1.), std::clamp(wanted.y(), 0., 1.));
    if (place == m_clockPlace)
        return;
    m_clockPlace = place;
    m_saveSoon.start();
    emit titleChanged();
}

void Backend::setShowClock(bool show) {
    if (show == m_showClock)
        return;
    m_showClock = show;
    m_saveSoon.start();
    emit titleChanged();
}

void Backend::setShowProgress(bool show) {
    if (show == m_showProgress)
        return;
    m_showProgress = show;
    m_saveSoon.start();
    emit titleChanged();
}

void Backend::setShowMoon(bool show) {
    if (show == m_showMoon)
        return;
    m_showMoon = show;
    m_saveSoon.start();
    emit titleChanged();
}

void Backend::setDelay(int milliseconds) {
    milliseconds = std::clamp(milliseconds, 0, 3000);
    if (milliseconds == m_delay)
        return;
    m_delay = milliseconds;
    m_saveSoon.start();
    emit delayChanged();
}

void Backend::setRegion(const QRectF &wanted) {
    QRectF region = wanted;
    if (!std::isfinite(region.x() + region.y() + region.width() + region.height()))
        region = DefaultRegion;
    region.setWidth(std::clamp(region.width(), .1, 1.));
    region.setHeight(std::clamp(region.height(), .08, 1.));
    region.moveLeft(std::clamp(region.x(), 0., 1 - region.width()));
    region.moveTop(std::clamp(region.y(), 0., 1 - region.height()));
    if (region == m_region)
        return;
    m_region = region;
    m_saveSoon.start();
    emit regionChanged();
}

void Backend::setScreenName(const QString &name) {
    if (name == m_screenName)
        return;
    m_screenName = name;
    m_saveSoon.start();
    emit screenNameChanged();
}

void Backend::setEditing(bool editing) {
    if (editing == m_editing)
        return;
    m_editing = editing;
    // Leaving the first edit is what makes the next start go straight to the overlay.
    m_saveSoon.start();
    emit editingChanged();
}

void Backend::setError(const QString &error) {
    if (error == m_error)
        return;
    m_error = error;
    emit errorChanged();
}

void Backend::wake() {
    m_silence = 0;
    if (m_audible)
        return;
    m_audible = true;
    emit audibleChanged();
}

qreal Backend::historyHead() const {
    // In rows, one behind the newest, so the scrolling runs into a row that is
    // already there. The shaders only use it modulo the ring.
    return std::fmod(double(m_historyCount) - 1.5 + m_historyPhase + HistoryRows, HistoryRows);
}

void Backend::tick(qreal seconds) {
    seconds = std::clamp(seconds, 0., .25);
    m_time += seconds;
    const int64_t now = m_playhead.advance(seconds, m_ring->written()) - int64_t(m_delay) * 48;
    m_ring->read(now, Analyzer::Window, m_leftSamples.data(), m_rightSamples.data());
    m_analyzer.update(m_leftSamples.data(), m_rightSamples.data(), seconds);

    // Bass is the engine. It starts over now and then, before a float in the
    // shader runs out of digits.
    const double bass = m_analyzer.bass();
    m_travel = std::fmod(m_travel + seconds * (.10 + .95 * bass * bass + .55 * m_analyzer.beat()), 4000);

    if (m_analyzer.loudness() > SilenceDb) {
        wake();
    } else {
        m_silence += seconds;
        if (m_audible && m_silence > SilenceSeconds + m_delay / 1000.) {
            m_audible = false;
            emit audibleChanged();
        }
        // Every quiet frame, since a sound in between may have used it up.
        if (!m_audible)
            emit silenced();
    }

    m_historyPhase += seconds * HistoryRate;
    while (m_historyPhase >= 1) {
        m_historyPhase -= 1;
        addHistoryRow();
    }
    m_strikes.update(m_analyzer, m_audible, float(seconds));
    fillLive();
    advanceAuto(seconds);
    emit analyzed();
}

void Backend::addHistoryRow() {
    qfloat16 *row = m_history.data() + (m_historyCount % HistoryRows) * HistoryBands;
    for (int i = 0; i < HistoryBands; ++i)
        row[i] = qfloat16(smoothAt(m_analyzer.mono(), float(i) / (HistoryBands - 1)));
    ++m_historyCount;
}

void Backend::fillLive() {
    constexpr int Points = Analyzer::Points;
    qfloat16 *spectrum = m_live.data(), *wave = spectrum + Points * 4;
    for (int i = 0; i < Points; ++i) {
        const float at = float(i) / (Points - 1);
        spectrum[i * 4] = qfloat16(smoothAt(m_analyzer.left(), at));
        spectrum[i * 4 + 1] = qfloat16(smoothAt(m_analyzer.right(), at));
        spectrum[i * 4 + 2] = qfloat16(smoothAt(m_analyzer.peaks(), at));
        spectrum[i * 4 + 3] = qfloat16(smoothAt(m_analyzer.mono(), at));
        wave[i * 4] = qfloat16(m_analyzer.waveLeft()[i]);
        wave[i * 4 + 1] = qfloat16(m_analyzer.waveRight()[i]);
        wave[i * 4 + 2] = qfloat16(smoothAt(m_analyzer.glow(), at));
        wave[i * 4 + 3] = qfloat16(0.f);
    }
    // The hits travel in the channel that's left, four numbers each.
    for (int i = 0; i < Strikes::Count; ++i) {
        const Strikes::Strike &strike = m_strikes.all()[i];
        const float parts[] = {strike.progress, strike.strength, strike.tone, strike.seed};
        for (int part = 0; part < 4; ++part)
            wave[(i * 4 + part) * 4 + 3] = qfloat16(parts[part]);
    }
}

bool Backend::command(const QString &line, QString *problem) {
    const QStringList words = line.simplified().split(' ', Qt::SkipEmptyParts);
    const QString verb = words.value(0);
    QString argument = words.value(1);
    auto fail = [&](const QString &why) {
        *problem = why;
        return false;
    };
    // "70" sets, "+10" and "-10" change.
    auto number = [&](double current, double *result) {
        bool ok = false;
        const double value = argument.toDouble(&ok);
        const bool relative = argument.startsWith('+') || argument.startsWith('-');
        *result = relative ? current + value : value;
        return ok && std::isfinite(value);
    };
    auto choose = [&](const QStringList &names, int current, int *result) {
        bool ok = false;
        const int index = argument.toInt(&ok) - 1;
        const int count = names.size();
        *result = argument == "next"       ? (current + 1) % count
                  : argument == "previous" ? (current + count - 1) % count
                  : ok                     ? index
                                           : names.indexOf(argument, 0, Qt::CaseInsensitive);
        return *result >= 0 && *result < count;
    };

    double value = 0;
    int index = 0;
    if (verb == "edit") {
        setEditing(!m_editing);
    } else if (verb == "quit") {
        emit quitRequested();
    } else if (verb == "screen") {
        emit nextScreenRequested();
    } else if (verb == "style") {
        if (!choose(styleNames(), m_style, &index))
            return fail("style takes next, previous, or one of: " + styleNames().join(", "));
        setStyle(index);
    } else if (verb == "palette") {
        QStringList names = paletteNames();
        for (const Palette &palette : m_customPalettes)
            names << palette.name;
        // A palette of the user's own can have spaces in its name.
        argument = words.mid(1).join(' ');
        if (!choose(names, m_palette, &index))
            return fail("palette takes next, previous, or one of: " + names.join(", "));
        setPalette(index);
    } else if (verb == "opacity") {
        if (!number(m_opacity * 100, &value))
            return fail("opacity takes a percentage, such as 70, +10 or -10");
        setOpacity(value / 100);
    } else if (verb == "shade") {
        if (!number(m_shade * 100, &value))
            return fail("shade takes a percentage, such as 30, +10 or -10");
        setShade(value / 100);
    } else if (verb == "auto") {
        if (argument == "on" || argument == "off" || argument.isEmpty()) {
            setAutoMode(argument.isEmpty() ? !m_autoMode : argument == "on");
        } else if (number(m_autoSeconds, &value)) {
            setAutoSeconds(int(std::clamp(value, 5., 3600.)));
            setAutoMode(true);
        } else {
            return fail("auto takes on, off, or a number of seconds");
        }
    } else if (verb == "title") {
        if (argument == "on" || argument == "off" || argument.isEmpty()) {
            setShowTitle(argument.isEmpty() ? !m_showTitle : argument == "on");
        } else if (number(m_titleOpacity * 100, &value)) {
            setTitleOpacity(value / 100);
            setShowTitle(true);
        } else {
            return fail("title takes on, off, or an opacity in percent");
        }
    } else if (verb == "title-size") {
        if (!number(m_titleSize * 100, &value))
            return fail("title-size takes a percentage, such as 150, +10 or -10");
        setTitleSize(value / 100);
    } else if (verb == "title-shade") {
        if (!number(m_titleShade * 100, &value))
            return fail("title-shade takes a percentage, such as 60, +10 or -10");
        setTitleShade(value / 100);
    } else if (verb == "pulse" || verb == "beat" || verb == "clock" || verb == "progress" || verb == "progress-pulse" || verb == "moon") {
        if (argument != "on" && argument != "off" && !argument.isEmpty())
            return fail(verb + " takes on or off");
        const bool on = verb == "pulse" ? m_titleColors : verb == "beat" ? m_titlePulse : verb == "clock" ? m_showClock : verb == "progress" ? m_showProgress
                        : verb == "progress-pulse" ? m_progressPulse : m_showMoon;
        const bool wanted = argument.isEmpty() ? !on : argument == "on";
        if (verb == "pulse")
            setTitleColors(wanted);
        else if (verb == "beat")
            setTitlePulse(wanted);
        else if (verb == "clock")
            setShowClock(wanted);
        else if (verb == "progress")
            setShowProgress(wanted);
        else if (verb == "progress-pulse")
            setProgressPulse(wanted);
        else
            setShowMoon(wanted);
    } else if (verb == "title-place" || verb == "clock-place") {
        bool across = false, down = false;
        const QPointF place(argument.toDouble(&across) / 100, words.value(2).toDouble(&down) / 100);
        if (!across || !down)
            return fail(verb + " takes two percentages, from the left and from the top, such as 50 95");
        if (verb == "title-place")
            setTitlePlace(place);
        else
            setClockPlace(place);
    } else if (verb == "delay") {
        if (!number(m_delay, &value))
            return fail("delay takes milliseconds, such as 200, +50 or -50");
        setDelay(int(std::clamp(value, 0., 3000.)));
    } else {
        return fail("unknown command: " + verb);
    }
    return true;
}
