#pragma once

#include <QObject>

// Light / dark / follow-the-system setting. Sets Qt's colour scheme for the
// whole app (so window title bars and native dialogs follow too) and
// remembers the choice.
class Appearance : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY modeChanged)

public:
    explicit Appearance(QObject *parent = nullptr);

    QString mode() const { return m_mode; } // "system" | "light" | "dark"
    void setMode(const QString &mode);

signals:
    void modeChanged();

private:
    void apply();
    QString m_mode = QStringLiteral("system");
};
