#pragma once

#include <QImage>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <QUrl>

class QNetworkReply;

// A palette out of an album's cover. It's only fetched while that palette is
// the one in use, and nothing but the colors is kept.
class Cover : public QObject {
    Q_OBJECT
    // Five, from bass to treble, or none while there's no cover to go by.
    Q_PROPERTY(QStringList colors READ colors NOTIFY changed)

public:
    explicit Cover(QObject *parent = nullptr);

    QStringList colors() const { return m_colors; }
    // Keeps the old colors until the new ones are there.
    void setUrl(const QUrl &url);
    void setImage(const QImage &image);

    static QStringList colorsOf(const QImage &image);

signals:
    void changed();

private:
    void fetch();
    void read(const QByteArray &data);
    void setColors(const QStringList &colors);

    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_reply;
    QUrl m_url;
    QTimer m_again;
    int m_failures = 0;
    QStringList m_colors;
};
