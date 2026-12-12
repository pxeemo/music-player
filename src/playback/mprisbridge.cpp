#include "mprisbridge.h"

#include "library/song.h"
#include "player.h"

#include <Mpris>
#include <MprisPlayer>

#include <QCoreApplication>
#include <QDBusObjectPath>
#include <QStringList>
#include <QVariantMap>

namespace {

/// MPRIS metadata keys are spelled with the `xesam:`/`mpris:` namespaces. The
/// library ships the mapping for its enum, so asking it keeps the strings in
/// one place.
QString metadataKey(Mpris::Metadata field)
{
    return Mpris::metadataToString(field);
}

Mpris::LoopStatus loopStatusFor(Player::RepeatMode mode)
{
    switch (mode) {
    case Player::RepeatOne:
        return Mpris::Track;
    case Player::RepeatAll:
        return Mpris::Playlist;
    case Player::RepeatOff:
        break;
    }
    return Mpris::None;
}

} // namespace

MprisBridge::MprisBridge(Player *player, QObject *parent) : QObject(parent), m_player(player)
{
    m_mpris = new MprisPlayer(this);

    // The service name is the application id; MprisQt prefixes it with
    // `org.mpris.MediaPlayer2.`, so this publishes as
    // org.mpris.MediaPlayer2.karaoke.
    m_mpris->setServiceName(QStringLiteral("karaoke"));
    m_mpris->setIdentity(QStringLiteral("Karaoke"));
    m_mpris->setDesktopEntry(QStringLiteral("karaoke"));
    m_mpris->setCanQuit(true);
    m_mpris->setCanRaise(false);
    m_mpris->setCanControl(true);
    m_mpris->setMinimumRate(1.0);
    m_mpris->setMaximumRate(1.0);
    m_mpris->setRate(1.0);
    m_mpris->setSupportedUriSchemes(QStringList{QStringLiteral("file")});
    m_mpris->setSupportedMimeTypes(QStringList{
        QStringLiteral("audio/mpeg"), QStringLiteral("audio/flac"), QStringLiteral("audio/ogg"),
        QStringLiteral("audio/x-vorbis+ogg"), QStringLiteral("audio/opus"),
        QStringLiteral("audio/mp4"), QStringLiteral("audio/wav"), QStringLiteral("audio/aac")});

    connect(m_player, &Player::playingChanged, this, &MprisBridge::updateStatus);
    connect(m_player, &Player::stoppedChanged, this, &MprisBridge::updateStatus);
    connect(m_player, &Player::positionChanged, this, [this] { publishPosition(false); });
    connect(m_player, &Player::durationChanged, this, &MprisBridge::updateMetadata);
    connect(m_player, &Player::currentSongChanged, this, [this] {
        reconnectSong();
        updateMetadata();
        updateStatus();
        updateCapabilities();
        publishPosition(true);
    });
    connect(m_player, &Player::queueChanged, this, &MprisBridge::updateCapabilities);
    connect(m_player, &Player::currentIndexChanged, this, &MprisBridge::updateCapabilities);
    connect(m_player, &Player::repeatModeChanged, this, [this] {
        updateLoopStatus();
        updateCapabilities();
    });
    connect(m_player, &Player::shuffleChanged, this,
            [this] { m_mpris->setShuffle(m_player->shuffle()); });
    connect(m_player, &Player::volumeChanged, this,
            [this] { m_mpris->setVolume(m_player->volume()); });

    connect(m_mpris, &MprisPlayer::playRequested, m_player, &Player::play);
    connect(m_mpris, &MprisPlayer::pauseRequested, m_player, &Player::pause);
    connect(m_mpris, &MprisPlayer::playPauseRequested, m_player, &Player::toggle);
    connect(m_mpris, &MprisPlayer::stopRequested, m_player, &Player::stop);
    connect(m_mpris, &MprisPlayer::nextRequested, m_player, &Player::next);
    connect(m_mpris, &MprisPlayer::previousRequested, m_player, &Player::previous);
    connect(m_mpris, &MprisPlayer::seekRequested, this, [this](qlonglong offset) {
        // MPRIS speaks microseconds and seeks relative to the current position.
        seekTo(m_player->position() + double(offset) / 1000000.0);
    });
    connect(m_mpris, &MprisPlayer::setPositionRequested, this,
            [this](const QDBusObjectPath &, qlonglong position) {
                seekTo(double(position) / 1000000.0);
            });
    connect(m_mpris, &MprisPlayer::volumeRequested, m_player, &Player::setVolume);
    connect(m_mpris, &MprisPlayer::shuffleRequested, m_player, &Player::setShuffle);
    connect(m_mpris, &MprisPlayer::loopStatusRequested, this, [this](Mpris::LoopStatus status) {
        switch (status) {
        case Mpris::Track:
            m_player->setRepeatMode(Player::RepeatOne);
            break;
        case Mpris::Playlist:
            m_player->setRepeatMode(Player::RepeatAll);
            break;
        case Mpris::None:
            m_player->setRepeatMode(Player::RepeatOff);
            break;
        default:
            break;
        }
    });
    connect(m_mpris, &MprisPlayer::quitRequested, qApp, &QCoreApplication::quit);

    reconnectSong();
    updateMetadata();
    updateStatus();
    updateCapabilities();
    updateLoopStatus();
    m_mpris->setShuffle(m_player->shuffle());
    m_mpris->setVolume(m_player->volume());
    publishPosition(true);
}

void MprisBridge::reconnectSong()
{
    for (const QMetaObject::Connection &connection : m_songConnections)
        disconnect(connection);
    m_songConnections.clear();

    Song *song = m_player->currentSong();
    if (!song)
        return;

    const auto changed = [this] { updateMetadata(); };
    m_songConnections.append(connect(song, &Song::titleChanged, this, changed));
    m_songConnections.append(connect(song, &Song::artistChanged, this, changed));
    m_songConnections.append(connect(song, &Song::albumChanged, this, changed));
    m_songConnections.append(connect(song, &Song::durationChanged, this, changed));
    m_songConnections.append(connect(song, &Song::artworkChanged, this, changed));
}

void MprisBridge::updateMetadata()
{
    Song *song = m_player->currentSong();
    if (!song) {
        m_mpris->setMetadata({});
        return;
    }

    QVariantMap metadata;
    // The track id only has to be stable while the track is loaded, so a hash
    // of the file path is enough and avoids leaking pointers onto the bus.
    metadata.insert(metadataKey(Mpris::TrackId),
                    QStringLiteral("/org/karaoke/karaoke/track/%1")
                        .arg(QString::number(qHash(song->filePath()), 16)));

    QString title = song->title().trimmed();
    if (title.isEmpty())
        title = song->filePath().section(QLatin1Char('/'), -1);
    metadata.insert(metadataKey(Mpris::Title), title);

    if (!song->artist().isEmpty())
        metadata.insert(metadataKey(Mpris::Artist), QStringList{song->artist()});
    if (!song->album().isEmpty())
        metadata.insert(metadataKey(Mpris::Album), song->album());

    const qint64 length = qRound64(qMax<qreal>(0.0, effectiveDuration(song)) * 1000000.0);
    if (length > 0)
        metadata.insert(metadataKey(Mpris::Length), length);

    metadata.insert(metadataKey(Mpris::Url), song->source().toString());
    if (!song->artworkSource().isEmpty())
        metadata.insert(metadataKey(Mpris::ArtUrl), song->artworkSource().toString());

    m_mpris->setMetadata(metadata);
}

void MprisBridge::updateStatus()
{
    // Stopped and Paused are different states to a remote: the first after an
    // explicit stop or at the end of the queue, the second after a pause.
    Mpris::PlaybackStatus status = Mpris::Stopped;
    if (m_player->currentIndex() >= 0 && !m_player->stopped())
        status = m_player->playing() ? Mpris::Playing : Mpris::Paused;
    m_mpris->setPlaybackStatus(status);
}

void MprisBridge::seekTo(double seconds)
{
    const double target = qMax(0.0, seconds);
    m_player->seek(target);

    // The player publishes its new position only on the next poll. Report the
    // requested one straight away so a client that seeks and then reads the
    // position back does not see the old value.
    m_lastPosition = target;
    m_mpris->setPosition(qRound64(target * 1000000.0));
}

qreal MprisBridge::effectiveDuration(Song *song) const
{
    const qreal tagged = song ? song->duration() : 0.0;
    return tagged > 0 ? tagged : m_player->duration();
}

void MprisBridge::updateCapabilities()
{
    const int count = m_player->queueCount();
    const int index = m_player->currentIndex();
    const bool wraps = m_player->repeatMode() == Player::RepeatAll;

    m_mpris->setCanPlay(count > 0);
    m_mpris->setCanPause(count > 0);
    m_mpris->setCanSeek(count > 0);
    m_mpris->setCanGoNext(count > 0 && (index + 1 < count || wraps));
    // Previous restarts the current track when there is nowhere to go back to,
    // so it is usable as soon as something is loaded.
    m_mpris->setCanGoPrevious(count > 0);
}

void MprisBridge::updateLoopStatus()
{
    m_mpris->setLoopStatus(loopStatusFor(m_player->repeatMode()));
}

void MprisBridge::publishPosition(bool force)
{
    const double position = m_player->position();
    // The player updates its clock many times a second; MPRIS clients only
    // need a coarse Position (they interpolate), so do not flood the bus.
    if (!force && qAbs(position - m_lastPosition) < 0.5)
        return;
    m_lastPosition = position;
    m_mpris->setPosition(qRound64(position * 1000000.0));
}
