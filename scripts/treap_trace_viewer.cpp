#include <QDir>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QPen>
#include <QTextStream>
#include <QVariantMap>
#include <cstdlib>

#include "treecontroller.h"

namespace {

QPointF pointOf(const QVariantMap& value, const char* x, const char* y) {
    return {value.value(QString::fromLatin1(x)).toDouble(),
            value.value(QString::fromLatin1(y)).toDouble()};
}

void drawFrame(TreeController& controller, const QString& directory, int index) {
    QImage image(1400, 820, QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor("#17202b"));
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QColor("#d9e2ef"));
    painter.setFont(QFont("Sans", 18, QFont::DemiBold));
    painter.drawText(QRectF(32, 28, 1330, 32), controller.frameLabel());
    painter.setFont(QFont("Sans", 12));
    painter.setPen(QColor("#9fb0c7"));
    painter.drawText(
        QRectF(32, 62, 1330, 24),
        QStringLiteral("frame %1/%2 · operation=%3 · phase=%4")
            .arg(controller.step() + 1)
            .arg(controller.stepCount())
            .arg(controller.operation())
            .arg(controller.nodes().isEmpty()
                     ? QString()
                     : controller.nodes().first().toMap().value("operation").toString()));

    for (const QVariant& raw : controller.edges()) {
        const QVariantMap edge = raw.toMap();
        const QPointF start = pointOf(edge, "x1", "y1") + QPointF(0, 110);
        const QPointF end = pointOf(edge, "x2", "y2") + QPointF(0, 110);
        QPen pen(QColor("#7186a7"), edge.value("opacity").toDouble() > 0.1 ? 3.0 : 1.0);
        pen.setColor(edge.value("opacity").toDouble() > 0.1 ? QColor("#7186a7")
                                                            : QColor("#bd6d6d"));
        painter.setPen(pen);
        painter.drawLine(start, end);
    }

    for (const QVariant& raw : controller.nodes()) {
        const QVariantMap node = raw.toMap();
        const QPointF center = pointOf(node, "x", "y") + QPointF(0, 110);
        const qreal radius = node.value("status").toString() == "moving" ? 25.0 : 21.0;
        QColor fill(node.value("color").toString());
        if (node.value("status").toString() == "searching") {
            fill = QColor("#f4d35e");
        } else if (node.value("status").toString() == "moving") {
            fill = QColor("#f2994a");
        }
        fill.setAlphaF(node.value("opacity").toDouble());
        painter.setBrush(fill);
        painter.setPen(QPen(QColor("#f5f7fb"), 2));
        painter.drawEllipse(center, radius, radius);
        painter.setPen(QColor("#ffffff"));
        painter.setFont(QFont("Sans", 11, QFont::DemiBold));
        painter.drawText(QRectF(center.x() - 32, center.y() - 8, 64, 16), Qt::AlignCenter,
                         node.value("key").toString());
        painter.setPen(QColor("#aebbd0"));
        painter.setFont(QFont("Sans", 9));
        painter.drawText(QRectF(center.x() - 35, center.y() + radius + 4, 70, 15), Qt::AlignCenter,
                         QStringLiteral("p %1 · %2")
                             .arg(node.value("priority").toInt())
                             .arg(node.value("status").toString()));
    }
    painter.end();
    image.save(directory + QLatin1Char('/') +
               QStringLiteral("frame-%1.png").arg(index, 3, 10, QLatin1Char('0')));
}

void dumpOperation(TreeController& controller, const QString& directory) {
    QDir().mkpath(directory);
    int index = 0;
    drawFrame(controller, directory, index++);
    while (controller.step() < controller.stepCount() - 1) {
        controller.next();
        drawFrame(controller, directory, index++);
    }
    QTextStream(stdout) << directory << "\nframes=" << index << "\n";
}

}  // namespace

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    const QString output =
        argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("/tmp/treevisual-trace");
    const int count = argc > 2 ? std::max(2, std::atoi(argv[2])) : 6;
    TreeController controller;
    controller.createTree(QStringLiteral("Treap"));
    const int treeId = controller.trees().last().toMap().value(QStringLiteral("id")).toInt();
    for (int key = 10; key <= count * 10; key += 10) {
        controller.add(treeId, QString::number(key));
        controller.finish();
    }
    dumpOperation(controller, output + QStringLiteral("/split"));
    controller.split(treeId, QString::number((count / 2) * 10));
    dumpOperation(controller, output + QStringLiteral("/split"));
    controller.finish();
    const int rightId = controller.trees().last().toMap().value(QStringLiteral("id")).toInt();
    controller.merge(treeId, rightId);
    dumpOperation(controller, output + QStringLiteral("/merge"));
    return 0;
}
