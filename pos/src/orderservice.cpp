#include "orderservice.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

#include "config.h"

static constexpr int kTransferTimeoutMs = 5000;

OrderService::OrderService(QObject *parent)
    : QObject(parent), m_baseUrl(Config::apiBaseUrl()) {}

void OrderService::fetchOrders() {
    QNetworkRequest req(QUrl(m_baseUrl + QStringLiteral("/api/orders")));
    req.setTransferTimeout(kTransferTimeoutMs);

    QNetworkReply *reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit listFailed(reply->errorString());
            return;
        }
        const QJsonObject root = QJsonDocument::fromJson(reply->readAll()).object();
        QList<Order> list;
        const QJsonArray arr = root.value(QStringLiteral("orders")).toArray();
        list.reserve(arr.size());
        for (const QJsonValue &v : arr) {
            list.append(Order::fromJson(v.toObject()));
        }
        emit ordersFetched(list);
    });
}

void OrderService::fetchOrder(const QString &externalId) {
    const QUrl url(m_baseUrl + QStringLiteral("/api/orders/")
                   + QString::fromUtf8(QUrl::toPercentEncoding(externalId)));
    QNetworkRequest req(url);
    req.setTransferTimeout(kTransferTimeoutMs);

    QNetworkReply *reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, externalId]() {
        reply->deleteLater();
        const QVariant statusVar = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
        const int httpStatus = statusVar.isValid() ? statusVar.toInt() : 0;

        if (httpStatus == 404) {
            emit fetchOrderFailed(externalId, QStringLiteral("Заказ не найден на сервере"));
            return;
        }
        if (reply->error() != QNetworkReply::NoError || httpStatus != 200) {
            emit fetchOrderFailed(externalId, reply->errorString());
            return;
        }
        const QJsonObject o = QJsonDocument::fromJson(reply->readAll()).object();
        emit orderFetched(Order::fromJson(o));
    });
}

void OrderService::issue(const QString &externalId, bool simulateDropResponse) {
    const QUrl url(m_baseUrl + QStringLiteral("/api/orders/")
                   + QString::fromUtf8(QUrl::toPercentEncoding(externalId))
                   + QStringLiteral("/issue"));
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(kTransferTimeoutMs);
    if (simulateDropResponse) {
        req.setRawHeader("X-Simulate-Drop-Response", "1");
    }

    QNetworkReply *reply = m_nam.post(req, QByteArray());
    connect(reply, &QNetworkReply::finished, this, [this, reply, externalId]() {
        reply->deleteLater();

        const QVariant statusVar = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute);
        const int httpStatus = statusVar.isValid() ? statusVar.toInt() : 0;

        // No HTTP status + transport error => we genuinely do not know whether
        // the server committed the issue (e.g. dropped response, timeout).
        if (httpStatus == 0 && reply->error() != QNetworkReply::NoError) {
            emit issueUnknown(externalId, reply->errorString());
            return;
        }
        if (httpStatus == 404) {
            emit issueFailed(externalId, QStringLiteral("Заказ не найден"));
            return;
        }
        if (httpStatus == 200) {
            const QJsonObject o = QJsonDocument::fromJson(reply->readAll()).object();
            emit issueSucceeded(externalId, Order::fromJson(o));
            return;
        }
        emit issueFailed(externalId, reply->errorString());
    });
}
