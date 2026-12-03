// Draws the Windows installer's pictures from the app icon, in Phosphor's
// colours, as 24-bit BMP files (what NSIS wants).
//   render_installer_art <app.svg> <out-dir>
// Writes welcome.bmp (164x314, the welcome and finish pages) and
// header.bmp (150x57, the top right of the other pages).
#include <QDir>
#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QLinearGradient>
#include <QPainter>
#include <QRadialGradient>
#include <QSvgRenderer>
#include <cstdio>

namespace {

const QColor kBackground("#0D1012");
const QColor kGlow("#2BD3A2");
const QColor kText("#E6ECEA");
const QColor kTextSecondary("#93A19D");

bool save(const QImage &img, const QString &path)
{
    return img.convertToFormat(QImage::Format_RGB888).save(path, "BMP");
}

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    if (argc != 3) {
        std::fprintf(stderr, "usage: render_installer_art app.svg out-dir\n");
        return 2;
    }
    QSvgRenderer svg(QString::fromLocal8Bit(argv[1]));
    if (!svg.isValid()) return 1;
    const QDir out(QString::fromLocal8Bit(argv[2]));
    QFont title(QStringLiteral("Segoe UI"));
    title.setStyleHint(QFont::SansSerif);

    // Welcome / finish page: dark glass with a green glow, icon and name.
    QImage welcome(164, 314, QImage::Format_RGB32);
    {
        QPainter p(&welcome);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(welcome.rect(), kBackground);
        QRadialGradient glow(QPointF(82, 96), 120);
        QColor g = kGlow;
        g.setAlphaF(0.30);
        glow.setColorAt(0, g);
        g.setAlphaF(0);
        glow.setColorAt(1, g);
        p.fillRect(welcome.rect(), glow);
        // faint scan lines, like a phosphor screen
        QColor line = kGlow;
        line.setAlphaF(0.035);
        for (int y = 0; y < welcome.height(); y += 3) p.fillRect(0, y, welcome.width(), 1, line);
        svg.render(&p, QRectF(42, 56, 80, 80));
        title.setPixelSize(22);
        title.setWeight(QFont::DemiBold);
        p.setFont(title);
        p.setPen(kText);
        p.drawText(QRectF(0, 150, 164, 30), Qt::AlignCenter, QStringLiteral("Phosphor"));
        title.setPixelSize(11);
        title.setWeight(QFont::Normal);
        p.setFont(title);
        p.setPen(kTextSecondary);
        p.drawText(QRectF(8, 180, 148, 34), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap,
                   QStringLiteral("VNC, RDP and SSH"));
        QLinearGradient fade(0, 280, 0, 314);
        fade.setColorAt(0, Qt::transparent);
        QColor bottom = kGlow;
        bottom.setAlphaF(0.18);
        fade.setColorAt(1, bottom);
        p.fillRect(QRect(0, 280, 164, 34), fade);
    }

    // Header: the icon on the right of the white header bar.
    QImage header(150, 57, QImage::Format_RGB32);
    {
        QPainter p(&header);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(header.rect(), Qt::white);
        svg.render(&p, QRectF(150 - 8 - 44, 6.5, 44, 44));
    }

    if (!save(welcome, out.filePath(QStringLiteral("welcome.bmp"))) || !save(header, out.filePath(QStringLiteral("header.bmp"))))
        return 1;
    return 0;
}
