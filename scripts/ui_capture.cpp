#include <QDir>
#include <QEventLoop>
#include <QGuiApplication>
#include <QHash>
#include <QLibraryInfo>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSet>
#include <QTimer>
#include <QVector>
#include <QtQml>
#include <functional>
#include <iostream>

#include "treecontroller.h"

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    qmlRegisterType<TreeController>("TreeVisual", 1, 0, "TreeController");
    QQmlApplicationEngine engine;
    engine.addImportPath(QLibraryInfo::path(QLibraryInfo::Qml2ImportsPath));
#ifdef TREE_QML_IMPORT_PATH
    engine.addImportPath(QStringLiteral(TREE_QML_IMPORT_PATH));
#endif
    bool qmlWarnings = false;
    QObject::connect(&engine, &QQmlApplicationEngine::warnings,
                     [&qmlWarnings](const QList<QQmlError>& errors) {
                         qmlWarnings = true;
                         for (const QQmlError& error : errors) {
                             std::cerr << error.toString().toStdString() << '\n';
                         }
                     });
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (qmlWarnings) {
        return 2;
    }
    if (engine.rootObjects().isEmpty()) {
        return 1;
    }
    auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
    auto* controller = window ? window->findChild<TreeController*>() : nullptr;
    if (!window || !controller) {
        return 1;
    }
    const QString output =
        argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral("/tmp/treevisual-ui");
    QDir().mkpath(output);
    auto capture = [window, output](const QString& name) {
        const QString path = output + QLatin1Char('/') + name + QStringLiteral(".png");
        if (!window->grabWindow().save(path)) {
            std::cerr << "capture failed: " << path.toStdString() << '\n';
            QCoreApplication::exit(2);
        } else {
            std::cout << path.toStdString() << '\n';
        }
    };
    auto require = [&](bool condition, const char* message) {
        if (!condition) {
            std::cerr << "workflow failed: " << message << '\n';
            QCoreApplication::exit(3);
        }
    };
    auto requireRbInvariants = [&](int treeId, const char* message) {
        QHash<int, QVariantMap> nodes;
        int root = -1;
        for (const QVariant& value : controller->nodes()) {
            const QVariantMap node = value.toMap();
            if (node.value(QStringLiteral("treeId")).toInt() != treeId) {
                continue;
            }
            const int id = node.value(QStringLiteral("nodeId")).toInt();
            nodes.insert(id, node);
            if (node.value(QStringLiteral("parentId")).toInt() < 0) {
                if (root >= 0) {
                    require(false, message);
                    return;
                }
                root = id;
            }
        }
        if (nodes.isEmpty() || root < 0 ||
            nodes.value(root).value(QStringLiteral("color")).toString() !=
                QStringLiteral("#000000")) {
            require(false, message);
            return;
        }
        QHash<int, QVector<int>> children;
        for (const QVariant& value : controller->edges()) {
            const QVariantMap edge = value.toMap();
            if (edge.value(QStringLiteral("treeId")).toInt() == treeId) {
                children[edge.value(QStringLiteral("parentId")).toInt()].push_back(
                    edge.value(QStringLiteral("childId")).toInt());
            }
        }
        QSet<int> visited;
        const std::function<int(int)> blackHeight = [&](int id) -> int {
            if (id < 0) {
                return 1;
            }
            if (!nodes.contains(id) || visited.contains(id)) {
                return -1;
            }
            visited.insert(id);
            const QVariantMap node = nodes.value(id);
            const bool red =
                node.value(QStringLiteral("color")).toString() == QStringLiteral("#e98b91");
            const QVector<int> childList = children.value(id);
            if (childList.size() > 2) {
                return -1;
            }
            const int left = childList.size() > 0 ? childList.at(0) : -1;
            const int right = childList.size() > 1 ? childList.at(1) : -1;
            if (red &&
                ((left >= 0 && nodes.value(left).value(QStringLiteral("color")).toString() ==
                                   QStringLiteral("#e98b91")) ||
                 (right >= 0 && nodes.value(right).value(QStringLiteral("color")).toString() ==
                                    QStringLiteral("#e98b91")))) {
                return -1;
            }
            const int leftHeight = blackHeight(left);
            const int rightHeight = blackHeight(right);
            if (leftHeight < 0 || leftHeight != rightHeight) {
                return -1;
            }
            return leftHeight + (red ? 0 : 1);
        };
        require(blackHeight(root) > 0 && visited.size() == nodes.size(), message);
    };
    window->resize(900, 600);
    QTimer::singleShot(600, &app, [=, &app]() mutable {
        controller->createTree(QStringLiteral("AVL"));
        capture(QStringLiteral("catalog-900"));
        const int avlId = controller->trees().first().toMap().value(QStringLiteral("id")).toInt();
        window->setProperty("activeTreeId", avlId);
        window->setProperty("detailTreeId", avlId);
        window->setProperty("activeType", QStringLiteral("AVL"));
        for (const char* key : {"50", "20", "80", "10", "90", "30"}) {
            controller->add(avlId, QString::fromLatin1(key));
            controller->finish();
        }
        QMetaObject::invokeMethod(window, "fitCanvas");
        QTimer::singleShot(500, &app, [=, &app]() mutable {
            capture(QStringLiteral("avl-created-900"));
            const int beforeDelete =
                controller->trees().first().toMap().value(QStringLiteral("keys")).toList().size();
            controller->remove(avlId, QStringLiteral("20"));
            controller->finish();
            require(
                controller->trees().first().toMap().value(QStringLiteral("keys")).toList().size() ==
                    beforeDelete - 1,
                "AVL deletion count");
            capture(QStringLiteral("avl-after-delete"));
            controller->add(avlId, QStringLiteral("25"));
            controller->finish();
            require(controller->trees()
                        .first()
                        .toMap()
                        .value(QStringLiteral("keys"))
                        .toList()
                        .contains(QStringLiteral("25")),
                    "AVL insertion key");
            capture(QStringLiteral("avl-after-insert"));
            controller->insertRandom(avlId, 60, QStringLiteral("1000"), QStringLiteral("999999"));
            require(controller->stepCount() < 80, "batch random insertion frame count");
            window->setProperty("zoomFactor", 4.0);
            controller->finish();
            QCoreApplication::processEvents();
            require(window->property("zoomFactor").toDouble() < 4.0,
                    "batch insertion automatically fits after animation");
            require(
                controller->trees().first().toMap().value(QStringLiteral("keys")).toList().size() ==
                    66,
                "batch random insertion key count");
            require(controller->nodes().size() == 66, "batch random insertion node frame");
            controller->insertRandom(avlId, 60, QStringLiteral("1000000"),
                                     QStringLiteral("1999999"));
            require(controller->stepCount() < 80, "second batch random insertion frame count");
            window->setProperty("zoomFactor", 4.0);
            controller->finish();
            QCoreApplication::processEvents();
            require(window->property("zoomFactor").toDouble() < 4.0,
                    "repeated batch insertion automatically fits after animation");
            require(
                controller->trees().first().toMap().value(QStringLiteral("keys")).toList().size() ==
                    126,
                "second batch random insertion key count");
            require(controller->nodes().size() == 126, "second batch random insertion node frame");
            require(controller->edges().size() == 125, "large AVL connected edge count");
            QMetaObject::invokeMethod(window, "fitCanvas");
            QCoreApplication::processEvents();
            capture(QStringLiteral("avl-after-batch-insert"));
            window->setProperty("detailTreeId", 0);
            window->setProperty("activeTreeId", 0);
            QTimer::singleShot(400, &app, [=, &app]() mutable {
                capture(QStringLiteral("catalog-after-avl"));
                controller->createTree(QStringLiteral("RB"));
                const int rbId =
                    controller->trees().last().toMap().value(QStringLiteral("id")).toInt();
                for (const char* key : {"41", "38", "31", "12", "19", "8", "5", "50", "60", "1",
                                        "7", "14", "23", "29", "35", "45", "52", "58", "63"}) {
                    controller->add(rbId, QString::fromLatin1(key));
                    if (QString::fromLatin1(key) == QStringLiteral("31")) {
                        require(controller->stepCount() >= 5, "RB insertion animation stages");
                    }
                    controller->finish();
                }
                requireRbInvariants(rbId, "RB insertion invariants");
                controller->balance(rbId);
                controller->finish();
                requireRbInvariants(rbId, "RB balance invariants");
                for (const char* key : {"41", "12", "60", "5", "35"}) {
                    controller->remove(rbId, QString::fromLatin1(key));
                    controller->finish();
                    requireRbInvariants(rbId, "RB deletion invariants");
                }
                controller->deleteTree(rbId);
                controller->createTree(QStringLiteral("B-tree"), 4);
                const int bTreeId =
                    controller->trees().last().toMap().value(QStringLiteral("id")).toInt();
                for (const char* key :
                     {"40", "20", "60", "10", "30", "50", "70", "5", "15", "25", "35", "65"}) {
                    controller->add(bTreeId, QString::fromLatin1(key));
                    controller->finish();
                }
                require(
                    controller->trees().last().toMap().value(QStringLiteral("degree")).toInt() == 4,
                    "B-tree degree");
                int bNodeCount = 0;
                int bEdgeCount = 0;
                for (const QVariant& value : controller->nodes()) {
                    if (value.toMap().value(QStringLiteral("treeId")).toInt() == bTreeId) {
                        ++bNodeCount;
                    }
                }
                for (const QVariant& value : controller->edges()) {
                    if (value.toMap().value(QStringLiteral("treeId")).toInt() == bTreeId) {
                        ++bEdgeCount;
                    }
                }
                require(bNodeCount > 0 && bEdgeCount == bNodeCount - 1,
                        "B-tree connected structure");
                window->setProperty("activeTreeId", bTreeId);
                window->setProperty("detailTreeId", bTreeId);
                window->setProperty("activeType", QStringLiteral("B-tree"));
                QMetaObject::invokeMethod(window, "fitCanvas");
                QEventLoop bTreeLoop;
                QTimer::singleShot(500, &bTreeLoop, &QEventLoop::quit);
                bTreeLoop.exec();
                capture(QStringLiteral("btree-created"));
                controller->remove(bTreeId, QStringLiteral("30"));
                controller->finish();
                require(controller->trees()
                                .last()
                                .toMap()
                                .value(QStringLiteral("keys"))
                                .toList()
                                .size() == 11,
                        "B-tree deletion");
                controller->deleteTree(bTreeId);
                controller->createTree(QStringLiteral("Treap"));
                const int treapId =
                    controller->trees().last().toMap().value(QStringLiteral("id")).toInt();
                window->setProperty("activeTreeId", treapId);
                window->setProperty("detailTreeId", treapId);
                window->setProperty("activeType", QStringLiteral("Treap"));
                for (int key = 10; key <= 1000; key += 10) {
                    controller->add(treapId, QString::number(key));
                    controller->finish();
                }
                controller->split(treapId, QStringLiteral("500"));
                controller->next();
                QMetaObject::invokeMethod(window, "fitCanvas");
                QTimer::singleShot(400, &app, [=, &app]() mutable {
                    capture(QStringLiteral("treap-split-mid"));
                    controller->finish();
                    QMetaObject::invokeMethod(window, "fitCanvas");
                    QEventLoop splitLoop;
                    QTimer::singleShot(700, &splitLoop, &QEventLoop::quit);
                    splitLoop.exec();
                    QMetaObject::invokeMethod(window, "centerFitCamera");
                    capture(QStringLiteral("treap-split-final"));
                    const int rightId =
                        controller->trees().last().toMap().value(QStringLiteral("id")).toInt();
                    int leftCount = -1;
                    int rightCount = -1;
                    for (const QVariant& value : controller->trees()) {
                        const QVariantMap tree = value.toMap();
                        if (tree.value(QStringLiteral("id")).toInt() == treapId) {
                            leftCount = tree.value(QStringLiteral("keys")).toList().size();
                        }
                        if (tree.value(QStringLiteral("id")).toInt() == rightId) {
                            rightCount = tree.value(QStringLiteral("keys")).toList().size();
                        }
                    }
                    require(leftCount == 49, "Treap split left partition");
                    require(rightCount == 51, "Treap split right partition");
                    controller->merge(treapId, rightId);
                    controller->next();
                    QTimer::singleShot(400, &app, [=, &app]() mutable {
                        capture(QStringLiteral("treap-merge-mid"));
                        controller->finish();
                        QMetaObject::invokeMethod(window, "fitCanvas");
                        QEventLoop mergeLoop;
                        QTimer::singleShot(700, &mergeLoop, &QEventLoop::quit);
                        mergeLoop.exec();
                        QMetaObject::invokeMethod(window, "centerFitCamera");
                        require(controller->trees().size() == 2, "Treap merge tree count");
                        capture(QStringLiteral("treap-merge-final"));
                        controller->createTree(QStringLiteral("Splay"));
                        const int splayId =
                            controller->trees().last().toMap().value(QStringLiteral("id")).toInt();
                        window->setProperty("activeTreeId", splayId);
                        window->setProperty("detailTreeId", splayId);
                        window->setProperty("activeType", QStringLiteral("Splay"));
                        for (const char* key : {"40", "20", "60", "10", "30"}) {
                            controller->splay(splayId, QString::fromLatin1(key));
                            controller->finish();
                        }
                        int splayNodes = 0;
                        int splayEdges = 0;
                        for (const QVariant& value : controller->nodes()) {
                            if (value.toMap().value("treeId").toInt() == splayId) {
                                ++splayNodes;
                            }
                        }
                        for (const QVariant& value : controller->edges()) {
                            if (value.toMap().value("treeId").toInt() == splayId) {
                                ++splayEdges;
                            }
                        }
                        require(splayNodes == 5 && splayEdges == 4, "Splay connected final tree");
                        QMetaObject::invokeMethod(window, "fitCanvas");
                        const double beforeZoom = window->property("zoomFactor").toDouble();
                        QMetaObject::invokeMethod(window, "zoomIn");
                        QCoreApplication::processEvents();
                        require(window->property("zoomFactor").toDouble() > beforeZoom,
                                "zoom in control");
                        QMetaObject::invokeMethod(window, "zoomOut");
                        QTimer::singleShot(500, &app, [=, &app]() mutable {
                            capture(QStringLiteral("splay-final"));
                            window->setProperty("detailTreeId", 0);
                            window->setProperty("activeTreeId", 0);
                            window->resize(1400, 860);
                            QTimer::singleShot(500, &app, [=, &app]() mutable {
                                capture(QStringLiteral("catalog-final-1400"));
                                app.quit();
                            });
                        });
                    });
                });
            });
        });
    });
    return app.exec();
}
