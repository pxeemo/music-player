#include <QGuiApplication>
#include <QQmlApplicationEngine>

#include "ui/wheelscrollfilter.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    // Gives QStandardPaths a stable cache directory for the extracted artwork.
    QGuiApplication::setApplicationName(QStringLiteral("karaoke"));
    QGuiApplication::setOrganizationName(QStringLiteral("karaoke"));

    // Qt Quick scrolls a fixed 3 lines per wheel notch and applies touchpad
    // deltas one-for-one, which reads as sluggish. Scale every wheel event
    // before the UI is built; the factor is the single knob to tune.
    app.installEventFilter(new WheelScrollFilter(3.0, &app));

    QQmlApplicationEngine engine;
    engine.loadFromModule("Karaoke", "Main");
    if (engine.rootObjects().isEmpty())
        return EXIT_FAILURE;
    return app.exec();
}
