#include "nowplaying.h"

#include <QDBusArgument>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <algorithm>
#include <cmath>

namespace {

const QString Prefix = "org.mpris.MediaPlayer2.";
const QString Path = "/org/mpris/MediaPlayer2";
const QString PlayerInterface = "org.mpris.MediaPlayer2.Player";
const QString Properties = "org.freedesktop.DBus.Properties";

} // namespace

Player::Player(const QDBusConnection &bus, const QString &service, QObject *parent)
    : QObject(parent), m_bus(bus), m_service(service) {
    m_bus.connect(service, Path, Properties, "PropertiesChanged", this,
                  SLOT(propertiesChanged(QString, QVariantMap, QStringList)));
    m_bus.connect(service, Path, PlayerInterface, "Seeked", this, SLOT(seeked(qlonglong)));
    // Players don't announce the position, and some not even a jump, so between
    // changes it's counted here and asked for now and then.
    m_ask.setSingleShot(true);
    connect(&m_ask, &QTimer::timeout, this, &Player::askPosition);
    m_since.start();
    fetch();
}

void Player::fetch() {
    QDBusMessage call = QDBusMessage::createMethodCall(m_service, Path, Properties, "GetAll");
    call << PlayerInterface;
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        const QDBusPendingReply<QVariantMap> reply = *watcher;
        watcher->deleteLater();
        if (!reply.isError())
            take(reply.value());
    });
}

void Player::askPosition() {
    QDBusMessage call = QDBusMessage::createMethodCall(m_service, Path, Properties, "Get");
    call << PlayerInterface << "Position";
    auto *watcher = new QDBusPendingCallWatcher(m_bus.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        const QDBusPendingReply<QDBusVariant> reply = *watcher;
        watcher->deleteLater();
        if (!reply.isError())
            setPosition(reply.value().variant().toDouble() / 1e6);
    });
    if (playing)
        m_ask.start(10000);
}

void Player::seeked(qlonglong position) { setPosition(position / 1e6); }

void Player::setPosition(double seconds) {
    m_position = seconds;
    m_since.start();
}

double Player::position() const { return m_position + (playing ? m_since.elapsed() / 1000. : 0); }

void Player::propertiesChanged(const QString &interface, const QVariantMap &values, const QStringList &invalidated) {
    if (interface != PlayerInterface)
        return;
    take(values);
    // Some players only say that something changed, not what to.
    if (invalidated.contains("Metadata") || invalidated.contains("PlaybackStatus"))
        fetch();
}

void Player::take(const QVariantMap &values) {
    bool started = false;
    if (values.contains("PlaybackStatus")) {
        const bool now = values["PlaybackStatus"].toString() == "Playing";
        started = now && !playing;
        setPosition(position()); // Counted on from here, or halted here.
        playing = now;
    }
    if (values.contains("Metadata")) {
        const QVariantMap metadata = qdbus_cast<QVariantMap>(values["Metadata"]);
        art = metadata["mpris:artUrl"].toString();
        length = metadata["mpris:length"].toDouble() / 1e6;
        const QString track = metadata["mpris:trackid"].value<QDBusObjectPath>().path() + metadata["xesam:title"].toString();
        if (track != m_track)
            setPosition(0);
        m_track = track;
        title = metadata["xesam:title"].toString().simplified();
        QStringList artists = metadata["xesam:artist"].toStringList();
        artists.removeDuplicates(); // Someone who also made the remix is named twice.
        artist = artists.join(", ").simplified();
    }
    if (values.contains("Position"))
        setPosition(values["Position"].toDouble() / 1e6);
    if (values.contains("PlaybackStatus") || values.contains("Metadata")) {
        m_ask.start(700); // Right after a change it can still be the old song's.
        emit changed(started);
    }
}

NowPlaying::NowPlaying(QObject *parent) : QObject(parent), m_bus(QString()) {
    m_settle.setSingleShot(true);
    connect(&m_settle, &QTimer::timeout, this, &NowPlaying::settle);
}

bool NowPlaying::isMusicPlayer(const QString &service) {
    if (!service.startsWith(Prefix))
        return false;
    // playerctld repeats whichever player was used last, a browser included.
    static const QStringList others{"chrom",   "google-chrome", "firefox", "brave", "vivaldi",       "opera",
                                    "msedge",  "microsoft-edge", "librewolf", "zen", "plasma-browser", "playerctld"};
    const QString name = service.mid(Prefix.size()).toLower();
    return std::none_of(others.begin(), others.end(), [&](const QString &other) { return name.startsWith(other); });
}

void NowPlaying::start(const QDBusConnection &bus) {
    m_bus = bus;
    if (!m_bus.isConnected())
        return;
    const QString daemon = "org.freedesktop.DBus";
    m_bus.connect(daemon, "/org/freedesktop/DBus", daemon, "NameOwnerChanged", this,
                  SLOT(ownerChanged(QString, QString, QString)));
    auto *watcher = new QDBusPendingCallWatcher(
        m_bus.asyncCall(QDBusMessage::createMethodCall(daemon, "/org/freedesktop/DBus", daemon, "ListNames")), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        const QDBusPendingReply<QStringList> reply = *watcher;
        watcher->deleteLater();
        if (!reply.isError())
            for (const QString &service : reply.value())
                add(service);
    });
}

void NowPlaying::ownerChanged(const QString &service, const QString &, const QString &after) {
    remove(service);
    if (!after.isEmpty())
        add(service);
}

void NowPlaying::add(const QString &service) {
    if (!isMusicPlayer(service) || m_players.contains(service))
        return;
    auto *player = new Player(m_bus, service, this);
    m_players[service] = player;
    m_order << player;
    connect(player, &Player::changed, this, [this, player](bool started) {
        if (started) {
            m_order.removeOne(player);
            m_order << player;
        }
        // Between two songs players stop for a moment, or send the title before
        // the artist, so wait until it has settled, and longer before letting go.
        m_settle.start(current() ? 300 : 1500);
    });
}

void NowPlaying::remove(const QString &service) {
    Player *player = m_players.take(service);
    if (!player)
        return;
    m_order.removeOne(player);
    player->deleteLater();
    m_settle.start(current() ? 300 : 1500);
}

const Player *NowPlaying::current() const {
    for (auto it = m_order.crbegin(); it != m_order.crend(); ++it)
        if ((*it)->playing && !(*it)->title.isEmpty())
            return *it;
    return nullptr;
}

void NowPlaying::settle() {
    const Player *player = current();
    if (player)
        setSong(player->title, player->artist, player->art, player->length);
    else
        setSong({}, {});
}

void NowPlaying::setSong(const QString &title, const QString &artist, const QString &art, double length) {
    if (title == m_title && artist == m_artist && art == m_art && length == m_length)
        return;
    m_title = title;
    m_artist = artist;
    m_art = art;
    m_length = length;
    m_position = 0;
    emit changed();
}

void NowPlaying::tick(qreal seconds) {
    const Player *player = current();
    m_position = player ? player->position() : m_position + seconds;
    const double target = m_length > 0 ? std::clamp(m_position / m_length, 0., 1.) : 0;
    // It moves along with the song. Whatever else is between the two, after a
    // jump or back at the start of the next song, it glides over.
    const double along = m_progress + (m_length > 0 ? seconds / m_length : 0);
    const double next = std::abs(along - target) < 1e-4 ? target : target + (along - target) * std::exp(-seconds * 4);
    if (next == m_progress)
        return;
    m_progress = next;
    emit progressChanged();
}
