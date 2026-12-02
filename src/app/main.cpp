#include <QDebug>
#include <QGuiApplication>
#include <QLibraryInfo>
#include <QQmlApplicationEngine>
#include <QUrl>
#include <QtGlobal>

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
    engine.addImportPath(QLibraryInfo::path(QLibraryInfo::Qml2ImportsPath));
#ifdef TREE_QML_IMPORT_PATH
    engine.addImportPath(QStringLiteral(TREE_QML_IMPORT_PATH));
#endif
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    engine.load(QUrl(QStringLiteral("qrc:/qt/qml/TreeVisual/qml/Main.qml")));
#else
    engine.load(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
#endif
    if (engine.rootObjects().isEmpty()) {
        qWarning() << "Unable to load TreeVisual/qml/Main.qml";
        return 1;
    }
    return app.exec();
}
