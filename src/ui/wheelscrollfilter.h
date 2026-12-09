// wheelscrollfilter.h - wheel and touchpad scrolling that keeps up with other apps.
//
// Qt Quick's Flickable is conservative about wheel input. A physical wheel
// notch moves `wheelScrollLines * 24` px (72 px with the default of 3), and a
// touchpad's Wayland pixel deltas are applied one-for-one even though the
// compositor reports far smaller increments. Both feel slow next to other
// toolkits, so this filter scales the deltas before Quick sees them.
//
// It also supplies touchpad momentum. Flickable only starts an inertial flick
// for platforms that send Qt::ScrollMomentum, which Wayland (and X11) never
// do, so a gesture otherwise stops as soon as the fingers lift.
//
// The velocity is measured like Telegram Desktop's kinetic scroller: keep a
// short trailing window of the gesture's deltas and hand their average rate to
// Flickable's own flick() physics. A short window matters because a touchpad
// often decelerates for a long time before the fingers lift; averaging too much
// would launch at the speed of the fast start rather than the slowed tail.
// Both the pixel and the angle channel are tracked, because depending on the
// compositor and the Qt version Quick may consume either one.
//
// It is installed on the application object, so it sees every wheel event on
// its way to a quick window, whichever item ends up handling it.

#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QPoint>
#include <QPointF>
#include <QPointer>
#include <QTimer>
#include <QWheelEvent>

#include <memory>
#include <vector>

class QQuickItem;
class QQuickWindow;

class WheelScrollFilter : public QObject {
    Q_OBJECT

  public:
    explicit WheelScrollFilter(qreal factor, QObject *parent = nullptr);

  protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

  private:
    struct Sample {
        qint64 time = 0;
        QPoint pixel;
        QPoint angle;
    };

    // A scrollable item and its content position when the gesture started.
    // Comparing these at release tells us which view actually scrolled, which
    // is more reliable than hit-testing the cursor: a wheel event can land in a
    // layout gap or over a decorative item outside any Flickable.
    struct Candidate {
        QPointer<QQuickItem> item;
        qreal x = 0;
        qreal y = 0;
    };

    // A gesture is the span between Qt's ScrollBegin and ScrollEnd. Compositors
    // that report synthesized scrolls without those phases are ended by a short
    // pause instead.
    void beginGesture(const QWheelEvent &wheel, QQuickWindow *window, qint64 time);
    void remember(const QWheelEvent &wheel, qint64 time, const QPoint &pixel, const QPoint &angle);
    void endGesture(bool nativeMomentum, qint64 endTime = 0);
    void endIdleGesture();
    void captureCandidates();
    void collectCandidates(QQuickItem *item);
    qint64 eventTime(const QWheelEvent &wheel) const;

    qreal m_factor;
    // Set while a boosted event is being delivered, so it is not scaled again.
    bool m_injecting = false;
    bool m_debug = false;

    QTimer m_idleTimer;
    QElapsedTimer m_clock;
    QPointer<QQuickWindow> m_window;
    QPointF m_position;
    std::unique_ptr<QWheelEvent> m_lastWheel;
    std::vector<Sample> m_history;
    std::vector<Candidate> m_candidates;
    // Which delta channel Quick used for the gesture; decides how to convert
    // the measured velocity back into content pixels.
    bool m_pixelPath = true;
    bool m_scrolling = false;
    // True once the gesture has real scroll phases (Begin/Update/End). Those
    // compositors will send a real end, so pauses mid-gesture must not end it.
    bool m_phased = false;
    // Set when an idle end had to be faked. The compositor may still be in the
    // same gesture, so the next update needs a fresh ScrollBegin first.
    bool m_reopenGesture = false;
};
