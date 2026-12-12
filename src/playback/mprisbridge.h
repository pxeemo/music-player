// mprisbridge.h - exposes the player on the session bus as an MPRIS2 player.
//
// The MprisQt library implements the D-Bus interfaces; this class is the glue
// between them and our `Player`: it publishes the current track, playback
// state and position, and forwards the remote commands (play, next, seek, ...)
// back to the player. When there is no session bus (headless runs) no bridge is
// created at all.

#pragma once

#include <QList>
#include <QMetaObject>
#include <QObject>

class Player;
class MprisPlayer;
class Song;

/// Owns one `MprisPlayer` and keeps it in step with `Player`.
class MprisBridge : public QObject {
    Q_OBJECT

  public:
    explicit MprisBridge(Player *player, QObject *parent = nullptr);

  private:
    void updateMetadata();
    void updateStatus();
    void updateCapabilities();
    void updateLoopStatus();
    void publishPosition(bool force);
    void seekTo(double seconds);
    qreal effectiveDuration(Song *song) const;
    /// Reconnects the metadata signals to the song now playing, so a tag edit
    /// picked up by the library's hot reload reaches MPRIS too.
    void reconnectSong();

    Player *m_player = nullptr;
    MprisPlayer *m_mpris = nullptr;
    QList<QMetaObject::Connection> m_songConnections;
    double m_lastPosition = -1.0;
};
