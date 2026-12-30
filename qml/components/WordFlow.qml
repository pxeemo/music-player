import QtQuick

// Lays out its children as words on rows: `wordSpacing` between words,
// `lineSpacing` between rows, aligned by `horizontalAlignment`, optionally
// reading right to left.
//
// An item that declares `property bool continues: true` is a syllable of the
// word before it rather than a word of its own: it is drawn flush against that
// item, with no `wordSpacing`, and never starts a row. Items without the
// property are treated as words. A row break never splits a word - the whole
// chain moves down together - unless the word alone is wider than the row.
//
// Items in a row sit on a shared baseline (`Item.baselineOffset`) rather than
// sharing the top of their box: a glyph that comes from a fallback font grows
// the line box, and aligning by the box would push that item's text down.
Item {
    id: root

    default property alias content: contentItem.data

    property real wordSpacing: 8
    property real lineSpacing: 0
    property bool rtl: false
    property int horizontalAlignment: Text.AlignLeft

    implicitHeight: contentHeight
    property real contentHeight: 0

    Item {
        id: contentItem

        anchors.fill: parent

        // Children come and go with the model, so re-layout when they do.
        onChildrenChanged: scheduleLayout()
    }

    function scheduleLayout() {
        Qt.callLater(relayout)
    }

    function lineStartX(lineWidth) {
        if (horizontalAlignment === Text.AlignHCenter)
            return (width - lineWidth) / 2

        if (horizontalAlignment === Text.AlignRight)
            return width - lineWidth

        return 0
    }

    // Laid-out width of an item: the width it is actually drawn at, so the
    // reading-order rects painted over it stay in step.
    function itemWidth(item) {
        return item.width > 0 ? item.width : item.implicitWidth
    }

    // Gap before an item: nothing when it continues the item before it (a
    // syllable of the same word), `wordSpacing` when it starts a new word.
    function gapBefore(item) {
        return item.continues === true ? 0 : wordSpacing
    }

    // Reading direction of one item. A word that carries its own
    // `fragmentRtl` keeps its script's direction even when the line as a whole
    // reads the other way; without it the line's direction applies.
    function itemRtl(item) {
        return item.fragmentRtl === undefined ? rtl : item.fragmentRtl
    }

    // Reorders one wrapped row into visual left-to-right order. This is the
    // Unicode bidi algorithm at word granularity: a word in the line's own
    // direction sits at level 0, one in the opposite direction at level 1, and
    // contiguous runs are reversed from the highest level down to the lowest
    // odd level. An English phrase inside a Persian line therefore keeps its
    // English word order instead of being mirrored word by word.
    function visualItems(items) {
        if (items.length < 2)
            return items.slice()

        var baseLevel = rtl ? 1 : 0
        var entries = []

        for (var i = 0; i < items.length; ++i) {
            var level = itemRtl(items[i]) === rtl ? baseLevel : baseLevel + 1
            entries.push({ item: items[i], level: level })
        }

        for (var level = baseLevel + 1; level >= 1; --level) {
            var start = 0

            while (start < entries.length) {
                if (entries[start].level < level) {
                    ++start
                    continue
                }

                var end = start

                while (end + 1 < entries.length && entries[end + 1].level >= level)
                    ++end

                for (var a = start, b = end; a < b; ++a, --b) {
                    var swap = entries[a]
                    entries[a] = entries[b]
                    entries[b] = swap
                }

                start = end + 1
            }
        }

        var visual = []

        for (var k = 0; k < entries.length; ++k)
            visual.push(entries[k].item)

        return visual
    }

    // Gap between two neighbouring items in display order. The two syllables of
    // one word stay flush whichever side the `continues` marker ends up on;
    // two different words keep `wordSpacing` even right after a syllable. The
    // reading order is what says which items belong together - in an RTL row
    // the displayed left item is the one that carries `continues`.
    function gapBetween(left, right, readingItems) {
        for (var i = 0; i + 1 < readingItems.length; ++i) {
            if (readingItems[i + 1].continues !== true)
                continue;
            if ((readingItems[i] === left && readingItems[i + 1] === right)
                || (readingItems[i] === right && readingItems[i + 1] === left))
                return 0
        }
        return wordSpacing
    }

    function relayout() {
        if (width <= 0)
            return

        var items = contentItem.children.filter(function(item) {
            return item.visible && item.implicitWidth > 0
        })

        var lines = []
        var line = []
        var lineWidth = 0

        function pushLine() {
            lines.push({
                items: line,
                width: lineWidth
            })

            line = []
            lineWidth = 0
        }

        // Build lines
        for (var i = 0; i < items.length; ) {
            var item = items[i]

            // Find the complete continues chain starting at this item.
            var chain = [item]
            var chainWidth = itemWidth(item)

            var j = i + 1
            while (j < items.length && items[j].continues === true) {
                chain.push(items[j])
                chainWidth += itemWidth(items[j])

                ++j
            }

            var gap = line.length > 0 ? gapBefore(item) : 0

            // The whole chain moves to the next line.
            if (line.length > 0 && lineWidth + gap + chainWidth > width) {
                pushLine()
                gap = 0
            }

            if (chainWidth <= width) {
                // Add the entire chain to this line.
                for (var k = 0; k < chain.length; ++k) {
                    if (k === 0 && line.length > 0)
                        lineWidth += gap

                    line.push(chain[k])
                    lineWidth += itemWidth(chain[k])
                }
            } else {
                // A single word wider than a row on its own: breaking it is
                // the only way to keep it inside the row.
                for (var m = 0; m < chain.length; ++m) {
                    var wideItem = chain[m]

                    if (line.length > 0 && lineWidth + itemWidth(wideItem) > width)
                        pushLine()

                    line.push(wideItem)
                    lineWidth += itemWidth(wideItem)
                }
            }

            i = j
        }

        // Last line
        if (line.length > 0) {
            lines.push({
                items: line,
                width: lineWidth
            })
        }

        // Position lines
        var y = 0

        for (var l = 0; l < lines.length; ++l) {
            var current = lines[l]
            var startX = lineStartX(current.width)

            // The highest baseline in the row: every item is placed so that its
            // own baseline lands on it, so a fragment whose box grew (a glyph
            // from a fallback font) is not pushed down.
            var baseline = 0

            for (var b = 0; b < current.items.length; ++b)
                baseline = Math.max(baseline, current.items[b].baselineOffset)

            var rowHeight = 0
            // Lay the row out in visual order, always left to right. `rtl`
            // only decides the base direction used to reorder it and where the
            // caller aligns the row.
            var visual = visualItems(current.items)
            var x = startX

            for (var v = 0; v < visual.length; ++v) {
                var item = visual[v]

                item.x = x
                item.y = y + baseline - item.baselineOffset

                rowHeight = Math.max(rowHeight, item.y - y + item.implicitHeight)

                x += itemWidth(item)
                if (v + 1 < visual.length)
                    x += gapBetween(item, visual[v + 1], current.items)
            }

            y += rowHeight + lineSpacing
        }

        contentHeight = Math.max(0, y - lineSpacing)
    }

    onWidthChanged: scheduleLayout()
    onRtlChanged: scheduleLayout()
    onHorizontalAlignmentChanged: scheduleLayout()
    onWordSpacingChanged: scheduleLayout()
    onLineSpacingChanged: scheduleLayout()

    Component.onCompleted: scheduleLayout()
}
