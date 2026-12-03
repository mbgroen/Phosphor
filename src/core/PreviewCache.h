#pragma once

#include <QHash>
#include <QImage>
#include <QMutex>
#include <QQuickImageProvider>

// Small pictures of each remote screen, served to QML as
// "image://preview/<connectionId>". Live sessions refresh them every few
// seconds; when a session ends the last one is saved to disk (only if the
// "Remember screen previews" preference is on) so cards show it next time.
class PreviewCache : public QQuickImageProvider
{
public:
    PreviewCache();

    QImage requestImage(const QString &id, QSize *size, const QSize &requestedSize) override;

    bool has(const QString &connectionId) const;
    void put(const QString &connectionId, const QImage &frame);
    void save(const QString &connectionId, const QString &path) const;
    void load(const QString &connectionId, const QString &path);
    void forget(const QString &connectionId);

    static constexpr int kWidth = 480;

private:
    mutable QMutex m_mutex; // requestImage runs on the scene graph thread
    QHash<QString, QImage> m_images;
};
