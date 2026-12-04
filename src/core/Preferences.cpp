#include "Preferences.h"

#include <QGuiApplication>
#include <QSettings>
#include <QStyleHints>

#include <atomic>

namespace {
std::atomic_bool s_amber{false};
}

Preferences::Preferences(QObject *parent)
    : QObject(parent)
{
    QSettings s;
    const QString saved = s.value(QStringLiteral("appearance"), QStringLiteral("system")).toString();
    if (saved == QLatin1String("light") || saved == QLatin1String("dark"))
        m_mode = saved;
    m_savePreviews = s.value(QStringLiteral("savePreviews"), true).toBool();
    m_view = s.value(QStringLiteral("view"), QStringLiteral("cards")).toString() == QLatin1String("list")
                 ? QStringLiteral("list") : QStringLiteral("cards");
    if (s.value(QStringLiteral("accent")).toString() == QLatin1String("amber"))
        m_accent = QStringLiteral("amber");
    s_amber = m_accent == QLatin1String("amber");
    apply();
}

void Preferences::setMode(const QString &mode)
{
    const QString m = (mode == QLatin1String("light") || mode == QLatin1String("dark")) ? mode : QStringLiteral("system");
    if (m == m_mode) return;
    m_mode = m;
    QSettings().setValue(QStringLiteral("appearance"), m_mode);
    apply();
    emit modeChanged();
}

void Preferences::setSavePreviews(bool on)
{
    if (on == m_savePreviews) return;
    m_savePreviews = on;
    QSettings().setValue(QStringLiteral("savePreviews"), on);
    emit savePreviewsChanged();
}

void Preferences::setView(const QString &view)
{
    const QString v = view == QLatin1String("list") ? QStringLiteral("list") : QStringLiteral("cards");
    if (v == m_view) return;
    m_view = v;
    QSettings().setValue(QStringLiteral("view"), v);
    emit viewChanged();
}

void Preferences::setAccent(const QString &accent)
{
    const QString a = accent == QLatin1String("amber") ? accent : QStringLiteral("green");
    if (a == m_accent) return;
    m_accent = a;
    s_amber = a == QLatin1String("amber");
    QSettings().setValue(QStringLiteral("accent"), a);
    emit accentChanged();
}

bool Preferences::amber()
{
    return s_amber;
}

void Preferences::apply()
{
    QStyleHints *hints = QGuiApplication::styleHints();
    if (m_mode == QLatin1String("dark"))
        hints->setColorScheme(Qt::ColorScheme::Dark);
    else if (m_mode == QLatin1String("light"))
        hints->setColorScheme(Qt::ColorScheme::Light);
    else
        hints->unsetColorScheme(); // follow the operating system
}
