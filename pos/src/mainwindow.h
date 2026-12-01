#pragma once
#include <QList>
#include <QMainWindow>
#include <QSet>

#include "order.h"

class OrderService;
class QLabel;
class QPushButton;
class QTableWidget;
class QTimer;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

private slots:
    void refresh();
    void onOrdersFetched(const QList<Order> &orders);
    void onListFailed(const QString &reason);
    void onIssueSucceeded(const QString &externalId, const Order &order);
    void onIssueUnknown(const QString &externalId, const QString &reason);
    void onIssueFailed(const QString &externalId, const QString &reason);
    void onOrderFetched(const Order &order);
    void onReconcileClicked();
    void openSelectedOrder();

private:
    void rebuildTable();
    void updateReconcileButton();
    const Order *findOrder(const QString &externalId) const;

    OrderService *m_service = nullptr;
    QTableWidget *m_table = nullptr;
    QLabel *m_banner = nullptr;
    QPushButton *m_reconcileButton = nullptr;
    QTimer *m_timer = nullptr;

    QList<Order> m_orders;
    QSet<QString> m_unknown;
    QString m_lastUnknownId;
};
