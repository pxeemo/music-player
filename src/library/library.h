// library.h - scans the music folder and owns every Song it finds.
//
// The master list is kept in scan order; `songs` (and `songList`) expose a
// filtered, sorted view over it, so the UI and the play queue always agree on
// the visible order. Scanning runs off the event loop a chunk at a time.
// Reading a single file's tags/cover/lyrics is library::loadTrack()'s job.
//
// A scan does not re-read what it has already read: loadTrack() is handed the
// SQLite cache, which returns a file's row while the file is still the one that
// row was written from, and beginScan()/endScan() drop the rows of files that
// have gone away.
//
// The music folder is watched while the library is open: directory and file
// events are debounced into a rescan, so downloads and edited tags/lyrics show
// up without restarting. A rescan reuses the Song objects it already has, which
// keeps the player's raw queue pointers valid.

#pragma once

#include "librarycache.h"
#include "song.h"

#include <QFileSystemWatcher>
#include <QHash>
#include <QList>
#include <QObject>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QtQml/qqmllist.h> // QQmlListProperty
#include <QtQml/qqmlregistration.h>

class MusicLibrary : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QQmlListProperty<Song> songs READ songs NOTIFY songsChanged)
    Q_PROPERTY(int count READ count NOTIFY songsChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(int scanned READ scanned NOTIFY progressChanged)
    Q_PROPERTY(int total READ total NOTIFY progressChanged)
    Q_PROPERTY(QString folder READ folder NOTIFY folderChanged)
    Q_PROPERTY(SortOrder sortOrder READ sortOrder WRITE setSortOrder NOTIFY sortOrderChanged)
    Q_PROPERTY(QString filterText READ filterText WRITE setFilterText NOTIFY filterTextChanged)

  public:
    /// Sort options and their reverses. Date orders list newest first; text
    /// orders are A-Z; the `...Reverse` values flip that.
    enum SortOrder {
        ModifiedDate,
        ModifiedDateReverse,
        AddedDate,
        AddedDateReverse,
        Title,
        TitleReverse,
        Artist,
        ArtistReverse,
        Album,
        AlbumReverse,
    };
    Q_ENUM(SortOrder)

    explicit MusicLibrary(QObject *parent = nullptr);

    /// The single QML singleton instance, for C++ code that needs it.
    static MusicLibrary *instance() { return s_instance; }

    QQmlListProperty<Song> songs() { return QQmlListProperty<Song>(this, &m_view); }
    int count() const { return m_view.size(); }
    bool scanning() const { return m_scanning; }
    int scanned() const { return m_scanned; }
    int total() const { return m_total; }
    QString folder() const { return m_folder; }

    SortOrder sortOrder() const { return m_sortOrder; }
    void setSortOrder(SortOrder order);

    QString filterText() const { return m_filter; }
    void setFilterText(const QString &text);

    /// The filtered, sorted list. The play queue is built from this.
    const QList<Song *> &songList() const { return m_view; }

    /// Clears the library and rescans the music folder.
    Q_INVOKABLE void scan();

  signals:
    void songsChanged();
    void scanningChanged();
    void progressChanged();
    void folderChanged();
    void sortOrderChanged();
    void filterTextChanged();

  private:
    void processChunk();
    /// Finishes the current scan: drops songs whose files are gone, closes the
    /// cache sweep and starts a queued rescan if one arrived mid-scan.
    void finishScan();
    void rebuildView();
    /// Re-reads a song whose cached lyrics did not read back (see
    /// `Song::lyricsSourceBroken`), replacing the broken row.
    void refreshSong();
    /// Points the file system watcher at exactly `paths`.
    void updateWatches(const QStringList &paths);
    /// Debounces a burst of file system events into one rescan.
    void scheduleRescan();

    static MusicLibrary *s_instance;

    QList<Song *> m_songs; // master list, in scan order
    QList<Song *> m_view;  // filtered + sorted
    QString m_filter;
    SortOrder m_sortOrder = ModifiedDate;
    QStringList m_pending;
    QHash<QString, Song *> m_songsByPath; // existing songs, reused by the scan
    QSet<QString> m_scanPaths;            // every file this scan found
    QString m_folder;
    QTimer m_timer;
    QTimer m_rescanTimer;
    QFileSystemWatcher m_watcher;
    library::LibraryCache m_cache; // rows still valid from the last scan
    int m_scanned = 0;
    int m_total = 0;
    bool m_scanning = false;
    bool m_reloading = false;
    bool m_rescanQueued = false;
};
