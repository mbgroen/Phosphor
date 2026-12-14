#pragma once

#include <QObject>
#include <QStringList>

// App-wide preferences, remembered between runs.
//  - theme: the look (qml/Themes.js): "phosphor" (default), "amber",
//    "macos", "windows11" or "ubuntu". Each has a light and a dark side.
//  - mode: light / dark / follow the system. Sets Qt's colour scheme for the
//    whole app, so window title bars and native dialogs follow too.
//  - savePreviews: keep a small picture of each remote screen when a
//    session ends, shown on the connection cards.
//  - panAtEdges / showOverview (in the zoom menu): moving around a
//    zoomed-in remote screen, by holding the pointer near a window edge and
//    with a small map of the whole screen in a corner. Both on by default.
//  - collapsedSections: the sidebar sections that are folded up
//    ("library", "groups", "live"). All open by default.
class Preferences : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY themeChanged)
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY modeChanged)
    Q_PROPERTY(bool savePreviews READ savePreviews WRITE setSavePreviews NOTIFY savePreviewsChanged)
    Q_PROPERTY(QString view READ view WRITE setView NOTIFY viewChanged)
    Q_PROPERTY(bool onlineOnly READ onlineOnly WRITE setOnlineOnly NOTIFY onlineOnlyChanged)
    Q_PROPERTY(bool panAtEdges READ panAtEdges WRITE setPanAtEdges NOTIFY panAtEdgesChanged)
    Q_PROPERTY(bool showOverview READ showOverview WRITE setShowOverview NOTIFY showOverviewChanged)
    Q_PROPERTY(QStringList collapsedSections READ collapsedSections NOTIFY collapsedSectionsChanged)

public:
    explicit Preferences(QObject *parent = nullptr);

    QString theme() const { return m_theme; }
    void setTheme(const QString &theme);

    // The theme's interface font becomes the application's font, so text
    // that names no font follows the theme too.
    Q_INVOKABLE void useFont(const QString &family);

    QString mode() const { return m_mode; } // "system" | "light" | "dark"
    void setMode(const QString &mode);

    bool savePreviews() const { return m_savePreviews; }
    void setSavePreviews(bool on);

    QString view() const { return m_view; } // "cards" | "list"
    void setView(const QString &view);

    // Home list shows only computers that answer right now.
    bool onlineOnly() const { return m_onlineOnly; }
    void setOnlineOnly(bool on);

    // Zoomed in: the view slides when the pointer rests near a window edge.
    bool panAtEdges() const { return m_panAtEdges; }
    void setPanAtEdges(bool on);

    // Zoomed in: a small map of the whole remote screen in a corner.
    bool showOverview() const { return m_showOverview; }
    void setShowOverview(bool on);

    // Sidebar sections folded up, remembered between runs.
    QStringList collapsedSections() const { return m_collapsed; }
    Q_INVOKABLE void setSectionCollapsed(const QString &section, bool collapsed);

signals:
    void themeChanged();
    void modeChanged();
    void savePreviewsChanged();
    void viewChanged();
    void onlineOnlyChanged();
    void panAtEdgesChanged();
    void showOverviewChanged();
    void collapsedSectionsChanged();

private:
    void apply();
    QString m_theme = QStringLiteral("phosphor");
    QString m_mode = QStringLiteral("system");
    bool m_savePreviews = true;
    QString m_view = QStringLiteral("cards");
    bool m_onlineOnly = false;
    bool m_panAtEdges = true;
    bool m_showOverview = true;
    QStringList m_collapsed;
};
