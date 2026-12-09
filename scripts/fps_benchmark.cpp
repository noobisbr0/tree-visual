#include <QElapsedTimer>
#include <QGuiApplication>
#include <QLibraryInfo>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSignalBlocker>
#include <QTextStream>
#include <QTimer>
#include <algorithm>
#include <functional>
#include <vector>

#include "treecontroller.h"

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    if (argc != 5) {
        QTextStream(stderr) << "Usage: fps_benchmark QML_PATH NODE_COUNT MODE FRAMES\n";
        return 2;
    }
    const int count = QString::fromLocal8Bit(argv[2]).toInt();
    const QString mode = QString::fromLocal8Bit(argv[3]);
    const int frames = QString::fromLocal8Bit(argv[4]).toInt();
    if (count < 1 || frames < 1 || (mode != "zoom" && mode != "scroll")) return 2;
    qmlRegisterType<TreeController>("TreeVisual", 1, 0, "TreeController");
    QQmlApplicationEngine engine;
    engine.addImportPath(QLibraryInfo::path(QLibraryInfo::Qml2ImportsPath));
#ifdef TREE_QML_IMPORT_PATH
    engine.addImportPath(QStringLiteral(TREE_QML_IMPORT_PATH));
#endif
    bool warning = false;
    QObject::connect(&engine, &QQmlApplicationEngine::warnings, [&](const QList<QQmlError>& errors) {
        warning = true;
        for (const auto& error : errors) QTextStream(stderr) << error.toString() << '\n';
    });
    engine.load(QUrl::fromLocalFile(QString::fromLocal8Bit(argv[1])));
    if (engine.rootObjects().isEmpty() || warning) return 1;
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    auto* controller = window ? window->findChild<TreeController*>() : nullptr;
    if (!controller) return 1;
    window->resize(1400, 860);
    controller->createTree("AVL");
    const int id = controller->trees().last().toMap().value("id").toInt();
    // Breadth-first insertion of the same keys produces the same tree on every run.
    QSignalBlocker blockSignals(controller);
    std::vector<std::pair<int, int>> ranges{{1, count}};
    for (size_t i = 0; i < ranges.size(); ++i) {
        const auto [low, high] = ranges[i];
        if (low > high) continue;
        const int middle = (low + high) / 2;
        controller->add(id, QString::number(middle));
        controller->finish();
        ranges.emplace_back(low, middle - 1);
        ranges.emplace_back(middle + 1, high);
    }
    blockSignals.unblock();
    QMetaObject::invokeMethod(controller, "treesChanged");
    QMetaObject::invokeMethod(controller, "frameChanged");
    window->setProperty("activeTreeId", id);
    window->setProperty("detailTreeId", id);
    QMetaObject::invokeMethod(window, "fitCanvas");
    QElapsedTimer settle;
    settle.start();
    while (settle.elapsed() < 1500) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    QMetaObject::invokeMethod(window, "benchmarkPrepare", Q_ARG(QVariant, mode));
    QCoreApplication::processEvents();
    for (int i = 0; i < 10; ++i) {
        QMetaObject::invokeMethod(window, "benchmarkStep", Q_ARG(QVariant, mode), Q_ARG(QVariant, i));
        QCoreApplication::processEvents();
        if (window->grabWindow().isNull()) return 1;
    }
    std::vector<double> times;
    times.reserve(frames);
    for (int i = 0; i < frames; ++i) {
        QElapsedTimer timer;
        timer.start();
        QMetaObject::invokeMethod(window, "benchmarkStep", Q_ARG(QVariant, mode), Q_ARG(QVariant, i));
        QCoreApplication::processEvents();
        if (window->grabWindow().isNull()) return 1;
        times.push_back(timer.nsecsElapsed() / 1000000.0);
    }
    std::sort(times.begin(), times.end());
    double sum = 0;
    for (double t : times) sum += t;
    QTextStream(stdout) << "nodes=" << count << " mode=" << mode << " frames=" << frames
                        << " fps=" << 1000.0 * frames / sum
                        << " mean_ms=" << sum / frames
                        << " p95_ms=" << times[std::min(frames - 1, (frames * 95) / 100)] << '\n';
    return warning ? 1 : 0;
}
