#include "mainwindow.h"

#include <QAbstractItemView>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include "orderdialog.h"
#include "orderservice.h"

namespace {
const char *kBannerNeutral =
    "padding:8px;border-radius:6px;background:#fffbeb;color:#92400e;";
const char *kBannerSuccess =
    "padding:8px;border-radius:6px;background:#ecfdf5;color:#047857;";
const char *kBannerError =
    "padding:8px;border-radius:6px;background:#fef2f2;color:#991b1b;";
} // namespace

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("Posiflora — касса"));
    m_service = new OrderService(this);

    auto *central = new QWidget(this);
    auto *root = new QVBoxLayout(central);
    setCentralWidget(central);

    auto *top = new QHBoxLayout();
    auto *title = new QLabel(QStringLiteral("Заказы"), this);
    title->setStyleSheet(QStringLiteral("font-size:18px;font-weight:600;"));
    m_reconcileButton = new QPushButton(QStringLiteral("Сверить с сервером"), this);
    m_reconcileButton->setVisible(false);
    auto *refreshBtn = new QPushButton(QStringLiteral("Обновить"), this);
    top->addWidget(title);
    top->addStretch(1);
    top->addWidget(m_reconcileButton);
    top->addWidget(refreshBtn);
    root->addLayout(top);

    m_banner = new QLabel(this);
    m_banner->setWordWrap(true);
    m_banner->setVisible(false);
    root->addWidget(m_banner);

    m_table = new QTableWidget(this);
    m_table->setColumnCount(6);
    m_table->setHorizontalHeaderLabels({QStringLiteral("Внешний ID"), QStringLiteral("Клиент"),
                                        QStringLiteral("Позиций"), QStringLiteral("Сумма"),
                                        QStringLiteral("Статус"), QStringLiteral("Обновлён")});
    m_table->horizontalHeader()->setStretchLastSection(true);
    m_table->verticalHeader()->setVisible(false);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    root->addWidget(m_table, 1);

    connect(refreshBtn, &QPushButton::clicked, this, &MainWindow::refresh);
    connect(m_reconcileButton, &QPushButton::clicked, this, &MainWindow::onReconcileClicked);
    connect(m_table, &QTableWidget::doubleClicked, this, &MainWindow::openSelectedOrder);

    connect(m_service, &OrderService::ordersFetched, this, &MainWindow::onOrdersFetched);
    connect(m_service, &OrderService::listFailed, this, &MainWindow::onListFailed);
    connect(m_service, &OrderService::issueSucceeded, this, &MainWindow::onIssueSucceeded);
    connect(m_service, &OrderService::issueUnknown, this, &MainWindow::onIssueUnknown);
    connect(m_service, &OrderService::issueFailed, this, &MainWindow::onIssueFailed);
    connect(m_service, &OrderService::orderFetched, this, &MainWindow::onOrderFetched);

    m_timer = new QTimer(this);
    m_timer->setInterval(5000); // auto-refresh so POS sees web imports / issues
    connect(m_timer, &QTimer::timeout, this, &MainWindow::refresh);
    m_timer->start();

    refresh();
}

void MainWindow::refresh() { m_service->fetchOrders(); }

void MainWindow::onOrdersFetched(const QList<Order> &orders) {
    m_orders = orders;
    rebuildTable();
}

void MainWindow::rebuildTable() {
    m_table->setRowCount(m_orders.size());
    for (int i = 0; i < m_orders.size(); ++i) {
        const Order &o = m_orders.at(i);

        auto *idItem = new QTableWidgetItem(o.externalId);
        idItem->setData(Qt::UserRole, o.externalId);
        m_table->setItem(i, 0, idItem);
        m_table->setItem(i, 1, new QTableWidgetItem(o.customer));
        m_table->setItem(i, 2, new QTableWidgetItem(QString::number(o.itemCount)));
        m_table->setItem(i, 3,
                         new QTableWidgetItem(QStringLiteral("%1 %2").arg(o.total).arg(o.currency)));

        // Once an issue response is lost, the server may already be "issued",
        // but from the cashier's point of view the outcome is still unknown
        // until reconciliation. Show that state instead of "Выдан" so the row
        // does not look like a confirmed handover.
        const QString status = m_unknown.contains(o.externalId)
                                   ? QStringLiteral("Результат неизвестен")
                                   : Order::statusLabel(o.status);
        m_table->setItem(i, 4, new QTableWidgetItem(status));

        m_table->setItem(i, 5,
                         new QTableWidgetItem(
                             o.updatedAt.toLocalTime().toString(QStringLiteral("dd.MM.yyyy HH:mm:ss"))));
    }
}

void MainWindow::onListFailed(const QString &reason) {
    m_banner->setStyleSheet(QString::fromLatin1(kBannerError));
    m_banner->setText(QStringLiteral("Не удалось обновить список: %1").arg(reason));
    m_banner->setVisible(true);
}

void MainWindow::onIssueSucceeded(const QString &externalId, const Order &order) {
    m_unknown.remove(externalId);
    if (m_lastUnknownId == externalId) {
        m_lastUnknownId.clear();
    }
    for (Order &o : m_orders) {
        if (o.externalId == externalId) {
            o = order;
        }
    }
    rebuildTable();
    m_banner->setStyleSheet(QString::fromLatin1(kBannerSuccess));
    m_banner->setText(QStringLiteral("Заказ %1 выдан.").arg(externalId));
    m_banner->setVisible(true);
    updateReconcileButton();
    refresh();
}

void MainWindow::onIssueUnknown(const QString &externalId, const QString &reason) {
    m_unknown.insert(externalId);
    m_lastUnknownId = externalId;
    rebuildTable();
    m_banner->setStyleSheet(QString::fromLatin1(kBannerNeutral));
    m_banner->setText(QStringLiteral(
        "Результат выдачи заказа %1 неизвестен (%2). Нажмите «Сверить с сервером».")
        .arg(externalId, reason));
    m_banner->setVisible(true);
    updateReconcileButton();
}

void MainWindow::onIssueFailed(const QString &externalId, const QString &reason) {
    m_unknown.remove(externalId);
    if (m_lastUnknownId == externalId) {
        m_lastUnknownId.clear();
    }
    rebuildTable();
    m_banner->setStyleSheet(QString::fromLatin1(kBannerError));
    m_banner->setText(QStringLiteral("Не удалось выдать заказ %1: %2")
                          .arg(externalId, reason));
    m_banner->setVisible(true);
    updateReconcileButton();
}

void MainWindow::onReconcileClicked() {
    if (m_lastUnknownId.isEmpty()) {
        return;
    }
    m_banner->setStyleSheet(QString::fromLatin1(kBannerNeutral));
    m_banner->setText(QStringLiteral("Сверка с сервером по заказу %1…").arg(m_lastUnknownId));
    m_service->fetchOrder(m_lastUnknownId);
}

void MainWindow::onOrderFetched(const Order &order) {
    for (Order &o : m_orders) {
        if (o.externalId == order.externalId) {
            o = order;
        }
    }
    // A successful fetch resolves the ambiguity regardless of the status we
    // got back: either it was issued, or we now know it was not.
    m_unknown.remove(order.externalId);
    if (m_lastUnknownId == order.externalId) {
        m_lastUnknownId.clear();
    }
    if (order.isIssued()) {
        m_banner->setStyleSheet(QString::fromLatin1(kBannerSuccess));
        m_banner->setText(QStringLiteral("Сверено: заказ %1 уже выдан.").arg(order.externalId));
    } else {
        m_banner->setStyleSheet(QString::fromLatin1(kBannerNeutral));
        m_banner->setText(QStringLiteral("Сверено: заказ %1 ещё не выдан.").arg(order.externalId));
    }
    m_banner->setVisible(true);
    rebuildTable();
    updateReconcileButton();
}

void MainWindow::updateReconcileButton() {
    m_reconcileButton->setVisible(!m_lastUnknownId.isEmpty());
    if (!m_lastUnknownId.isEmpty()) {
        m_reconcileButton->setToolTip(QStringLiteral("Сверить заказ %1").arg(m_lastUnknownId));
    }
}

void MainWindow::openSelectedOrder() {
    const int row = m_table->currentRow();
    if (row < 0 || !m_table->item(row, 0)) {
        return;
    }
    const QString id = m_table->item(row, 0)->data(Qt::UserRole).toString();
    const Order *order = findOrder(id);
    if (!order) {
        return;
    }
    auto *dlg = new OrderDialog(m_service, *order, m_unknown.contains(id), this);
    dlg->setAttribute(Qt::WA_DeleteOnClose);
    dlg->show();
}

const Order *MainWindow::findOrder(const QString &externalId) const {
    for (const Order &o : m_orders) {
        if (o.externalId == externalId) {
            return &o;
        }
    }
    return nullptr;
}
