#include "cover.h"

#include <QBuffer>
#include <QColor>
#include <QFile>
#include <QImageReader>
#include <QNetworkReply>
#include <algorithm>
#include <array>
#include <cmath>

namespace {

constexpr qint64 MostBytes = 12 * 1024 * 1024;

double wrap(double hue) { return hue - std::floor(hue); }

// The palettes are drawn as light, so every color is a bright one, and a deep
// blue is lifted until it can be seen on a dark wall.
QColor glowing(double hue, double saturation) {
    QColor color = QColor::fromHsvF(float(wrap(hue)), float(std::clamp(saturation, .0, .92)), 1.f);
    while (.2126 * color.redF() + .7152 * color.greenF() + .0722 * color.blueF() < .34 && color.hsvSaturationF() > .05f)
        color = QColor::fromHsvF(float(wrap(hue)), color.hsvSaturationF() - .04f, 1.f);
    return color;
}

// Halfway around the color wheel, the short way. Mixing the light of two colors
// that face each other would only make white.
QColor between(double hueA, double saturationA, double hueB, double saturationB) {
    double way = wrap(hueB - hueA);
    if (way > .5)
        way -= 1;
    return glowing(hueA + way / 2, (saturationA + saturationB) / 2);
}

} // namespace

Cover::Cover(QObject *parent) : QObject(parent) {
    m_again.setSingleShot(true);
    connect(&m_again, &QTimer::timeout, this, &Cover::fetch);
}

void Cover::setUrl(const QUrl &url) {
    if (url == m_url)
        return;
    m_url = url;
    m_failures = 0;
    m_again.stop();
    // Forgotten before it's stopped, so that it doesn't count as a failure.
    if (QNetworkReply *old = m_reply) {
        m_reply = nullptr;
        old->abort();
    }
    if (url.isLocalFile()) {
        QFile file(url.toLocalFile());
        read(file.open(QIODevice::ReadOnly) ? file.read(MostBytes) : QByteArray());
        return;
    }
    if (url.scheme() != "https" && url.scheme() != "http") {
        setColors({});
        return;
    }
    fetch();
}

void Cover::fetch() {
    QNetworkRequest request(m_url);
    request.setTransferTimeout(10000);
    QNetworkReply *reply = m_network.get(request);
    m_reply = reply;
    connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 received) {
        if (received > MostBytes)
            reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply != m_reply)
            return; // The next song's cover is already on its way.
        m_reply = nullptr;
        if (reply->error() == QNetworkReply::NoError) {
            read(reply->readAll());
        } else if (++m_failures < 4) {
            m_again.start(m_failures * 2000); // The network may only be waking up.
        } else {
            setColors({});
        }
    });
}

void Cover::read(const QByteArray &data) {
    QBuffer buffer;
    buffer.setData(data);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    // Decoding at a small size is quick, where the format can do it.
    const QSize size = reader.size();
    if (size.width() > 256 && size.height() > 256)
        reader.setScaledSize(size.scaled(256, 256, Qt::KeepAspectRatio));
    setImage(reader.read());
}

void Cover::setImage(const QImage &image) { setColors(colorsOf(image)); }

void Cover::setColors(const QStringList &colors) {
    if (colors == m_colors)
        return;
    m_colors = colors;
    emit changed();
}

QStringList Cover::colorsOf(const QImage &source) {
    if (source.isNull())
        return {};
    const QImage image = source.scaled(64, 64, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_RGB32);

    // How much of each hue there is, counting vivid pixels for more.
    constexpr int Hues = 36;
    std::array<double, Hues> amount{}, saturation{};
    double colorful = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            float h, s, v;
            image.pixelColor(x, y).getHsvF(&h, &s, &v);
            if (h < 0 || s < .18f || v < .15f)
                continue;
            const double weight = s * v;
            const int hue = int(h * Hues) % Hues;
            amount[hue] += weight;
            saturation[hue] += weight * s;
            colorful += weight;
        }
    }

    QList<QColor> colors;
    if (colorful / (image.width() * image.height()) < .006) {
        // A black and white cover has no color to give, and white light would be
        // dull, so it gets a gradient that is always the same for this cover.
        quint32 sum = 7;
        for (int y = 0; y < image.height(); y += 4)
            for (int x = 0; x < image.width(); x += 4)
                sum = sum * 31 + quint32(qGray(image.pixel(x, y)) / 8);
        const double hue = (sum % 360) / 360.;
        for (int i = 0; i < 5; ++i)
            colors << glowing(hue + i * .085, .78);
    } else {
        struct Peak {
            double hue, saturation;
        };
        QList<Peak> peaks;
        std::array<double, Hues> left = amount;
        double first = 0;
        while (peaks.size() < 3) {
            // A hue counts together with its neighbors.
            auto around = [&](int i) { return left[(i + Hues - 1) % Hues] * .5 + left[i] + left[(i + 1) % Hues] * .5; };
            int best = 0;
            for (int i = 1; i < Hues; ++i)
                if (around(i) > around(best))
                    best = i;
            const double weight = around(best);
            if (weight <= 0 || weight < first * .12)
                break;
            first = std::max(first, weight);
            double sum = 0, offset = 0, vivid = 0;
            for (int d = -1; d <= 1; ++d) {
                const int i = (best + d + Hues) % Hues;
                sum += left[i];
                offset += left[i] * d;
                vivid += left[i] > 0 ? saturation[i] : 0;
            }
            peaks << Peak{wrap((best + .5 + offset / sum) / Hues), std::clamp(vivid / sum * 1.2, .66, .92)};
            for (int d = -4; d <= 4; ++d)
                left[(best + d + Hues) % Hues] = 0;
        }
        // Around the color wheel, starting after its widest gap, so neighbors
        // in the palette are neighbors in color.
        std::sort(peaks.begin(), peaks.end(), [](const Peak &a, const Peak &b) { return a.hue < b.hue; });
        int start = 0;
        double widest = -1;
        for (int i = 0; i < peaks.size(); ++i) {
            const double gap = wrap(peaks[i].hue - peaks[(i + peaks.size() - 1) % peaks.size()].hue);
            if (gap > widest) {
                widest = gap;
                start = i;
            }
        }
        std::rotate(peaks.begin(), peaks.begin() + start, peaks.end());

        const Peak a = peaks.first(), b = peaks.last();
        const QColor one = glowing(a.hue, a.saturation), last = glowing(b.hue, b.saturation);
        if (peaks.size() == 1) {
            // One color alone reaches out to its neighbors.
            for (int i = -2; i <= 2; ++i)
                colors << glowing(a.hue + i * .055, a.saturation);
        } else if (peaks.size() == 2) {
            colors = {one, glowing(a.hue + .02, a.saturation * .9), between(a.hue, a.saturation, b.hue, b.saturation),
                      glowing(b.hue - .02, b.saturation * .9), last};
        } else {
            const Peak m = peaks[1];
            colors = {one, between(a.hue, a.saturation, m.hue, m.saturation), glowing(m.hue, m.saturation),
                      between(m.hue, m.saturation, b.hue, b.saturation), last};
        }
    }
    QStringList names;
    for (const QColor &color : std::as_const(colors))
        names << color.name();
    return names;
}
