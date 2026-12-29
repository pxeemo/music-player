// settings.h - user preferences that outlive a session.
//
// Exposed to QML as the `Settings` singleton. Only appearance options live
// here for now; playback state stays with Player.

#pragma once

#include <QObject>
#include <QSettings>
#include <QString>
#include <QtQml/qqmlregistration.h>

class Settings : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // One of "blurred", "mesh" or "solid".
    Q_PROPERTY(QString lyricsBackground READ lyricsBackground WRITE setLyricsBackground
                   NOTIFY lyricsBackgroundChanged)

  public:
    explicit Settings(QObject *parent = nullptr);

    QString lyricsBackground() const { return m_lyricsBackground; }
    void setLyricsBackground(const QString &method);

  signals:
    void lyricsBackgroundChanged();

  private:
    static bool isValidBackground(const QString &method);

    QSettings m_storage;
    QString m_lyricsBackground;
};
