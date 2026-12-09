#include "ui/wheelscrollfilter.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QInputDevice>
#include <QMetaObject>
#include <QQuickItem>
#include <QQuickWindow>
#include <QStyleHints>

#include <cstdio>

namespace {

// QWheelEvent has no delta setters, but a subclass may use its protected copy
// constructor and then rewrite the delta members.
class ScaledWheelEvent : public QWheelEvent {
  public:
    ScaledWheelEvent(const QWheelEvent &source, QPoint pixelDelta, QPoint angleDelta,
                     Qt::ScrollPhase phase = Qt::ScrollPhase(-1))
        : QWheelEvent(source)
    {
        m_pixelDelta = pixelDelta;
        m_angleDelta = angleDelta;
        if (phase != Qt::ScrollPhase(-1))
            m_phase = phase;
    }
};

QPoint scaled(const QPoint &delta, qreal factor)
{
    return QPoint(qRound(delta.x() * factor), qRound(delta.y() * factor));
}

// Mirrors the branch Flickable takes in QQuickFlickable::wheelEvent(). The
// angle channel needs a different conversion into content pixels than the
// pixel channel, so we must know which one the view is actually following.
bool flickableUsesPixel(const QWheelEvent &wheel)
{
    const bool lostPixel =
        wheel.deviceType() == QInputDevice::DeviceType::TouchPad && !wheel.angleDelta().isNull();
    return !(wheel.source() == Qt::MouseEventNotSynthesized || wheel.phase() == Qt::NoScrollPhase ||
             (wheel.pixelDelta().isNull() && !lostPixel));
}

// Smallest speed (px/s) worth flicking at, so a slow nudge does not coast.
constexpr qreal kMinFlickVelocity = 40.0;
// A touchpad gesture often decelerates over more than 150 ms before the
// fingers lift, so averaging that long keeps the fast start in the estimate
// and throws much farther than the visible tail speed. A short trailing window
// tracks the speed the content actually had at release.
constexpr qint64 kVelocityWindowMs = 60;
// If a real ScrollEnd arrives this long after the last movement, the fingers
// were resting on the touchpad and there is nothing to throw.
constexpr qint64 kPauseTimeoutMs = 150;
// Compositors normally end a gesture with ScrollEnd; if one does not, end it
// ourselves after this much silence.
constexpr int kIdleTimeoutMs = 120;

} // namespace

WheelScrollFilter::WheelScrollFilter(qreal factor, QObject *parent)
    : QObject(parent), m_factor(factor)
{
    m_debug = qEnvironmentVariableIsSet("KARAOKE_WHEEL_DEBUG");
    m_clock.start();
    m_idleTimer.setSingleShot(true);
    m_idleTimer.setInterval(kIdleTimeoutMs);
    connect(&m_idleTimer, &QTimer::timeout, this, &WheelScrollFilter::endIdleGesture);
}

bool WheelScrollFilter::eventFilter(QObject *watched, QEvent *event)
{
    if (m_injecting || event->type() != QEvent::Wheel)
        return QObject::eventFilter(watched, event);

    auto *window = qobject_cast<QQuickWindow *>(watched);
    if (!window)
        return QObject::eventFilter(watched, event);

    auto *wheel = static_cast<QWheelEvent *>(event);

    // Our own synthesized momentum must never be re-scaled or re-tracked.
    if (wheel->source() == Qt::MouseEventSynthesizedByApplication)
        return QObject::eventFilter(watched, event);

    if (m_debug) {
        std::fprintf(stderr, "wheel: source=%d phase=%d device=%d pixel=(%d,%d) angle=(%d,%d)\n",
                     int(wheel->source()), int(wheel->phase()), int(wheel->deviceType()),
                     wheel->pixelDelta().x(), wheel->pixelDelta().y(), wheel->angleDelta().x(),
                     wheel->angleDelta().y());
    }

    const QPoint pixelDelta = scaled(wheel->pixelDelta(), m_factor);
    const QPoint angleDelta = scaled(wheel->angleDelta(), m_factor);

    // A physical wheel has no scroll phase and already animates per notch.
    // Anything phased, or synthesized by the platform, is a continuous
    // gesture: those get inertia.
    const bool gesture =
        wheel->phase() != Qt::NoScrollPhase || wheel->source() != Qt::MouseEventNotSynthesized;

    // Snapshot the scroll position of every view before this event moves it,
    // unless it is a Begin, whose Flickable bookkeeping may adjust positions
    // first (in which case we snapshot after delivering it).
    bool captureBeforeSend = false;
    bool captureAfterSend = false;

    if (gesture) {
        const qint64 time = eventTime(*wheel);
        switch (wheel->phase()) {
        case Qt::ScrollBegin:
            if (m_scrolling) {
                // Some compositors send one Begin per scroll axis. Keep the
                // velocity history the first Begin started collecting.
                m_window = window;
                m_position = wheel->position();
                m_lastWheel.reset(wheel->clone());
                if (!m_phased)
                    m_idleTimer.start();
            } else {
                beginGesture(*wheel, window, time);
                captureAfterSend = true;
            }
            break;
        case Qt::ScrollEnd:
            if (!m_scrolling) {
                // A duplicate end (one per scroll axis) would reach Flickable
                // as a fresh ScrollEnd, and its sub-pixel fixup would reset
                // the timeline and cancel the momentum we just started.
                // There is no drag left to end, so drop it.
                return true;
            }
            // Handled after Quick has seen the event.
            break;
        case Qt::ScrollMomentum:
            // Handled after Quick has seen the event.
            break;
        default: // ScrollUpdate, or a synthesized gesture without phases
            if (m_reopenGesture) {
                // We faked the end of this gesture while the fingers were still
                // down. Re-open it so Flickable leaves its end-of-drag state.
                ScaledWheelEvent begin(*wheel, QPoint(), QPoint(), Qt::ScrollBegin);
                begin.setAccepted(false);
                m_injecting = true;
                QCoreApplication::sendEvent(watched, &begin);
                m_injecting = false;
                m_reopenGesture = false;
            }
            if (!m_scrolling) {
                beginGesture(*wheel, window, time);
                captureBeforeSend = true;
            }
            m_pixelPath = flickableUsesPixel(*wheel);
            remember(*wheel, time, pixelDelta, angleDelta);
            break;
        }
    } else if (m_scrolling) {
        // A physical wheel notch interrupts a touchpad gesture.
        endGesture(true);
        m_reopenGesture = false;
    }

    // The original event cannot be changed in place, so hand Quick a boosted
    // copy and swallow the original. Scroll phase and source are preserved, so
    // Flickable still picks its pixel or angle path exactly as before.
    if (captureBeforeSend)
        captureCandidates();
    ScaledWheelEvent boosted(*wheel, pixelDelta, angleDelta);
    m_injecting = true;
    QCoreApplication::sendEvent(watched, &boosted);
    m_injecting = false;
    if (captureAfterSend)
        captureCandidates();

    // Gesture bookkeeping happens after Quick has seen the event, so a scroll
    // end always finishes the drag before the flick takes over.
    if (gesture) {
        if (wheel->phase() == Qt::ScrollEnd) {
            endGesture(false, eventTime(*wheel));
        } else if (wheel->phase() == Qt::ScrollMomentum) {
            // The platform is already supplying inertia (macOS); adding our
            // own flick on top would double it.
            endGesture(true, eventTime(*wheel));
        } else if (m_scrolling && !m_phased) {
            m_idleTimer.start();
        }
    }

    return true;
}

qint64 WheelScrollFilter::eventTime(const QWheelEvent &wheel) const
{
    const quint64 timestamp = wheel.timestamp();
    return timestamp ? qint64(timestamp) : m_clock.elapsed();
}

void WheelScrollFilter::beginGesture(const QWheelEvent &wheel, QQuickWindow *window, qint64 time)
{
    m_scrolling = true;
    m_reopenGesture = false;
    m_window = window;
    m_position = wheel.position();
    m_lastWheel.reset(wheel.clone());
    m_history.clear();
    m_history.push_back({time, QPoint(), QPoint()});
    // Phased gestures end with a real ScrollEnd. Only gesture streams that
    // have no phases at all need the idle timeout as a fallback; otherwise a
    // pause with the fingers still down would launch a bogus flick.
    m_phased = wheel.phase() != Qt::NoScrollPhase;
    if (m_phased)
        m_idleTimer.stop();
    else
        m_idleTimer.start();
}

void WheelScrollFilter::remember(const QWheelEvent &wheel, qint64 time, const QPoint &pixel,
                                 const QPoint &angle)
{
    m_position = wheel.position();
    m_lastWheel.reset(wheel.clone());

    // Drop samples that fell out of the trailing window. The sample at the
    // front is kept as the start of the interval, not as a delta.
    while (m_history.size() > 1 && m_history.front().time < time - kVelocityWindowMs)
        m_history.erase(m_history.begin());
    m_history.push_back({time, pixel, angle});
}

void WheelScrollFilter::endGesture(bool nativeMomentum, qint64 endTime)
{
    m_idleTimer.stop();
    if (!m_scrolling)
        return;
    m_scrolling = false;

    QQuickWindow *window = m_window;
    const QPointF position = m_position;
    const bool pixelPath = m_pixelPath;

    qreal velocityX = 0;
    qreal velocityY = 0;
    // A real End can arrive long after the last movement if the fingers were
    // resting on the touchpad. In that case there is nothing to throw.
    const bool paused =
        endTime > 0 && !m_history.empty() && endTime - m_history.back().time > kPauseTimeoutMs;
    if (m_history.size() >= 2 && !paused) {
        const qint64 now = m_history.back().time;
        const qint64 span = now - m_history.front().time;
        if (span > 0) {
            qreal sumX = 0;
            qreal sumY = 0;
            for (size_t i = 1; i < m_history.size(); ++i) {
                sumX += pixelPath ? m_history[i].pixel.x() : m_history[i].angle.x();
                sumY += pixelPath ? m_history[i].pixel.y() : m_history[i].angle.y();
            }
            qreal scale = 1000.0 / qreal(span);
            if (!pixelPath) {
                // Flickable's angle branch moves angleDelta * wheelScrollLines *
                // 24 / 120 content pixels; convert to match the on-screen rate.
                scale *= QGuiApplication::styleHints()->wheelScrollLines() * 24.0 / 120.0;
            }
            velocityX = sumX * scale;
            velocityY = sumY * scale;
        }
    }

    if (m_debug) {
        std::fprintf(stderr, "wheel: release pixelPath=%d samples=%zu paused=%d v=(%.0f,%.0f)\n",
                     int(pixelPath), m_history.size(), int(paused), velocityX, velocityY);
    }

    m_window = nullptr;
    m_lastWheel.reset();
    m_history.clear();

    if (nativeMomentum || !window ||
        (qAbs(velocityX) < kMinFlickVelocity && qAbs(velocityY) < kMinFlickVelocity)) {
        m_candidates.clear();
        return;
    }

    // Prefer the view that actually moved during the gesture. This still works
    // when the pointer is over a layout gap or a decorative item that is not
    // inside the Flickable, where hit-testing finds nothing.
    QQuickItem *item = nullptr;
    qreal moved = 0;
    for (const Candidate &candidate : m_candidates) {
        if (!candidate.item)
            continue;
        const qreal dx = candidate.item->property("contentX").toReal() - candidate.x;
        const qreal dy = candidate.item->property("contentY").toReal() - candidate.y;
        const qreal distance = qAbs(dx) + qAbs(dy);
        if (distance > moved) {
            moved = distance;
            item = candidate.item;
        }
    }
    m_candidates.clear();

    if (!item) {
        // Nothing moved (for example a gesture at the end of the content), so
        // fall back to the deepest Flickable under the cursor.
        item = window->contentItem()->childAt(position.x(), position.y());
        while (item && item->metaObject()->indexOfMethod("flick(qreal,qreal)") < 0)
            item = item->parentItem();
    }

    if (m_debug) {
        if (item) {
            std::fprintf(stderr, "wheel: flick %s (moved %.1f) v=(%.0f,%.0f)\n",
                         item->metaObject()->className(), moved, velocityX, velocityY);
        } else {
            std::fprintf(stderr, "wheel: no flickable at (%.0f,%.0f), moved %.1f\n", position.x(),
                         position.y(), moved);
        }
    }

    if (item)
        QMetaObject::invokeMethod(item, "flick", Q_ARG(qreal, velocityX), Q_ARG(qreal, velocityY));
}

void WheelScrollFilter::captureCandidates()
{
    m_candidates.clear();
    if (m_window && m_window->contentItem())
        collectCandidates(m_window->contentItem());
}

void WheelScrollFilter::collectCandidates(QQuickItem *item)
{
    if (item->metaObject()->indexOfMethod("flick(qreal,qreal)") >= 0) {
        m_candidates.push_back(
            {item, item->property("contentX").toReal(), item->property("contentY").toReal()});
    }

    const QList<QQuickItem *> children = item->childItems();
    for (QQuickItem *child : children)
        collectCandidates(child);
}

void WheelScrollFilter::endIdleGesture()
{
    // Phased streams always end with a real ScrollEnd; a pause does not end
    // the gesture, so never fake one for them.
    if (m_phased || !m_scrolling || !m_window || !m_lastWheel)
        return;

    // Some compositors end a touchpad gesture without wl_pointer.axis_stop, so
    // Quick never gets a ScrollEnd and stays in its drag state. Send one before
    // flicking, otherwise the drag outlives the momentum.
    ScaledWheelEvent end(*m_lastWheel, QPoint(), QPoint(), Qt::ScrollEnd);
    end.setAccepted(false);
    m_injecting = true;
    QCoreApplication::sendEvent(m_window, &end);
    m_injecting = false;

    m_reopenGesture = true;
    endGesture(false);
}
