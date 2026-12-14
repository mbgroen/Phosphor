#include "Preferences.h"

#include <QFont>
#include <QGuiApplication>
#include <QSettings>
#include <QStyleHints>

Preferences::Preferences(QObject *parent)
    : QObject(parent)
{
    QSettings s;
    const QString saved = s.value(QStringLiteral("appearance"), QStringLiteral("system")).toString();
    if (saved == QLatin1String("light") || saved == QLatin1String("dark"))
        m_mode = saved;
    m_theme = s.value(QStringLiteral("theme"), m_theme).toString();
    m_savePreviews = s.value(QStringLiteral("savePreviews"), true).toBool();
    m_view = s.value(QStringLiteral("view"), QStringLiteral("cards")).toString() == QLatin1String("list")
                 ? QStringLiteral("list") : QStringLiteral("cards");
    m_onlineOnly = s.value(QStringLiteral("onlineOnly"), false).toBool();
    m_panAtEdges = s.value(QStringLiteral("panAtEdges"), true).toBool();
    m_showOverview = s.value(QStringLiteral("showOverviewMap"), true).toBool();
    m_collapsed = s.value(QStringLiteral("sidebarCollapsed")).toStringList();
    s.remove(QStringLiteral("accent")); // the amber accent of 0.1.4–0.1.6
    apply();
}

void Preferences::setTheme(const QString &theme)
{
    // Unknown names are kept as given; PTheme falls back to Phosphor.
    if (theme.isEmpty() || theme == m_theme) return;
    m_theme = theme;
    QSettings().setValue(QStringLiteral("theme"), m_theme);
    emit themeChanged();
}

void Preferences::useFont(const QString &family)
{
    if (family.isEmpty() || QGuiApplication::font().family() == family) return;
    QFont f(family);
    f.setPointSizeF(QGuiApplication::font().pointSizeF());
    QGuiApplication::setFont(f);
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

void Preferences::setOnlineOnly(bool on)
{
    if (on == m_onlineOnly) return;
    m_onlineOnly = on;
    QSettings().setValue(QStringLiteral("onlineOnly"), on);
    emit onlineOnlyChanged();
}

void Preferences::setPanAtEdges(bool on)
{
    if (on == m_panAtEdges) return;
    m_panAtEdges = on;
    QSettings().setValue(QStringLiteral("panAtEdges"), on);
    emit panAtEdgesChanged();
}

void Preferences::setShowOverview(bool on)
{
    if (on == m_showOverview) return;
    m_showOverview = on;
    QSettings().setValue(QStringLiteral("showOverviewMap"), on);
    emit showOverviewChanged();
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

void Preferences::setSectionCollapsed(const QString &section, bool collapsed)
{
    if (collapsed == m_collapsed.contains(section)) return;
    if (collapsed) m_collapsed.append(section);
    else m_collapsed.removeAll(section);
    QSettings().setValue(QStringLiteral("sidebarCollapsed"), m_collapsed);
    emit collapsedSectionsChanged();
}
