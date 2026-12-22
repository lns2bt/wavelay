#include "backend.h"

#include <QStandardPaths>
#include <algorithm>
#include <cmath>

namespace {

constexpr double SilenceDb = -72;
constexpr double SilenceSeconds = 2.5;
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
    return {"aurora", "bars", "line", "wave", "spectrogram", "horizon", "orbit"};
}

QStringList Backend::paletteNames() { return {"aurora", "sunrise", "theme", "white", "rainbow"}; }

void Backend::load() {
    // Whatever a hand-edited file holds goes through the same limits as the UI.
    setStyle(styleNames().indexOf(m_settings.value("style", "aurora").toString()));
    setPalette(paletteNames().indexOf(m_settings.value("palette", "aurora").toString()));
    setOpacity(m_settings.value("opacity", .85).toDouble());
    setShade(m_settings.value("shade", 0).toDouble());
    setSensitivity(m_settings.value("sensitivity", 0).toDouble());
    setSmoothness(m_settings.value("smoothness", .5).toDouble());
    setDelay(m_settings.value("delay", 0).toInt());
    setRegion(QRectF(m_settings.value("x", DefaultRegion.x()).toDouble(),
                     m_settings.value("y", DefaultRegion.y()).toDouble(),
                     m_settings.value("width", DefaultRegion.width()).toDouble(),
                     m_settings.value("height", DefaultRegion.height()).toDouble()));
    setScreenName(m_settings.value("screen").toString());
    m_saveSoon.stop();
}

void Backend::save() {
    m_settings.setValue("style", styleNames().at(m_style));
    m_settings.setValue("palette", paletteNames().at(m_palette));
    m_settings.setValue("opacity", m_opacity);
    m_settings.setValue("shade", m_shade);
    m_settings.setValue("sensitivity", m_sensitivity);
    m_settings.setValue("smoothness", m_smoothness);
    m_settings.setValue("delay", m_delay);
    m_settings.setValue("x", m_region.x());
    m_settings.setValue("y", m_region.y());
    m_settings.setValue("width", m_region.width());
    m_settings.setValue("height", m_region.height());
    m_settings.setValue("screen", m_screenName);
    m_settings.sync();
}

void Backend::resetSettings() {
    setPalette(0);
    setOpacity(.85);
    setShade(0);
    setSensitivity(0);
    setSmoothness(.5);
    setDelay(0);
    setRegion(DefaultRegion);
}

void Backend::setStyle(int style) {
    style = std::clamp(style, 0, styleCount() - 1);
    if (style == m_style)
        return;
    m_style = style;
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
    fillLive();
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
}

bool Backend::command(const QString &line, QString *problem) {
    const QStringList words = line.simplified().split(' ', Qt::SkipEmptyParts);
    const QString verb = words.value(0), argument = words.value(1);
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
                                           : names.indexOf(argument);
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
        if (!choose(paletteNames(), m_palette, &index))
            return fail("palette takes next, previous, or one of: " + paletteNames().join(", "));
        setPalette(index);
    } else if (verb == "opacity") {
        if (!number(m_opacity * 100, &value))
            return fail("opacity takes a percentage, such as 70, +10 or -10");
        setOpacity(value / 100);
    } else if (verb == "shade") {
        if (!number(m_shade * 100, &value))
            return fail("shade takes a percentage, such as 30, +10 or -10");
        setShade(value / 100);
    } else if (verb == "delay") {
        if (!number(m_delay, &value))
            return fail("delay takes milliseconds, such as 200, +50 or -50");
        setDelay(int(std::clamp(value, 0., 3000.)));
    } else {
        return fail("unknown command: " + verb);
    }
    return true;
}
