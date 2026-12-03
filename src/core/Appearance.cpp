#include "Appearance.h"

#include <QGuiApplication>
#include <QSettings>
#include <QStyleHints>

Appearance::Appearance(QObject *parent)
    : QObject(parent)
{
    const QString saved = QSettings().value(QStringLiteral("appearance"), QStringLiteral("system")).toString();
    if (saved == QLatin1String("light") || saved == QLatin1String("dark"))
        m_mode = saved;
    apply();
}

void Appearance::setMode(const QString &mode)
{
    const QString m = (mode == QLatin1String("light") || mode == QLatin1String("dark")) ? mode : QStringLiteral("system");
    if (m == m_mode) return;
    m_mode = m;
    QSettings().setValue(QStringLiteral("appearance"), m_mode);
    apply();
    emit modeChanged();
}

void Appearance::apply()
{
    QStyleHints *hints = QGuiApplication::styleHints();
    if (m_mode == QLatin1String("dark"))
        hints->setColorScheme(Qt::ColorScheme::Dark);
    else if (m_mode == QLatin1String("light"))
        hints->setColorScheme(Qt::ColorScheme::Light);
    else
        hints->unsetColorScheme(); // follow the operating system
}
