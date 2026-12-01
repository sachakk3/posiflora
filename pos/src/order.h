#pragma once
#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QList>
#include <QString>

struct OrderItem {
    QString sku;
    QString name;
    int qty = 0;
    double price = 0.0;

    static OrderItem fromJson(const QJsonObject &o) {
        OrderItem it;
        it.sku = o.value(QStringLiteral("sku")).toString();
        it.name = o.value(QStringLiteral("name")).toString();
        it.qty = o.value(QStringLiteral("qty")).toInt();
        it.price = o.value(QStringLiteral("price")).toDouble();
        return it;
    }
};

struct Order {
    QString externalId;
    QString status; // "new" | "issued"
    QString customer;
    QString phone;
    double total = 0.0;
    QString currency;
    int itemCount = 0;
    QDateTime createdAt;
    QDateTime updatedAt;
    QString deliveryType;
    QString deliveryPoint;
    QList<OrderItem> items;

    bool isIssued() const { return status == QLatin1String("issued"); }

    static Order fromJson(const QJsonObject &o) {
        Order r;
        r.externalId = o.value(QStringLiteral("external_id")).toString();
        r.status = o.value(QStringLiteral("status")).toString();
        r.customer = o.value(QStringLiteral("customer")).toString();
        r.phone = o.value(QStringLiteral("phone")).toString();
        r.total = o.value(QStringLiteral("total")).toDouble();
        r.currency = o.value(QStringLiteral("currency")).toString();
        r.itemCount = o.value(QStringLiteral("item_count")).toInt();
        r.createdAt = QDateTime::fromString(o.value(QStringLiteral("created_at")).toString(), Qt::ISODateWithMs);
        r.updatedAt = QDateTime::fromString(o.value(QStringLiteral("updated_at")).toString(), Qt::ISODateWithMs);

        const QJsonObject d = o.value(QStringLiteral("delivery")).toObject();
        r.deliveryType = d.value(QStringLiteral("type")).toString();
        r.deliveryPoint = d.value(QStringLiteral("point")).toString();

        const QJsonArray items = o.value(QStringLiteral("items")).toArray();
        r.items.reserve(items.size());
        for (const QJsonValue &v : items) {
            r.items.append(OrderItem::fromJson(v.toObject()));
        }
        return r;
    }

    static QString statusLabel(const QString &status) {
        if (status == QLatin1String("issued")) return QStringLiteral("Выдан");
        if (status == QLatin1String("new")) return QStringLiteral("Новый");
        return status;
    }
};
