#pragma once

#include <QObject>

// App-wide preferences, remembered between runs.
//  - mode: light / dark / follow the system. Sets Qt's colour scheme for the
//    whole app, so window title bars and native dialogs follow too.
//  - savePreviews: keep a small picture of each remote screen when a
//    session ends, shown on the connection cards.
//  - accent: phosphor green, or amber like the other classic monitors.
class Preferences : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY modeChanged)
    Q_PROPERTY(bool savePreviews READ savePreviews WRITE setSavePreviews NOTIFY savePreviewsChanged)
    Q_PROPERTY(QString view READ view WRITE setView NOTIFY viewChanged)
    Q_PROPERTY(QString accent READ accent WRITE setAccent NOTIFY accentChanged)

public:
    explicit Preferences(QObject *parent = nullptr);

    QString mode() const { return m_mode; } // "system" | "light" | "dark"
    void setMode(const QString &mode);

    bool savePreviews() const { return m_savePreviews; }
    void setSavePreviews(bool on);

    QString view() const { return m_view; } // "cards" | "list"
    void setView(const QString &view);

    QString accent() const { return m_accent; } // "green" | "amber"
    void setAccent(const QString &accent);
    // The glow on always-dark surfaces (the terminal cursor), for C++ code.
    static bool amber();

signals:
    void modeChanged();
    void savePreviewsChanged();
    void viewChanged();
    void accentChanged();

private:
    void apply();
    QString m_mode = QStringLiteral("system");
    bool m_savePreviews = true;
    QString m_view = QStringLiteral("cards");
    QString m_accent = QStringLiteral("green");
};
