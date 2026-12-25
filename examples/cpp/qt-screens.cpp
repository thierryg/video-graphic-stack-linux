// qt-screens.cpp - Qt 6: list screens and follow hotplug events.
//   g++ -std=c++23 -fPIC -o qt-screens qt-screens.cpp $(pkg-config --cflags --libs Qt6Widgets)
//   QT_QPA_PLATFORM=wayland ./qt-screens     (or xcb, eglfs, linuxfb, offscreen)
#include <QApplication>
#include <QLabel>
#include <QScreen>
#include <QTimer>
#include <cstdio>

static QString describe()
{
    QString s = "Platform plugin: " + QGuiApplication::platformName() + "\n";
    for (const QScreen *sc : QGuiApplication::screens()) {
        const QRect g = sc->geometry(); // device-independent pixels
        s += QString("%1: %2x%3+%4+%5 @ %6 Hz, ratio %7, %8 dpi, %9\n")
                 .arg(sc->name()).arg(g.width()).arg(g.height()).arg(g.x()).arg(g.y())
                 .arg(sc->refreshRate(), 0, 'f', 2).arg(sc->devicePixelRatio())
                 .arg(sc->physicalDotsPerInch(), 0, 'f', 0).arg(sc->manufacturer());
    }
    return s;
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QLabel label(describe());
    auto refresh = [&] { label.setText(describe()); };
    QObject::connect(&app, &QGuiApplication::screenAdded, &label, refresh);
    QObject::connect(&app, &QGuiApplication::screenRemoved, &label, refresh);
    std::fputs(qPrintable(describe()), stdout);
    label.setMargin(20);
    label.show();
    if (qEnvironmentVariableIsSet("DEMO_QUIT")) // used by the automated test
        QTimer::singleShot(300, &app, &QApplication::quit);
    return app.exec();
}
