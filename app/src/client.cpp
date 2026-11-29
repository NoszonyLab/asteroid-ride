// SPDX-License-Identifier: GPL-3.0-or-later
#include "client.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QJSEngine>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

static const QString kService = QStringLiteral("org.asteroidos.Ride");
static const QString kPath = QStringLiteral("/org/asteroidos/Ride");
static const QString kInterface = QStringLiteral("org.asteroidos.Ride1");

static QVariantMap parse(const QString &json)
{
    return QJsonDocument::fromJson(json.toUtf8()).object().toVariantMap();
}

static QDBusMessage message(const QString &method, const QVariantList &arguments)
{
    QDBusMessage m = QDBusMessage::createMethodCall(kService, kPath, kInterface, method);
    m.setArguments(arguments);
    return m;
}

Client::Client(QObject *parent)
    : QObject(parent)
    , m_watcher(kService, QDBusConnection::sessionBus(), QDBusServiceWatcher::WatchForUnregistration)
{
    QDBusConnection::sessionBus().connect(kService, kPath, kInterface, QStringLiteral("StateChanged"), this,
                                          SLOT(onState(QString)));
    connect(&m_watcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
        lost(QStringLiteral("rided ended"));
    });
    m_retry.setSingleShot(true);
    m_retry.setInterval(2000);
    connect(&m_retry, &QTimer::timeout, this, &Client::attach);
    attach();
}

void Client::attach()
{
    call(QStringLiteral("GetSettings"));
    auto *w = new QDBusPendingCallWatcher(
        QDBusConnection::sessionBus().asyncCall(message(QStringLiteral("Attach"), {})), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<QString> reply = *w;
        w->deleteLater();
        if (reply.isError()) {
            lost(reply.error().message());
            return;
        }
        m_connected = true;
        m_problem.clear();
        onState(reply.value());
        Q_EMIT connectedChanged();
    });
}

void Client::lost(const QString &why)
{
    qWarning("ride: %s", qPrintable(why));
    m_connected = false;
    m_problem = why;
    m_retry.start();
    Q_EMIT connectedChanged();
}

void Client::onState(const QString &json)
{
    m_state = parse(json);
    Q_EMIT stateChanged();
}

void Client::call(const QString &method, const QVariantList &arguments, const QJSValue &done)
{
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message(method, arguments)), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, method, done](QDBusPendingCallWatcher *w) {
        w->deleteLater();
        if (w->isError()) {
            qWarning("ride: %s: %s", qPrintable(method), qPrintable(w->error().message()));
            return;
        }
        const QVariantList answer = w->reply().arguments();
        const QString text = answer.isEmpty() ? QString() : answer.constFirst().toString();
        if (method == QLatin1String("GetSettings") || method == QLatin1String("SetSettings")) {
            m_settings = parse(text);
            Q_EMIT settingsChanged();
        }
        if (!done.isCallable())
            return;
        QJSEngine *engine = qjsEngine(this);
        const QJsonDocument doc = QJsonDocument::fromJson(text.toUtf8());
        QJSValue value(text);
        if (engine && doc.isObject())
            value = engine->toScriptValue(doc.object().toVariantMap());
        else if (engine && doc.isArray())
            value = engine->toScriptValue(doc.array().toVariantList());
        QJSValue(done).call({ value });
    });
}

void Client::set(const QString &key, const QVariant &value)
{
    const QJsonObject o{ { key, QJsonValue::fromVariant(value) } };
    call(QStringLiteral("SetSettings"), { QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)) });
}
