#include "library.h"

#include "trackloader.h"

#include <QDir>
#include <QDirIterator>
#include <QStandardPaths>

#include <algorithm>
#include <utility>

namespace {

int compare(const QDateTime &left, const QDateTime &right)
{
    if (left < right)
        return -1;
    if (right < left)
        return 1;
    return 0;
}

int compare(const QString &left, const QString &right)
{
    return left.compare(right, Qt::CaseInsensitive);
}

// Order two songs for a sort option. Positive means `a` sorts after `b`.
int compareSongs(const Song *a, const Song *b, MusicLibrary::SortOrder order)
{
    switch (order) {
    case MusicLibrary::ModifiedDate:
        return compare(b->modifiedTime(), a->modifiedTime()); // newest first
    case MusicLibrary::ModifiedDateReverse:
        return compare(a->modifiedTime(), b->modifiedTime());
    case MusicLibrary::AddedDate:
        return compare(b->addedTime(), a->addedTime()); // newest first
    case MusicLibrary::AddedDateReverse:
        return compare(a->addedTime(), b->addedTime());
    case MusicLibrary::Title:
        return compare(a->title(), b->title());
    case MusicLibrary::TitleReverse:
        return compare(b->title(), a->title());
    case MusicLibrary::Artist:
        return compare(a->artist(), b->artist());
    case MusicLibrary::ArtistReverse:
        return compare(b->artist(), a->artist());
    case MusicLibrary::Album:
        return compare(a->album(), b->album());
    case MusicLibrary::AlbumReverse:
        return compare(b->album(), a->album());
    }
    return 0;
}

bool matchesFilter(const Song *song, const QString &filter)
{
    return song->title().contains(filter, Qt::CaseInsensitive) ||
           song->artist().contains(filter, Qt::CaseInsensitive) ||
           song->album().contains(filter, Qt::CaseInsensitive);
}

} // namespace

MusicLibrary *MusicLibrary::s_instance = nullptr;

MusicLibrary::MusicLibrary(QObject *parent) : QObject(parent)
{
    s_instance = this;

    m_timer.setInterval(0);
    connect(&m_timer, &QTimer::timeout, this, &MusicLibrary::processChunk);

    // A download or a tag editor writes in bursts; wait for the writes to
    // settle before walking the folder again.
    m_rescanTimer.setInterval(500);
    m_rescanTimer.setSingleShot(true);
    connect(&m_rescanTimer, &QTimer::timeout, this, &MusicLibrary::scan);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, &MusicLibrary::scheduleRescan);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, &MusicLibrary::scheduleRescan);
}

void MusicLibrary::setSortOrder(SortOrder order)
{
    if (m_sortOrder == order)
        return;
    m_sortOrder = order;
    emit sortOrderChanged();
    rebuildView();
}

void MusicLibrary::setFilterText(const QString &text)
{
    if (m_filter == text)
        return;
    m_filter = text;
    emit filterTextChanged();
    rebuildView();
}

void MusicLibrary::scan()
{
    if (m_scanning) {
        // A file changed while the walk was still running. Scan once more when
        // it finishes, so the change is never missed.
        m_rescanQueued = true;
        return;
    }

    m_rescanTimer.stop();

    QString folder = QStandardPaths::writableLocation(QStandardPaths::MusicLocation);
    if (folder.isEmpty() || !QDir(folder).exists()) {
        const QString home = QDir::homePath();
        for (const QString &candidate : {home + "/mus", home + "/Music"}) {
            if (QDir(candidate).exists()) {
                folder = candidate;
                break;
            }
        }
    }
    if (folder != m_folder) {
        m_folder = folder;
        emit folderChanged();
    }

    m_pending.clear();
    m_scanPaths.clear();
    m_scanned = 0;
    // An initial scan grows the visible list as it goes. A reload keeps the old
    // list on screen and publishes once at the end, so browsing does not jump.
    m_reloading = !m_songs.isEmpty();

    // Reuse the Song objects we already have instead of replacing them: Player
    // holds raw pointers in its queue, so a reload must not delete a song that
    // is playing or waiting in it. Removed songs are dropped from the list but
    // stay alive for the same reason.
    m_songsByPath.clear();
    for (Song *song : std::as_const(m_songs))
        m_songsByPath.insert(song->filePath(), song);

    QStringList watchPaths;
    if (!folder.isEmpty()) {
        watchPaths.append(folder);
        QDirIterator dirs(folder, QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks,
                          QDirIterator::Subdirectories);
        while (dirs.hasNext())
            watchPaths.append(dirs.next());

        QDirIterator it(folder, library::audioNameFilters(), QDir::Files | QDir::NoSymLinks,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            m_pending.append(path);
            m_scanPaths.insert(path);
            watchPaths.append(path);
        }

        // A directory watch does not report in-place edits, and editing a
        // sidecar is exactly how lyrics get fixed, so watch those files too.
        QDirIterator lyrics(folder, library::lyricNameFilters(), QDir::Files | QDir::NoSymLinks,
                            QDirIterator::Subdirectories);
        while (lyrics.hasNext())
            watchPaths.append(lyrics.next());
    }
    updateWatches(watchPaths);

    m_total = m_pending.size();
    m_scanning = true;
    // Rows the scan does not touch are dropped when it ends, which is how
    // files that were deleted or moved leave the cache.
    m_cache.beginScan();
    emit progressChanged();
    emit scanningChanged();

    if (m_pending.isEmpty()) {
        finishScan();
        return;
    }
    m_timer.start();
}

void MusicLibrary::finishScan()
{
    m_timer.stop();

    // Files that disappeared leave the list at the very end, so the view keeps
    // showing the old contents while a reload is in progress.
    for (auto it = m_songs.begin(); it != m_songs.end();) {
        if (m_scanPaths.contains((*it)->filePath()))
            ++it;
        else
            it = m_songs.erase(it);
    }

    m_songsByPath.clear();
    m_pending.clear();
    m_scanPaths.clear();
    m_cache.endScan();
    m_scanning = false;
    m_reloading = false;
    rebuildView();
    emit scanningChanged();

    if (m_rescanQueued) {
        m_rescanQueued = false;
        m_rescanTimer.start();
    }
}

void MusicLibrary::processChunk()
{
    // A few files per tick keeps the UI responsive while the list fills in.
    constexpr int chunkSize = 24;
    int processed = 0;
    while (!m_pending.isEmpty() && processed < chunkSize) {
        const QString path = m_pending.takeFirst();
        Song *song = m_songsByPath.take(path);
        if (!song) {
            song = new Song(this);
            // Queued, so a broken cached document is re-read after the current
            // binding has finished, never inside it.
            connect(song, &Song::lyricsSourceBroken, this, &MusicLibrary::refreshSong,
                    Qt::QueuedConnection);
            m_songs.append(song);
        }
        library::loadTrack(path, song, &m_cache);
        ++m_scanned;
        ++processed;
    }

    emit progressChanged();

    const bool finished = m_pending.isEmpty();
    if (finished) {
        finishScan();
        return;
    }
    if (m_scanned % 240 == 0 && !m_reloading) {
        // Publish periodically so the list grows while scanning, without
        // rebuilding it once per file.
        rebuildView();
    }
}

void MusicLibrary::scheduleRescan()
{
    m_rescanTimer.start();
}

void MusicLibrary::updateWatches(const QStringList &paths)
{
    const QSet<QString> wanted(paths.begin(), paths.end());
    QStringList current = m_watcher.directories();
    current += m_watcher.files();
    const QSet<QString> watching(current.begin(), current.end());

    QStringList remove;
    for (const QString &path : std::as_const(current)) {
        if (!wanted.contains(path))
            remove.append(path);
    }
    if (!remove.isEmpty())
        m_watcher.removePaths(remove);

    QStringList add;
    for (const QString &path : paths) {
        if (!watching.contains(path))
            add.append(path);
    }
    if (!add.isEmpty())
        m_watcher.addPaths(add);
}

void MusicLibrary::refreshSong()
{
    auto *song = qobject_cast<Song *>(sender());
    if (!song || !m_songs.contains(song))
        return;
    // Past the cache: the row itself is what failed to read, so the file is
    // read again and the row replaced.
    library::loadTrack(song->filePath(), song, &m_cache, /*refresh=*/true);
}

void MusicLibrary::rebuildView()
{
    const QString filter = m_filter.trimmed();
    QList<Song *> view;
    view.reserve(m_songs.size());
    for (Song *song : m_songs) {
        if (filter.isEmpty() || matchesFilter(song, filter))
            view.append(song);
    }

    const SortOrder order = m_sortOrder;
    std::stable_sort(view.begin(), view.end(), [order](const Song *a, const Song *b) {
        const int primary = compareSongs(a, b, order);
        if (primary != 0)
            return primary < 0;
        // Stable, predictable tie-break.
        const int byTitle = compare(a->title(), b->title());
        if (byTitle != 0)
            return byTitle < 0;
        return a->filePath() < b->filePath();
    });

    m_view = view;
    emit songsChanged();
}
