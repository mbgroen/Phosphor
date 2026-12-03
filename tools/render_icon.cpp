// Renders an SVG to a square PNG with Qt's SVG renderer.
//   render_icon <in.svg> <out.png> <size> [margin-fraction]
// The margin leaves room around the artwork, e.g. 0.0977 for the macOS icon
// grid (100 px on a 1024 px canvas).
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QSvgRenderer>
#include <cstdio>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    if (argc < 4) {
        std::fprintf(stderr, "usage: render_icon in.svg out.png size [margin]\n");
        return 2;
    }
    QSvgRenderer svg(QString::fromLocal8Bit(argv[1]));
    if (!svg.isValid()) {
        std::fprintf(stderr, "cannot read %s\n", argv[1]);
        return 1;
    }
    const int size = QString::fromLocal8Bit(argv[3]).toInt();
    const double margin = argc > 4 ? QString::fromLocal8Bit(argv[4]).toDouble() : 0.0;

    QImage img(size, size, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing);
    const double m = size * margin;
    svg.render(&p, QRectF(m, m, size - 2 * m, size - 2 * m));
    p.end();
    return img.save(QString::fromLocal8Bit(argv[2])) ? 0 : 1;
}
