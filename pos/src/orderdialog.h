#pragma once
#include <QDialog>

#include "order.h"

class OrderService;
class QLabel;
class QPushButton;
class QCheckBox;
class QTableWidget;

// Order detail window. It owns no network objects: it observes the shared
// OrderService, so closing the window never cancels or loses a pending result.
class OrderDialog : public QDialog {
    Q_OBJECT
public:
    OrderDialog(OrderService *service, const Order &order, bool initiallyUnknown,
                QWidget *parent = nullptr);

private slots:
    void onIssueClicked();
    void onReconcileClicked();

private:
    void applyOrder(const Order &order);
    void setBusy(bool busy);

    OrderService *m_service;
    QString m_externalId;

    QLabel *m_customerLabel = nullptr;
    QLabel *m_deliveryLabel = nullptr;
    QLabel *m_totalLabel = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_hintLabel = nullptr;
    QTableWidget *m_itemsTable = nullptr;
    QPushButton *m_issueButton = nullptr;
    QPushButton *m_reconcileButton = nullptr;
    QCheckBox *m_simulateDrop = nullptr;
    bool m_busy = false;
};
