#include <windows.h>
#include <QApplication>
#include <QWidget>
#include <QMouseEvent>
#include <QPainter>
#include <QImage>
#include "workload.inc"

class Host final : public QWidget {
public:
    bench::Table table;
    QFont font{"Segoe UI"};
    QImage image{bench::width, bench::height, QImage::Format_ARGB32_Premultiplied};
    Host() {
        resize(bench::width, bench::height);
        font.setPixelSize(14);
        (void)winId();
    }
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setFont(font);
        table.draw([&](int x, int y, unsigned bg, unsigned fg, const char* text) {
            QRect cell(x, y, bench::cell_width, bench::row_height);
            painter.fillRect(cell, QColor::fromRgb(bg));
            painter.setPen(QColor::fromRgb(fg));
            painter.drawText(cell.adjusted(4, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine,
                             QString::fromUtf8(text));
        });
    }
    bool frame() {
        render(&image);
        return !image.isNull();
    }
    void press(int y) {
        QPointF point(10, y);
        QMouseEvent event(QEvent::MouseButtonPress, point, point, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(this, &event);
    }
    void mousePressEvent(QMouseEvent* event) override { table.select(event->position().toPoint().y()); }
    unsigned rgb(int x, int y) const { return image.pixel(x, y) & 0xffffffu; }
};

int main(int argc, char** argv) {
    const auto start = bench::Clock::now();
    QApplication application(argc, argv);
    Host host;
    return bench::measure("Qt", start, host);
}
