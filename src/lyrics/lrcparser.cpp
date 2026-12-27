#include "lrcparser.h"

#include <QHash>
#include <QRegularExpression>
#include <QStringList>
#include <QVector>

#include <chrono>
#include <cmath>
#include <utility>

namespace lyrics {

namespace {

using Milliseconds = std::chrono::milliseconds;

// "mm:ss", "mm:ss.xx" or "mm:ss:xx". Partial seconds are scaled by their digit
// count, so ".5", ".50" and ".500" all mean 500 ms.
bool parseTimestamp(const QString &value, qint64 *out)
{
    static const QRegularExpression re(
        QStringLiteral("^\\s*(\\d{1,3}):(\\d{1,2})(?:[.:](\\d{1,3}))?\\s*$"));
    const QRegularExpressionMatch match = re.match(value);
    if (!match.hasMatch())
        return false;

    const qint64 minutes = match.captured(1).toLongLong();
    const qint64 seconds = match.captured(2).toLongLong();
    const QString fraction = match.captured(3);
    qint64 millis = 0;
    if (!fraction.isEmpty()) {
        if (fraction.size() == 1)
            millis = fraction.toLongLong() * 100;
        else if (fraction.size() == 2)
            millis = fraction.toLongLong() * 10;
        else
            millis = fraction.toLongLong();
    }
    *out = (minutes * 60 + seconds) * 1000 + millis;
    return true;
}

// Enhanced-LRC word tag: `<mm:ss.xx>`.
const QRegularExpression &wordTagRe()
{
    static const QRegularExpression re(
        QStringLiteral("<\\s*\\d{1,3}:\\d{1,2}(?:[.:]\\d{1,3})?\\s*>"));
    return re;
}

// Approximate advance width of `text` in em units. The parser has no font, so it
// cannot measure glyphs; this estimate is enough to share one tag group's
// interval by how much room each word takes instead of by raw character count:
// narrow letters and punctuation are about a third of an em, wide ones close to
// one, and scripts such as Arabic or Cyrillic average half an em per character.
double textWidthWeight(const QString &text)
{
    double weight = 0.0;

    for (const QChar character : text) {
        if (character.isSpace()) {
            weight += 0.3;
            continue;
        }
        if (character.category() == QChar::Mark_NonSpacing ||
            character.category() == QChar::Mark_Enclosing)
            continue; // a combining mark takes no room of its own

        // Full-width scripts (CJK and friends) are one em per character.
        const ushort code = character.unicode();
        if ((code >= 0x1100 && code <= 0x115F) || (code >= 0x2E80 && code <= 0xA4CF) ||
            (code >= 0xAC00 && code <= 0xD7A3) || (code >= 0xF900 && code <= 0xFAFF) ||
            (code >= 0xFE30 && code <= 0xFE6F) || (code >= 0xFF00 && code <= 0xFF60) ||
            (code >= 0xFFE0 && code <= 0xFFE6)) {
            weight += 1.0;
            continue;
        }

        switch (character.toLower().unicode()) {
        case 'i':
        case 'j':
        case 'l':
        case '.':
        case ',':
        case '\'':
        case '`':
        case '!':
        case '|':
        case ':':
        case ';':
        case '(':
        case ')':
        case '[':
        case ']':
            weight += 0.3;
            break;
        case 'f':
        case 'r':
        case 't':
            weight += 0.38;
            break;
        case 'm':
        case 'w':
            weight += 0.9;
            break;
        default:
            if (character.isUpper())
                weight += 0.66;
            else if (character.isLetterOrNumber())
                weight += 0.55;
            else
                weight += 0.5;
            break;
        }
    }

    return qMax(weight, 0.1);
}

// A line may be attributed to a singer with a leading "v1:", "v1000:", ...
// Numbers below 1000 are people, from 1000 up are groups (Apple's numbering).
// Extracts the number and removes the prefix.
int takeVocalist(QString &text)
{
    static const QRegularExpression re(QStringLiteral("^\\s*v(\\d+)\\s*:\\s*"),
                                       QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = re.match(text);
    if (!match.hasMatch())
        return -1;
    text.remove(0, match.capturedLength(0));
    return match.captured(1).toInt();
}

// Background vocals are written as "[bg: ...]" blocks: trailing after the main
// line, or alone on a line with no timestamp at all. Extracts and removes them.
QVector<QString> takeBackgrounds(QString &text)
{
    static const QRegularExpression re(QStringLiteral("\\[\\s*bg\\s*:\\s*(.*?)\\]"),
                                       QRegularExpression::CaseInsensitiveOption |
                                           QRegularExpression::DotMatchesEverythingOption);
    QVector<QString> backgrounds;
    QRegularExpressionMatchIterator it = re.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        const QString content = match.captured(1).trimmed();
        if (!content.isEmpty())
            backgrounds.append(content);
    }
    text.remove(re);
    return backgrounds;
}

// Removes enhanced-LRC `<mm:ss.xx>` tags so the text reads plainly.
QString stripWordTags(QString text)
{
    text.remove(wordTagRe());
    static const QRegularExpression spaces(QStringLiteral("[ \\t]+"));
    text.replace(spaces, QStringLiteral(" "));
    return text.trimmed();
}

struct Fragment {
    QString text;
    qint64 start = -1;
    qint64 end = -1;
    bool newWord = false;
};

// The text between two `<mm:ss.xx>` tags. A tag group is one sung span: any
// words inside it share the interval between the opening and closing tags.
struct Segment {
    qint64 start = -1;
    qint64 end = -1;
    QVector<int> fragments;
};

// Parses enhanced-LRC word fragments into `vocal.words`. `<mm:ss.xx>` tags mark
// a boundary: they close one segment and open the next. Fragments with no
// whitespace between them are syllables of one word (the tags are removed, so
// scripts that join - Arabic, Persian - stay connected); whitespace starts a new
// word. Several words may sit in one tag group, and their interval is shared
// between them so the sweep crosses every word instead of stopping at the first.
// Returns the vocal's end in ms, or -1 when no tag gives it a span.
qint64 parseWords(Vocal &vocal, const QString &text, qint64 lineStart, qint64 fallbackEnd,
                  qint64 offset)
{
    static const QRegularExpression tokenRe(
        QStringLiteral("(\\s*)(<\\s*\\d{1,3}:\\d{1,2}(?:[.:]\\d{1,3})?\\s*>|[^\\s<]+)"));
    static const QRegularExpression tagRe(QStringLiteral("^<\\s*(.*?)\\s*>$"));

    QVector<Fragment> fragments;
    QVector<Segment> segments;
    qint64 segmentStart = lineStart;
    qint64 lastTag = -1;
    bool haveSegment = false;
    bool newWord = true;

    QRegularExpressionMatchIterator it = tokenRe.globalMatch(text);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        const bool hadSpace = !match.captured(1).isEmpty();
        const QString token = match.captured(2);

        if (token.startsWith(QLatin1Char('<'))) {
            const QRegularExpressionMatch tagMatch = tagRe.match(token);
            qint64 parsed = 0;
            if (!tagMatch.hasMatch() || !parseTimestamp(tagMatch.captured(1), &parsed))
                continue;
            const qint64 time = qMax<qint64>(0, parsed - offset);
            // A tag closes the segment it ends and opens the next one. A tag
            // surrounded by whitespace also starts a new word; one glued to the
            // text only marks a syllable boundary.
            if (haveSegment) {
                segments.last().end = time;
                haveSegment = false;
            }
            segmentStart = time;
            lastTag = time;
            newWord = newWord || hadSpace;
            continue;
        }

        if (!haveSegment) {
            segments.append(Segment{segmentStart, -1, {}});
            haveSegment = true;
        }

        Fragment fragment;
        fragment.text = token;
        fragment.newWord = newWord || hadSpace || fragments.isEmpty();
        fragments.append(fragment);
        segments.last().fragments.append(fragments.size() - 1);
        newWord = false;
    }

    if (fragments.isEmpty() || lastTag < 0)
        return -1;

    // A segment normally ends where the next tag starts. The last one may run
    // to the caller's fallback (the next line); with nothing to go on it keeps
    // a zero length rather than inventing one.
    for (qsizetype i = 0; i < segments.size(); ++i) {
        Segment &segment = segments[i];
        if (segment.end < 0) {
            if (i + 1 < segments.size())
                segment.end = segments[i + 1].start;
            else if (fallbackEnd > segment.start)
                segment.end = fallbackEnd;
            else
                segment.end = segment.start;
        }
        if (segment.start < 0)
            segment.start = segment.end;
        if (segment.end < segment.start)
            segment.end = segment.start;
    }

    // Spread a segment's interval over the words inside it, in proportion to
    // how much room each one takes. `<00:05.00>persian before english<00:06.60>`
    // therefore sweeps across all three words instead of giving the whole
    // interval to the first one and leaving the rest with zero length.
    for (Segment &segment : segments) {
        double totalWeight = 0.0;
        for (int index : std::as_const(segment.fragments))
            totalWeight += textWidthWeight(fragments[index].text);
        if (totalWeight <= 0.0)
            totalWeight = 1.0;

        const qint64 duration = qMax<qint64>(0, segment.end - segment.start);
        qint64 cursor = segment.start;
        double weight = 0.0;
        for (int index : std::as_const(segment.fragments)) {
            Fragment &fragment = fragments[index];
            weight += textWidthWeight(fragment.text);
            qint64 end =
                segment.start + qint64(std::llround(double(duration) * weight / totalWeight));
            if (end < cursor)
                end = cursor;
            fragment.start = cursor;
            fragment.end = end;
            cursor = end;
        }
        if (!segment.fragments.isEmpty())
            fragments[segment.fragments.last()].end = segment.end;
    }

    // Join fragments into words: whitespace starts a new word, a tag without
    // whitespace keeps the fragment attached (a syllable).
    struct WordBuild {
        QString text;
        QVector<int> parts;
    };

    QVector<WordBuild> words;
    for (qsizetype i = 0; i < fragments.size(); ++i) {
        const Fragment &fragment = fragments[i];
        if (words.isEmpty() || fragment.newWord)
            words.append(WordBuild{});
        words.last().text += fragment.text;
        words.last().parts.append(i);
    }

    qint64 effectiveEnd = lineStart;
    vocal.words.reserve(vocal.words.size() + words.size());
    for (const WordBuild &build : words) {
        const Fragment &first = fragments[build.parts.first()];
        const Fragment &last = fragments[build.parts.last()];
        qint64 start = first.start;
        qint64 end = last.end;
        if (start < 0)
            start = lineStart >= 0 ? lineStart : 0;
        if (end < start)
            end = start;

        Word word;
        word.text = build.text;
        word.timing = Timing{Milliseconds(start), Milliseconds(end)};
        if (build.parts.size() > 1) {
            word.syllables.reserve(build.parts.size());
            for (int index : std::as_const(build.parts)) {
                const Fragment &part = fragments[index];
                Syllable syllable;
                syllable.text = part.text;
                const qint64 partStart = part.start >= 0 ? part.start : start;
                const qint64 partEnd = qMax(part.end, partStart);
                syllable.timing = Timing{Milliseconds(partStart), Milliseconds(partEnd)};
                word.syllables.push_back(std::move(syllable));
            }
        }
        effectiveEnd = qMax(effectiveEnd, end);
        vocal.words.push_back(std::move(word));
    }

    return effectiveEnd;
}

// Builds one vocal (the line, or one background) from its text and the line's
// timing context. Word tags, when present, give the vocal its own span.
Vocal buildVocal(const QString &text, qint64 lineStart, qint64 fallbackEnd, qint64 offset)
{
    Vocal vocal;
    vocal.text = stripWordTags(text);

    const qint64 parsedEnd = parseWords(vocal, text, lineStart, fallbackEnd, offset);

    qint64 start = lineStart;
    if (!vocal.words.empty() && vocal.words.front().timing)
        start = static_cast<qint64>(vocal.words.front().timing->start.count());
    if (start < 0)
        start = 0;

    const qint64 end = parsedEnd >= 0 ? parsedEnd : fallbackEnd;

    Timing timing;
    timing.start = Milliseconds(start);
    if (end >= start)
        timing.end = Milliseconds(end);
    vocal.timing = timing;
    return vocal;
}

} // namespace

QString LrcParser::formatName() const
{
    return QStringLiteral("lrc");
}

bool LrcParser::looksLikeLrc(const QString &text)
{
    static const QRegularExpression re(
        QStringLiteral("\\[\\s*\\d{1,3}:\\d{1,2}(?:[.:]\\d{1,3})?\\s*\\]"));
    return re.match(text).hasMatch();
}

ParseResult LrcParser::parse(const QByteArray &data) const
{
    if (data.isEmpty())
        return {std::nullopt, QStringLiteral("empty input")};

    Lyrics document;
    const QString content = QString::fromUtf8(data);

    // An entry as written: one source line, possibly carrying several
    // timestamps. Consecutive entries with the same timestamps are an original
    // line followed by its translation, the convention enhanced LRC tools use
    // when they emit the translation on a second line at the same time.
    struct Entry {
        QVector<qint64> times;
        QString text;
        int vocalist; // -1 when unattributed
        QVector<QString> backgrounds;
    };
    struct Pending {
        qint64 start; // -1 when the line has no timestamp
        QString text;
        int vocalist; // -1 when unattributed
        QVector<QString> backgrounds;
        QVector<QString> translations;
    };
    QVector<Entry> entries;
    qint64 offset = 0;
    int timedLines = 0;

    const QStringList rawLines = content.split(QLatin1Char('\n'));
    for (QString line : rawLines) {
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);
        line = line.trimmed();
        if (line.isEmpty())
            continue;

        QVector<qint64> times;
        QString text = line;

        // Consume every leading `[...]` tag: timestamps and metadata alike. A
        // `[bg: ...]` block only looks like a tag - it is a background vocal,
        // possibly the whole line, so it is left for `takeBackgrounds` below.
        static const QRegularExpression bgTagRe(QStringLiteral("^\\s*bg\\s*:"),
                                                QRegularExpression::CaseInsensitiveOption);
        while (text.startsWith(QLatin1Char('['))) {
            const int close = text.indexOf(QLatin1Char(']'));
            if (close < 0)
                break;
            const QString tag = text.mid(1, close - 1).trimmed();
            if (bgTagRe.match(tag).hasMatch())
                break;
            text = text.mid(close + 1);
            if (tag.isEmpty())
                continue;

            qint64 ms = 0;
            if (parseTimestamp(tag, &ms)) {
                times.append(ms);
                continue;
            }
            const int colon = tag.indexOf(QLatin1Char(':'));
            if (colon <= 0)
                continue;
            const QString key = tag.left(colon).trimmed().toLower();
            const QString value = tag.mid(colon + 1).trimmed();
            if (key == QLatin1String("offset")) {
                // The value moves the lyrics, not the clock: positive makes
                // them appear sooner, negative later. It is subtracted from
                // every timestamp below.
                bool ok = false;
                const qint64 parsed = value.toLongLong(&ok);
                if (ok)
                    offset = parsed;
            } else if (key == QLatin1String("ti")) {
                if (document.metadata().title.isEmpty())
                    document.metadata().title = value;
            } else if (key == QLatin1String("ar")) {
                if (document.metadata().artist.isEmpty())
                    document.metadata().artist = value;
            } else if (key == QLatin1String("al")) {
                if (document.metadata().album.isEmpty())
                    document.metadata().album = value;
            }
        }

        const int vocalist = takeVocalist(text);
        const QVector<QString> backgrounds = takeBackgrounds(text);
        text = text.trimmed();

        // A line with no words of its own can still carry a background.
        if (text.isEmpty() && backgrounds.isEmpty())
            continue;

        if (!times.isEmpty())
            ++timedLines;
        entries.append(Entry{times, text, vocalist, backgrounds});
    }

    if (timedLines == 0)
        return {std::nullopt, QStringLiteral("no timestamped lines")};

    // Fold each original line and the translation lines that follow it at the
    // same timestamps into one pending line. A translation inherits its
    // original's timing, so it never becomes a line of its own (which would
    // also cut the original's active window off at its own start).
    QVector<Pending> pending;
    for (qsizetype i = 0; i < entries.size(); ++i) {
        const Entry &entry = entries[i];
        QVector<QString> translations;
        if (!entry.times.isEmpty()) {
            while (i + 1 < entries.size() && entries[i + 1].times == entry.times) {
                const Entry &next = entries[++i];
                const QString translation = stripWordTags(next.text);
                if (!translation.isEmpty())
                    translations.append(translation);
            }
        }
        if (entry.times.isEmpty()) {
            pending.append(Pending{-1, entry.text, entry.vocalist, entry.backgrounds, {}});
        } else {
            for (qint64 time : entry.times)
                pending.append(
                    Pending{time, entry.text, entry.vocalist, entry.backgrounds, translations});
        }
    }

    // Agents are shared, so lines attributed to the same `vN` get the same id.
    QHash<int, Id> agents;
    const auto agentFor = [&](int number) -> Id {
        if (number < 0)
            return InvalidId;
        const auto existing = agents.constFind(number);
        if (existing != agents.constEnd())
            return existing.value();
        const AgentType type = number >= 1000 ? AgentType::Group : AgentType::Person;
        const Id id = document.addAgent(type, QStringLiteral("v") + QString::number(number));
        agents.insert(number, id);
        return id;
    };

    for (Pending &item : pending) {
        if (item.start >= 0)
            item.start = qMax<qint64>(0, item.start - offset);
    }

    for (qsizetype i = 0; i < pending.size(); ++i) {
        const Pending &item = pending[i];
        Line &line = document.addLine();

        // A line lasts until the next timed line, unless its own word tags give
        // an earlier end.
        qint64 nextStart = -1;
        for (qsizetype j = i + 1; j < pending.size(); ++j) {
            if (pending[j].start >= 0) {
                nextStart = pending[j].start;
                break;
            }
        }

        if (item.start < 0) {
            // An untimed line keeps its text (and any backgrounds) as plain
            // rows. A background written on a line of its own has no timestamp
            // either, so its word tags are what time it.
            line.mainVocal.agentId = agentFor(item.vocalist);
            line.mainVocal.text = stripWordTags(item.text);
            for (const QString &background : item.backgrounds) {
                Vocal vocal = buildVocal(background, -1, nextStart, offset);
                if (vocal.words.empty())
                    vocal.timing = std::nullopt; // no word tags, nothing to sync
                vocal.agentId = line.mainVocal.agentId;
                line.backgrounds.push_back(std::move(vocal));
            }
            continue;
        }

        line.mainVocal = buildVocal(item.text, item.start, nextStart, offset);
        line.mainVocal.agentId = agentFor(item.vocalist);

        for (const QString &translationText : item.translations) {
            Translation translation;
            translation.text = translationText;
            translation.sourceLineId = line.id();
            line.translations.push_back(std::move(translation));
        }

        for (const QString &background : item.backgrounds) {
            Vocal vocal = buildVocal(background, item.start, nextStart, offset);
            vocal.agentId = line.mainVocal.agentId;
            line.backgrounds.push_back(std::move(vocal));
        }
    }

    return {std::move(document), {}};
}

} // namespace lyrics
