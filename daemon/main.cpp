// SPDX-License-Identifier: GPL-3.0-or-later
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusError>
#include <QDir>
#include <QSocketNotifier>
#include <QStandardPaths>

#include <csignal>
#include <sys/signalfd.h>
#include <unistd.h>

#include "clock.h"
#include "recorder.h"
#include "service.h"

int main(int argc, char **argv)
{
    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGTERM);
    sigaddset(&mask, SIGINT);
    sigprocmask(SIG_BLOCK, &mask, nullptr); // before there are other threads

    QCoreApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("asteroid-ride"));
    QCommandLineParser parser;
    parser.addHelpOption();
    QCommandLineOption rides(QStringLiteral("rides"), QStringLiteral("Where the rides go"), QStringLiteral("dir"),
                             QDir::homePath() + QStringLiteral("/Rides"));
    QCommandLineOption state(QStringLiteral("state"), QStringLiteral("Where a ride is while it is recorded"),
                             QStringLiteral("dir"),
                             QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
                                 + QStringLiteral("/asteroid-ride"));
    QCommandLineOption settings(QStringLiteral("settings"), QStringLiteral("The settings"), QStringLiteral("file"),
                                QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                                    + QStringLiteral("/asteroid-ride/settings.ini"));
    QCommandLineOption replay(QStringLiteral("replay"), QStringLiteral("A journal instead of the sensors"),
                              QStringLiteral("file"));
    QCommandLineOption rate(QStringLiteral("rate"), QStringLiteral("Faster than time"), QStringLiteral("factor"),
                            QStringLiteral("1"));
    QCommandLineOption session(QStringLiteral("session"), QStringLiteral("Only the session bus, for tests"));
    QCommandLineOption patience(QStringLiteral("patience"),
                                QStringLiteral("Times the usual wait for a source of positions, for tests"),
                                QStringLiteral("factor"), QStringLiteral("1"));
    parser.addOptions({ rides, state, settings, replay, rate, session, patience });
    parser.process(app);
    const double r = parser.value(rate).toDouble();
    if (r > 1)
        Clock::setRate(r);

    int fd = signalfd(-1, &mask, SFD_CLOEXEC | SFD_NONBLOCK);
    QSocketNotifier notifier(fd, QSocketNotifier::Read);
    QObject::connect(&notifier, &QSocketNotifier::activated, &app, &QCoreApplication::quit);

    QDBusConnection bus = QDBusConnection::sessionBus();
    Recorder recorder({ { parser.value(rides).toStdString(), parser.value(state).toStdString() },
                        parser.value(settings), parser.value(replay),
                        parser.isSet(session) ? bus : QDBusConnection::systemBus(), bus,
                        parser.value(patience).toDouble() });
    Service service(&recorder);
    // The object before the name, whose owner is called right away; the journals
    // only with the name, which there is once.
    if (!bus.registerObject(QStringLiteral("/org/asteroidos/Ride"), &service,
                            QDBusConnection::ExportScriptableSlots | QDBusConnection::ExportScriptableSignals)
        || !bus.registerService(QStringLiteral("org.asteroidos.Ride"))) {
        qCritical("%s", qPrintable(bus.lastError().message()));
        return 1;
    }
    recorder.recover();
    return app.exec();
}
