#include "song.h"

#include "lyrics/lyricsserializer.h"

#include <QImage>
#include <QImageReader>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

namespace {

constexpr int PaletteSize = 5;

struct ColorSample {
    double r = 0.0;
    double g = 0.0;
    double b = 0.0;
    double weight = 0.0;
};

double squaredDistance(const ColorSample &a, const std::array<double, 3> &b)
{
    const double dr = a.r - b[0];
    const double dg = a.g - b[1];
    const double db = a.b - b[2];
    return dr * dr + dg * dg + db * db;
}

// Weighted k-means over a downscaled cover. Every pixel counts by area, so the
// resulting colours and their weights mirror the artwork: a mostly black cover
// yields a heavily weighted black plus small accent colours, while a bright
// cover keeps its bright base.
QList<QColor> extractPalette(const QUrl &source, QList<qreal> *weights)
{
    if (source.isEmpty())
        return {};

    const QString path = source.isLocalFile() ? source.toLocalFile() : source.toString();
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize original = reader.size();
    if (original.isValid()) {
        const QSize scaled = original.scaled(QSize(64, 64), Qt::KeepAspectRatio);
        if (!scaled.isEmpty())
            reader.setScaledSize(scaled);
    }
    QImage image = reader.read();
    if (image.isNull())
        return {};
    if (image.format() != QImage::Format_RGB32 && image.format() != QImage::Format_ARGB32)
        image = image.convertToFormat(QImage::Format_ARGB32);

    struct Bucket {
        double weight = 0.0;
        double r = 0.0;
        double g = 0.0;
        double b = 0.0;
    };
    // 4 bits per channel keeps the k-means sample set small while still
    // preserving how much of the cover each colour family occupies.
    std::array<Bucket, 16 * 16 * 16> buckets{};
    for (int y = 0; y < image.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const QRgb pixel = line[x];
            if (qAlpha(pixel) < 128)
                continue;
            const int r = qRed(pixel);
            const int g = qGreen(pixel);
            const int b = qBlue(pixel);
            const int index = ((r >> 4) << 8) | ((g >> 4) << 4) | (b >> 4);
            Bucket &bucket = buckets[index];
            bucket.weight += 1.0;
            bucket.r += r;
            bucket.g += g;
            bucket.b += b;
        }
    }

    std::vector<ColorSample> samples;
    samples.reserve(buckets.size());
    double totalWeight = 0.0;
    for (const Bucket &bucket : buckets) {
        if (bucket.weight <= 0.0)
            continue;
        samples.push_back({bucket.r / bucket.weight, bucket.g / bucket.weight,
                           bucket.b / bucket.weight, bucket.weight});
        totalWeight += bucket.weight;
    }
    if (samples.empty() || totalWeight <= 0.0)
        return {};

    // Deterministic weighted k-means++ seeding: the dominant colour goes
    // first, then colours far from the ones already chosen, biased towards
    // large areas so a stray speck cannot claim a whole slot.
    std::vector<std::array<double, 3>> centers;
    std::vector<bool> isCenter(samples.size(), false);
    centers.reserve(PaletteSize);
    for (int k = 0; k < PaletteSize; ++k) {
        size_t best = 0;
        double bestScore = -1.0;
        for (size_t i = 0; i < samples.size(); ++i) {
            if (isCenter[i])
                continue;
            double score = samples[i].weight;
            if (k > 0) {
                double nearest = std::numeric_limits<double>::max();
                for (const auto &center : centers)
                    nearest = std::min(nearest, squaredDistance(samples[i], center));
                score *= nearest;
            }
            if (score > bestScore) {
                bestScore = score;
                best = i;
            }
        }
        isCenter[best] = true;
        centers.push_back({samples[best].r, samples[best].g, samples[best].b});
    }

    std::vector<double> clusterWeights(PaletteSize, 0.0);
    auto assign = [&]() {
        std::vector<double> sumR(PaletteSize, 0.0);
        std::vector<double> sumG(PaletteSize, 0.0);
        std::vector<double> sumB(PaletteSize, 0.0);
        std::fill(clusterWeights.begin(), clusterWeights.end(), 0.0);
        for (const ColorSample &sample : samples) {
            int nearestIndex = 0;
            double nearestDistance = squaredDistance(sample, centers[0]);
            for (int k = 1; k < PaletteSize; ++k) {
                const double distance = squaredDistance(sample, centers[k]);
                if (distance < nearestDistance) {
                    nearestDistance = distance;
                    nearestIndex = k;
                }
            }
            clusterWeights[size_t(nearestIndex)] += sample.weight;
            sumR[size_t(nearestIndex)] += sample.r * sample.weight;
            sumG[size_t(nearestIndex)] += sample.g * sample.weight;
            sumB[size_t(nearestIndex)] += sample.b * sample.weight;
        }

        bool moved = false;
        for (int k = 0; k < PaletteSize; ++k) {
            const size_t index = size_t(k);
            if (clusterWeights[index] <= 0.0)
                continue;
            const std::array<double, 3> next = {sumR[index] / clusterWeights[index],
                                                sumG[index] / clusterWeights[index],
                                                sumB[index] / clusterWeights[index]};
            for (int c = 0; c < 3; ++c) {
                if (std::abs(next[size_t(c)] - centers[index][size_t(c)]) > 0.05)
                    moved = true;
            }
            centers[index] = next;
        }
        return moved;
    };

    for (int iteration = 0; iteration < 12; ++iteration) {
        if (!assign())
            break;
    }
    assign(); // settle cluster weights against the final centres

    struct Cluster {
        QColor color;
        double weight;
    };
    std::vector<Cluster> clusters;
    clusters.reserve(PaletteSize);
    for (int k = 0; k < PaletteSize; ++k) {
        const size_t index = size_t(k);
        if (clusterWeights[index] <= 0.0)
            continue;
        clusters.push_back(
            {QColor::fromRgbF(float(centers[index][0] / 255.0), float(centers[index][1] / 255.0),
                              float(centers[index][2] / 255.0)),
             clusterWeights[index] / totalWeight});
    }
    std::sort(clusters.begin(), clusters.end(),
              [](const Cluster &a, const Cluster &b) { return a.weight > b.weight; });

    QList<QColor> palette;
    QList<qreal> paletteWeights;
    for (const Cluster &cluster : clusters) {
        palette.append(cluster.color);
        paletteWeights.append(cluster.weight);
    }
    // Always hand back five slots; empty ones get zero weight so the shader
    // does not invent colour the cover never had.
    while (palette.size() < PaletteSize) {
        palette.append(clusters.empty() ? QColor(Qt::black) : clusters.front().color);
        paletteWeights.append(0.0);
    }
    if (weights)
        *weights = paletteWeights;
    return palette;
}

} // namespace

Song::Song(QObject *parent) : QObject(parent) {}

void Song::applyPending()
{
    if (!m_document)
        m_document = new LyricsDocument(this);

    if (!m_pendingJson.isEmpty()) {
        const QByteArray json = std::move(m_pendingJson);
        m_pendingJson = QByteArray();
        // The library rescans on file-system changes and hands back the same
        // cached bytes for a file that did not change. Rebuilding identical
        // rows would restart the live lyric animations for no reason.
        if (json == m_appliedJson)
            return;
        if (std::optional<lyrics::Lyrics> parsed = lyrics::fromJson(json)) {
            m_appliedJson = json;
            m_document->setLyrics(std::move(*parsed));
        } else {
            emit lyricsSourceBroken(); // the library re-reads the file
        }
        return;
    }
    if (m_pendingFromLyrics) {
        m_pendingFromLyrics = false;
        m_document->setLyrics(std::move(m_pendingLyrics));
    }
}

LyricsDocument *Song::document()
{
    applyPending();
    return m_document;
}

void Song::setLyricsDocument(lyrics::Lyrics &&document)
{
    m_pendingJson = QByteArray();
    m_pendingLyrics = std::move(document);
    m_pendingFromLyrics = true;
    m_appliedJson.clear(); // a freshly parsed document supersedes any cached JSON
    if (m_document)
        applyPending(); // already showing: publish the new rows at once
}

void Song::setLyricsJson(const QByteArray &json)
{
    m_pendingJson = json;
    m_pendingFromLyrics = false;
    if (m_document)
        applyPending();
}

void Song::setFilePath(const QString &path)
{
    if (m_filePath == path)
        return;
    m_filePath = path;
    emit filePathChanged();
}

void Song::setTitle(const QString &title)
{
    if (m_title == title)
        return;
    m_title = title;
    emit titleChanged();
    emit colorsChanged();
}

void Song::setArtist(const QString &artist)
{
    if (m_artist == artist)
        return;
    m_artist = artist;
    emit artistChanged();
    emit colorsChanged();
}

void Song::setAlbum(const QString &album)
{
    if (m_album == album)
        return;
    m_album = album;
    emit albumChanged();
}

void Song::setDuration(qreal duration)
{
    if (qFuzzyCompare(m_duration, duration))
        return;
    m_duration = duration;
    emit durationChanged();
}

void Song::setArtworkSource(const QUrl &source)
{
    if (m_artworkSource == source)
        return;
    m_artworkSource = source;
    // The palette is derived from the cover, so it has to be read again.
    m_palette.clear();
    m_paletteReady = false;
    emit artworkChanged();
    emit colorsChanged();
}

QColor Song::colorA() const
{
    const uint hash = qHash(m_title + m_artist);
    return QColor::fromHsv(int(hash % 360), 150, 225);
}

QColor Song::colorB() const
{
    const uint hash = qHash(m_artist + m_title);
    return QColor::fromHsv(int((hash / 360 + 45) % 360), 190, 120);
}

QList<QColor> Song::palette() const
{
    if (m_paletteReady)
        return m_palette;

    QList<qreal> weights;
    m_palette = extractPalette(m_artworkSource, &weights);

    if (m_palette.isEmpty()) {
        // No usable cover: a deterministic range around the track's hash hue.
        const uint hash = qHash(m_title + m_artist);
        const int hue = int(hash % 360);
        m_palette = {
            colorA(),
            colorB(),
            QColor::fromHsv((hue + 120) % 360, 170, 190),
            QColor::fromHsv((hue + 200) % 360, 165, 150),
            QColor::fromHsv((hue + 290) % 360, 190, 175),
        };
        weights = {0.30, 0.25, 0.20, 0.15, 0.10};
    }
    m_paletteWeights = weights;

    m_paletteReady = true;
    return m_palette;
}

QList<qreal> Song::paletteWeights() const
{
    palette();
    return m_paletteWeights;
}
