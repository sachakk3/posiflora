#pragma once
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>

#include "order.h"

// Central owner of all network traffic and order state. It outlives any single
// dialog, so an issue request that completes after the order window was closed
// is still delivered to the main window instead of being lost.
class OrderService : public QObject {
    Q_OBJECT
public:
    explicit OrderService(QObject *parent = nullptr);

    void fetchOrders();
    void fetchOrder(const QString &externalId);

    // simulateDropResponse adds X-Simulate-Drop-Response: 1 so a DEBUG_FAILURES
    // server commits the issue then drops the connection (lost-response demo).
    void issue(const QString &externalId, bool simulateDropResponse);

signals:
    void ordersFetched(const QList<Order> &orders);
    void listFailed(const QString &reason);

    void orderFetched(const Order &order);
    void fetchOrderFailed(const QString &externalId, const QString &reason);

    void issueSucceeded(const QString &externalId, const Order &order);
    void issueUnknown(const QString &externalId, const QString &reason);
    void issueFailed(const QString &externalId, const QString &reason);

private:
    QNetworkAccessManager m_nam;
    QString m_baseUrl;
};
