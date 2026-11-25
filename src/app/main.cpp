#include <QDebug>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QUrl>

#include "treecontroller.h"

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    qmlRegisterType<TreeController>("TreeVisual", 1, 0, "TreeController");
    QQmlApplicationEngine engine;
    QObject::connect(&engine, &QQmlApplicationEngine::warnings,
                     [](const QList<QQmlError>& warnings) {
                         for (const QQmlError& warning : warnings) {
                             qWarning().noquote() << warning.toString();
                         }
                     });
    engine.load(QUrl(QStringLiteral("qrc:/TreeVisual/qml/Main.qml")));
    if (engine.rootObjects().isEmpty()) {
        qWarning() << "Unable to load TreeVisual/qml/Main.qml";
        return 1;
    }
    return app.exec();
}
