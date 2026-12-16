#include "app_controller.hpp"
#include "instance_controller.hpp"
#include "keymap_controller.hpp"
#include "library_controller.hpp"

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("VelDroid"));
    app.setOrganizationName(QStringLiteral("VelDroid"));
    app.setApplicationVersion(QStringLiteral("0.1.0"));

    QQuickStyle::setStyle(QStringLiteral("Basic"));

    AppController controller;
    InstanceController instance(controller.hardwareInfo(), controller.recommendationModel());
    LibraryController library;
    KeymapController keymap;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("App"), &controller);
    engine.rootContext()->setContextProperty(QStringLiteral("Instance"), &instance);
    engine.rootContext()->setContextProperty(QStringLiteral("Library"), &library);
    engine.rootContext()->setContextProperty(QStringLiteral("Keymap"), &keymap);
    engine.loadFromModule("VelDroid", "Main");

    if (engine.rootObjects().isEmpty()) {
        return -1;
    }
    return app.exec();
}
