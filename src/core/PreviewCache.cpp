#include "PreviewCache.h"

#include <QFile>

PreviewCache::PreviewCache()
    : QQuickImageProvider(QQuickImageProvider::Image)
{
}

QImage PreviewCache::requestImage(const QString &id, QSize *size, const QSize &requestedSize)
{
    const QString key = id.section(QLatin1Char('?'), 0, 0);
    QImage img;
    {
        QMutexLocker lock(&m_mutex);
        img = m_images.value(key);
    }
    if (!img.isNull() && requestedSize.isValid())
        img = img.scaled(requestedSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    if (img.isNull()) { // nothing yet: a transparent pixel instead of a load error
        img = QImage(1, 1, QImage::Format_ARGB32);
        img.fill(Qt::transparent);
    }
    if (size) *size = img.size();
    return img;
}

bool PreviewCache::has(const QString &connectionId) const
{
    QMutexLocker lock(&m_mutex);
    return m_images.contains(connectionId);
}

void PreviewCache::put(const QString &connectionId, const QImage &frame)
{
    if (frame.isNull()) return;
    const QImage small = frame.width() > kWidth
        ? frame.scaledToWidth(kWidth, Qt::SmoothTransformation)
        : frame.copy();
    QMutexLocker lock(&m_mutex);
    m_images.insert(connectionId, small.convertToFormat(QImage::Format_RGB32));
}

void PreviewCache::save(const QString &connectionId, const QString &path) const
{
    QImage img;
    {
        QMutexLocker lock(&m_mutex);
        img = m_images.value(connectionId);
    }
    if (!img.isNull()) img.save(path, "JPG", 80);
}

void PreviewCache::load(const QString &connectionId, const QString &path)
{
    QImage img(path);
    if (img.isNull()) return;
    QMutexLocker lock(&m_mutex);
    m_images.insert(connectionId, img);
}

void PreviewCache::forget(const QString &connectionId)
{
    QMutexLocker lock(&m_mutex);
    m_images.remove(connectionId);
}
