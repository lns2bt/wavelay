#pragma once

#include <QDBusConnection>
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

// A music player on the session bus, and what it says it's playing.
class Player : public QObject {
    Q_OBJECT

public:
    Player(const QDBusConnection &bus, const QString &service, QObject *parent);

    bool playing = false;
    QString title, artist, art;
    double length = 0; // In seconds; 0 if it doesn't say.
    double position() const;

signals:
    void changed(bool started);

private slots:
    void propertiesChanged(const QString &interface, const QVariantMap &values, const QStringList &invalidated);
    void seeked(qlonglong position);

private:
    void fetch();
    void askPosition();
    void setPosition(double seconds);
    void take(const QVariantMap &values);

    QDBusConnection m_bus;
    QString m_service, m_track;
    double m_position = 0; // When it was last known, which m_since counts from.
    QElapsedTimer m_since;
    QTimer m_ask;
};

// The song that's playing, from any music player that speaks MPRIS, as nearly
// all do. Browsers speak it too, but they are what's being watched rather than
// what's being heard: the silent video would push the song off the screen.
class NowPlaying : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString title READ title NOTIFY changed)
    Q_PROPERTY(QString artist READ artist NOTIFY changed)
    // How much of the song is over, from 0 to 1, if the player knows its length.
    Q_PROPERTY(qreal progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(bool measured READ measured NOTIFY changed)

public:
    explicit NowPlaying(QObject *parent = nullptr);

    void start(const QDBusConnection &bus);
    // Both are empty while no player is playing.
    QString title() const { return m_title; }
    QString artist() const { return m_artist; }
    // Where its cover is to be found.
    QString art() const { return m_art; }
    void setSong(const QString &title, const QString &artist, const QString &art = {}, double length = 0);
    qreal progress() const { return m_progress; }
    bool measured() const { return m_length > 0; }
    // Moves the progress on; once per drawn frame.
    Q_INVOKABLE void tick(qreal seconds);

    static bool isMusicPlayer(const QString &service);

signals:
    void changed();
    void progressChanged();

private slots:
    void ownerChanged(const QString &service, const QString &before, const QString &after);

private:
    void add(const QString &service);
    void remove(const QString &service);
    const Player *current() const;
    void settle();

    QDBusConnection m_bus;
    QHash<QString, Player *> m_players;
    QList<Player *> m_order; // The one that started to play last comes last.
    QTimer m_settle;
    QString m_title, m_artist, m_art;
    double m_length = 0, m_position = 0, m_progress = 0;
};
