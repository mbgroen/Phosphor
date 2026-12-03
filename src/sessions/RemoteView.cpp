#include "RemoteView.h"
#include "KeyMap.h"

#include <QClipboard>
#include <QCursor>
#include <QGuiApplication>
#include <QPixmap>
#include <QQuickWindow>
#include <QSGSimpleRectNode>
#include <QSGSimpleTextureNode>

RemoteView::RemoteView(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
    setFlag(ItemIsFocusScope, true);
    setActiveFocusOnTab(true);
    setAcceptedMouseButtons(Qt::AllButtons);
    setAcceptHoverEvents(true);
    setClip(true);
}

void RemoteView::setSession(Session *s)
{
    if (s == m_session) return;
    if (m_session) disconnect(m_session, nullptr, this, nullptr);
    m_session = s;
    if (m_session) {
        connect(m_session, &Session::frameUpdated, this, [this] { m_frameDirty = true; update(); });
        connect(m_session, &Session::frameSizeChanged, this, [this] { m_frameDirty = true; emit layoutChanged(); update(); });
        connect(m_session, &Session::optionsChanged, this, [this] { emit layoutChanged(); update(); });
        connect(m_session, &Session::cursorChanged, this, [this](const QImage &img, int hx, int hy) {
            setCursor(QCursor(QPixmap::fromImage(img), hx, hy));
        });
        connect(m_session, &Session::remoteClipboard, this, [](const QString &text) {
            QGuiApplication::clipboard()->setText(text);
        });
    }
    m_frameDirty = true;
    emit sessionChanged();
    emit layoutChanged();
    update();
}

qreal RemoteView::contentWidth() const
{
    return m_session ? m_session->frameWidth() : 0;
}

qreal RemoteView::contentHeight() const
{
    return m_session ? m_session->frameHeight() : 0;
}

QRectF RemoteView::targetRect() const
{
    if (!m_session || m_session->frameWidth() <= 0) return {};
    const qreal fw = m_session->frameWidth(), fh = m_session->frameHeight();
    if (!m_session->scaleToFit()) {
        // 1:1 in device pixels so text stays crisp; the QML Flickable scrolls us.
        const qreal dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
        return QRectF(0, 0, fw / dpr, fh / dpr);
    }
    const qreal s = qMin(width() / fw, height() / fh);
    const qreal w = fw * s, h = fh * s;
    return QRectF((width() - w) / 2, (height() - h) / 2, w, h);
}

QSGNode *RemoteView::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGSimpleTextureNode *>(old);
    if (!m_session || m_session->frameWidth() <= 0) {
        delete node;
        return nullptr;
    }
    if (!node) {
        node = new QSGSimpleTextureNode;
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
    }
    if (m_frameDirty || !node->texture()) {
        QSGTexture *tex = nullptr;
        {
            QMutexLocker lock(&m_session->frameMutex());
            if (!m_session->frameImage().isNull())
                tex = window()->createTextureFromImage(m_session->frameImage());
        }
        if (tex) node->setTexture(tex);
        m_frameDirty = false;
    }
    if (!node->texture()) {
        delete node;
        return nullptr;
    }
    node->setRect(targetRect());
    return node;
}

QPoint RemoteView::toRemote(const QPointF &p) const
{
    const QRectF r = targetRect();
    if (r.isEmpty() || !m_session) return {};
    const qreal x = (p.x() - r.x()) * m_session->frameWidth() / r.width();
    const qreal y = (p.y() - r.y()) * m_session->frameHeight() / r.height();
    return QPoint(qBound(0, int(x), m_session->frameWidth() - 1),
                  qBound(0, int(y), m_session->frameHeight() - 1));
}

int RemoteView::buttonMask(Qt::MouseButtons b) const
{
    int m = 0;
    if (b & Qt::LeftButton) m |= 1;
    if (b & Qt::MiddleButton) m |= 2;
    if (b & Qt::RightButton) m |= 4;
    return m;
}

void RemoteView::sendPointer(const QPointF &pos)
{
    if (!m_session) return;
    m_lastPos = pos;
    const QPoint rp = toRemote(pos);
    m_session->pointerEvent(rp.x(), rp.y(), m_buttons);
}

void RemoteView::mousePressEvent(QMouseEvent *e)
{
    forceActiveFocus(Qt::MouseFocusReason);
    m_buttons = buttonMask(e->buttons());
    sendPointer(e->position());
    e->accept();
}

void RemoteView::mouseReleaseEvent(QMouseEvent *e)
{
    m_buttons = buttonMask(e->buttons());
    sendPointer(e->position());
    e->accept();
}

void RemoteView::mouseMoveEvent(QMouseEvent *e)
{
    m_buttons = buttonMask(e->buttons());
    sendPointer(e->position());
}

void RemoteView::hoverMoveEvent(QHoverEvent *e)
{
    sendPointer(e->position());
}

void RemoteView::wheelEvent(QWheelEvent *e)
{
    if (!m_session) return;
    // Trackpads send many small deltas; one VNC wheel "click" per 120 units.
    QPointF d = e->pixelDelta().isNull() ? QPointF(e->angleDelta()) : QPointF(e->pixelDelta()) * 4;
    m_wheelAccum += d;
    const QPoint rp = toRemote(e->position());
    auto click = [&](int bit) {
        m_session->pointerEvent(rp.x(), rp.y(), m_buttons | bit);
        m_session->pointerEvent(rp.x(), rp.y(), m_buttons);
    };
    while (m_wheelAccum.y() >= 120) { click(8); m_wheelAccum.ry() -= 120; }
    while (m_wheelAccum.y() <= -120) { click(16); m_wheelAccum.ry() += 120; }
    while (m_wheelAccum.x() >= 120) { click(32); m_wheelAccum.rx() -= 120; }
    while (m_wheelAccum.x() <= -120) { click(64); m_wheelAccum.rx() += 120; }
    e->accept();
}

void RemoteView::keyPressEvent(QKeyEvent *e)
{
    if (!m_session) return;
    const quint32 ks = KeyMap::keysymFor(e);
    if (ks == 0) return;
    const int code = int(e->nativeScanCode() ? e->nativeScanCode() : quint32(e->key()));
    m_pressed.insert(code, ks);
    m_session->keyEvent(ks, true);
    e->accept();
}

void RemoteView::keyReleaseEvent(QKeyEvent *e)
{
    if (!m_session) return;
    const int code = int(e->nativeScanCode() ? e->nativeScanCode() : quint32(e->key()));
    const quint32 ks = m_pressed.take(code);
    m_session->keyEvent(ks ? ks : KeyMap::keysymFor(e), false);
    e->accept();
}

void RemoteView::focusInEvent(QFocusEvent *e)
{
    QQuickItem::focusInEvent(e);
    // Send our clipboard when the user comes back to the session.
    if (m_session) {
        const QString text = QGuiApplication::clipboard()->text();
        if (!text.isEmpty()) m_session->sendClipboardText(text);
    }
}

void RemoteView::focusOutEvent(QFocusEvent *e)
{
    releaseAllKeys();
    QQuickItem::focusOutEvent(e);
}

void RemoteView::releaseAllKeys()
{
    // Avoid "stuck" modifiers on the remote side after Cmd-Tab etc.
    if (m_session)
        for (quint32 ks : std::as_const(m_pressed)) m_session->keyEvent(ks, false);
    m_pressed.clear();
}

void RemoteView::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    update();
}
