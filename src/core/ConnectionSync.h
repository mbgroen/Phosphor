#pragma once

#include <QFileSystemWatcher>
#include <QObject>
#include <QTimer>
#include <QUrl>

class ConnectionStore;

// Keeps the connections the same on several computers through a folder
// they all see (iCloud Drive, Dropbox, OneDrive, a network share).
//
// Each computer writes only its own file, <folder>/Phosphor/<device>.json,
// so two computers never write the same file and cloud folders don't make
// "conflicted copies". Each computer reads the others' files and keeps the
// newest version of every connection (ConnectionStore::applySync).
// Passwords never go there: they stay in each computer's credential store.
class ConnectionSync : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool enabled READ enabled NOTIFY changed)
    Q_PROPERTY(QString folder READ folder NOTIFY changed)          // the chosen folder, for showing
    Q_PROPERTY(QString folderName READ folderName NOTIFY changed)  // its last part ("iCloud Drive")
    Q_PROPERTY(QString status READ status NOTIFY changed)          // one line for Settings
    Q_PROPERTY(bool problem READ problem NOTIFY changed)           // status is a problem

public:
    explicit ConnectionSync(ConnectionStore *store, QObject *parent = nullptr);

    bool enabled() const { return !m_folder.isEmpty(); }
    QString folder() const { return m_folder; }
    QString folderName() const;
    QString status() const { return m_status; }
    bool problem() const { return m_problem; }

    // Start syncing through this folder: what's there and what's here are
    // put together (nothing is lost), then kept the same.
    Q_INVOKABLE void start(const QUrl &folder);
    // Stop: the connections stay here; this computer's file is removed so
    // the others stop reading it.
    Q_INVOKABLE void stop();
    Q_INVOKABLE void syncNow();

    // For tests: where this computer's file is.
    QString ownFile() const;

signals:
    void changed();

private:
    QString syncDir() const;
    void watch();
    void readOthers();
    void writeOwn();
    void setStatus(const QString &text, bool problem);

    ConnectionStore *m_store;
    QString m_folder;
    QString m_device;
    QString m_status;
    bool m_problem = false;
    QFileSystemWatcher m_watcher;
    QTimer m_poll;       // cloud folders don't always tell the watcher
    QTimer m_writeSoon;  // a burst of edits is written once
    QTimer m_readSoon;   // and a burst of file changes read once
};
