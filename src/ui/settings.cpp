#include "ui/settings.h"

namespace {
const QString kLyricsBackgroundKey = QStringLiteral("appearance/lyricsBackground");
const QString kDefaultBackground = QStringLiteral("blurred");
} // namespace

Settings::Settings(QObject *parent)
    : QObject(parent)
{
    m_lyricsBackground = m_storage.value(kLyricsBackgroundKey, kDefaultBackground).toString();
    if (!isValidBackground(m_lyricsBackground))
        m_lyricsBackground = kDefaultBackground;
}

void Settings::setLyricsBackground(const QString &method)
{
    if (!isValidBackground(method) || method == m_lyricsBackground)
        return;
    m_lyricsBackground = method;
    m_storage.setValue(kLyricsBackgroundKey, method);
    emit lyricsBackgroundChanged();
}

bool Settings::isValidBackground(const QString &method)
{
    return method == QStringLiteral("blurred")
        || method == QStringLiteral("mesh")
        || method == QStringLiteral("solid");
}
