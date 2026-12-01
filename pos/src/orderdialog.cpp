#include "orderdialog.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

#include "orderservice.h"

OrderDialog::OrderDialog(OrderService *service, const Order &order, bool initiallyUnknown,
                         QWidget *parent)
    : QDialog(parent), m_service(service), m_externalId(order.externalId) {
    setWindowTitle(QStringLiteral("Заказ %1").arg(order.externalId));
    setModal(false);
    resize(540, 580);

    auto *root = new QVBoxLayout(this);

    auto *form = new QFormLayout();
    m_customerLabel = new QLabel(this);
    m_deliveryLabel = new QLabel(this);
    m_totalLabel = new QLabel(this);
    m_statusLabel = new QLabel(this);
    form->addRow(QStringLiteral("Клиент"), m_customerLabel);
    form->addRow(QStringLiteral("Доставка"), m_deliveryLabel);
    form->addRow(QStringLiteral("Сумма"), m_totalLabel);
    form->addRow(QStringLiteral("Статус"), m_statusLabel);
    root->addLayout(form);

    m_itemsTable = new QTableWidget(this);
    m_itemsTable->setColumnCount(4);
    m_itemsTable->setHorizontalHeaderLabels({QStringLiteral("SKU"), QStringLiteral("Товар"),
                                             QStringLiteral("Кол-во"), QStringLiteral("Цена")});
    m_itemsTable->horizontalHeader()->setStretchLastSection(true);
    m_itemsTable->verticalHeader()->setVisible(false);
    m_itemsTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    root->addWidget(m_itemsTable, 1);

    m_hintLabel = new QLabel(this);
    m_hintLabel->setWordWrap(true);
    root->addWidget(m_hintLabel);

    auto *buttons = new QHBoxLayout();
    m_simulateDrop = new QCheckBox(QStringLiteral("Симулировать потерю ответа"), this);
    m_simulateDrop->setToolTip(QStringLiteral(
        "Dev: сервер сохранит выдачу и оборвёт ответ (нужен запуск API с "
        "DEBUG_FAILURES=1). Затем нажмите «Сверить с сервером»."));
    buttons->addWidget(m_simulateDrop);
    buttons->addStretch(1);

    m_reconcileButton = new QPushButton(QStringLiteral("Сверить с сервером"), this);
    m_issueButton = new QPushButton(QStringLiteral("Выдать"), this);
    m_issueButton->setDefault(true);
    buttons->addWidget(m_reconcileButton);
    buttons->addWidget(m_issueButton);
    root->addLayout(buttons);

    connect(m_issueButton, &QPushButton::clicked, this, &OrderDialog::onIssueClicked);
    connect(m_reconcileButton, &QPushButton::clicked, this, &OrderDialog::onReconcileClicked);

    // Filtered by external id. If this dialog is closed before a reply arrives,
    // these connections are torn down, but MainWindow is also subscribed to the
    // same service signals, so the outcome is still recorded.
    connect(m_service, &OrderService::issueSucceeded, this,
            [this](const QString &id, const Order &o) {
                if (id != m_externalId) return;
                setBusy(false);
                applyOrder(o);
                m_hintLabel->setText(QStringLiteral("Выдача подтверждена сервером."));
            });
    connect(m_service, &OrderService::issueUnknown, this,
            [this](const QString &id, const QString &reason) {
                if (id != m_externalId) return;
                setBusy(false);
                m_statusLabel->setText(QStringLiteral("Результат неизвестен"));
                m_hintLabel->setText(
                    QStringLiteral("Ответ не получен (%1). Нажмите «Сверить с сервером», "
                                   "чтобы узнать состояние.").arg(reason));
                m_reconcileButton->setEnabled(true);
            });
    connect(m_service, &OrderService::issueFailed, this,
            [this](const QString &id, const QString &reason) {
                if (id != m_externalId) return;
                setBusy(false);
                m_hintLabel->setText(QStringLiteral("Ошибка выдачи: %1").arg(reason));
            });
    connect(m_service, &OrderService::orderFetched, this, [this](const Order &o) {
        if (o.externalId != m_externalId) return;
        setBusy(false);
        applyOrder(o);
        m_hintLabel->setText(o.isIssued() ? QStringLiteral("Сверено: заказ уже выдан.")
                                          : QStringLiteral("Сверено: заказ ещё не выдан."));
    });
    connect(m_service, &OrderService::fetchOrderFailed, this,
            [this](const QString &id, const QString &reason) {
                if (id != m_externalId) return;
                setBusy(false);
                m_hintLabel->setText(QStringLiteral("Не удалось сверить: %1").arg(reason));
            });

    applyOrder(order);

    if (initiallyUnknown) {
        m_statusLabel->setText(QStringLiteral("Результат неизвестен"));
        m_hintLabel->setText(QStringLiteral(
            "Предыдущая попытка выдачи не подтверждена. Нажмите «Сверить с сервером»."));
        m_reconcileButton->setEnabled(true);
    }
}

void OrderDialog::setBusy(bool busy) {
    m_busy = busy;
    m_issueButton->setEnabled(!busy);
    m_reconcileButton->setEnabled(!busy);
    m_simulateDrop->setEnabled(!busy);
}

void OrderDialog::onIssueClicked() {
    if (m_busy) return;
    setBusy(true);
    m_statusLabel->setText(QStringLiteral("Выдача выполняется…"));
    m_hintLabel->setText(QStringLiteral("Подтверждение ещё не получено."));
    m_service->issue(m_externalId, m_simulateDrop->isChecked());
}

void OrderDialog::onReconcileClicked() {
    if (m_busy) return;
    setBusy(true);
    m_statusLabel->setText(QStringLiteral("Сверка с сервером…"));
    m_hintLabel->setText(QStringLiteral("Запрашиваем текущее состояние."));
    m_service->fetchOrder(m_externalId);
}

void OrderDialog::applyOrder(const Order &order) {
    m_customerLabel->setText(order.phone.isEmpty()
                                 ? order.customer
                                 : QStringLiteral("%1, %2").arg(order.customer, order.phone));
    m_deliveryLabel->setText(order.deliveryPoint.isEmpty() ? order.deliveryType
                                                           : order.deliveryPoint);
    m_totalLabel->setText(QStringLiteral("%1 %2").arg(order.total).arg(order.currency));
    m_statusLabel->setText(Order::statusLabel(order.status));
    m_issueButton->setEnabled(!order.isIssued());

    m_itemsTable->setRowCount(order.items.size());
    for (int i = 0; i < order.items.size(); ++i) {
        const OrderItem &it = order.items.at(i);
        m_itemsTable->setItem(i, 0, new QTableWidgetItem(it.sku));
        m_itemsTable->setItem(i, 1, new QTableWidgetItem(it.name));
        m_itemsTable->setItem(i, 2, new QTableWidgetItem(QString::number(it.qty)));
        m_itemsTable->setItem(i, 3, new QTableWidgetItem(QString::number(it.price)));
    }
}
