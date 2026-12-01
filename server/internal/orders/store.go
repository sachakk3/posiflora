package orders

import (
	"context"
	"database/sql"
	"encoding/json"
	"errors"
	"fmt"
	"time"

	_ "modernc.org/sqlite"
)

var (
	ErrInvalidInput = errors.New("invalid input")
	ErrNotFound     = errors.New("order not found")
)

// Store is the persistence layer. The import/idempotency guarantee lives in
// the database schema: UNIQUE(external_id) plus INSERT ... ON CONFLICT.
type Store struct {
	db *sql.DB
}

// Open opens (creating if needed) the SQLite database and ensures the schema.
func Open(path string) (*Store, error) {
	dsn := fmt.Sprintf(
		"file:%s?_pragma=busy_timeout(5000)&_pragma=journal_mode(WAL)&_pragma=synchronous(NORMAL)",
		path,
	)
	db, err := sql.Open("sqlite", dsn)
	if err != nil {
		return nil, err
	}
	// SQLite has a single writer. Pinning one connection avoids SQLITE_BUSY
	// noise; correctness never depends on it, only the UNIQUE constraint is.
	db.SetMaxOpenConns(1)

	if _, err := db.Exec(`CREATE TABLE IF NOT EXISTS orders (
		id          INTEGER PRIMARY KEY AUTOINCREMENT,
		external_id TEXT NOT NULL UNIQUE,
		status      TEXT NOT NULL,
		payload     TEXT NOT NULL,
		created_at  TEXT NOT NULL,
		updated_at  TEXT NOT NULL
	)`); err != nil {
		_ = db.Close()
		return nil, err
	}
	return &Store{db: db}, nil
}

func (s *Store) Close() error { return s.db.Close() }

// Import inserts the order if its external_id is unseen. It returns the stored
// order and whether it was created by this call. Two concurrent calls for the
// same id yield exactly one created order: the second INSERT conflicts and
// affects zero rows, so it reports created=false.
func (s *Store) Import(ctx context.Context, raw []byte) (Order, bool, error) {
	var m marketplaceOrder
	if err := json.Unmarshal(raw, &m); err != nil {
		return Order{}, false, fmt.Errorf("%w: %v", ErrInvalidInput, err)
	}
	if m.OrderID == "" {
		return Order{}, false, fmt.Errorf("%w: order_id is required", ErrInvalidInput)
	}

	now := time.Now().UTC().Format(time.RFC3339Nano)
	res, err := s.db.ExecContext(ctx,
		`INSERT INTO orders (external_id, status, payload, created_at, updated_at)
		 VALUES (?, ?, ?, ?, ?)
		 ON CONFLICT(external_id) DO NOTHING`,
		m.OrderID, StatusNew, string(raw), now, now)
	if err != nil {
		return Order{}, false, err
	}
	n, err := res.RowsAffected()
	if err != nil {
		return Order{}, false, err
	}

	order, err := s.get(ctx, m.OrderID)
	if err != nil {
		return Order{}, false, err
	}
	return order, n == 1, nil
}

// Issue sets the order to issued. It is idempotent: issuing an already issued
// order keeps the result issued. It never downgrades; import cannot either.
func (s *Store) Issue(ctx context.Context, externalID string) (Order, error) {
	now := time.Now().UTC().Format(time.RFC3339Nano)
	if _, err := s.db.ExecContext(ctx,
		`UPDATE orders SET status = ?, updated_at = ? WHERE external_id = ?`,
		StatusIssued, now, externalID); err != nil {
		return Order{}, err
	}
	return s.get(ctx, externalID)
}

// Get returns a single order or ErrNotFound.
func (s *Store) Get(ctx context.Context, externalID string) (Order, error) {
	return s.get(ctx, externalID)
}

// List returns all orders, newest first.
func (s *Store) List(ctx context.Context) ([]Order, error) {
	rows, err := s.db.QueryContext(ctx,
		`SELECT external_id, status, payload, created_at, updated_at
		 FROM orders ORDER BY created_at DESC, id DESC`)
	if err != nil {
		return nil, err
	}
	defer rows.Close()

	out := make([]Order, 0)
	for rows.Next() {
		o, err := scanOrder(rows)
		if err != nil {
			return nil, err
		}
		out = append(out, o)
	}
	return out, rows.Err()
}

func (s *Store) get(ctx context.Context, externalID string) (Order, error) {
	row := s.db.QueryRowContext(ctx,
		`SELECT external_id, status, payload, created_at, updated_at
		 FROM orders WHERE external_id = ?`, externalID)
	return scanOrder(row)
}

type rowScanner interface {
	Scan(dest ...any) error
}

func scanOrder(r rowScanner) (Order, error) {
	var (
		externalID, status, payload, createdAt, updatedAt string
	)
	if err := r.Scan(&externalID, &status, &payload, &createdAt, &updatedAt); err != nil {
		if errors.Is(err, sql.ErrNoRows) {
			return Order{}, ErrNotFound
		}
		return Order{}, err
	}

	var m marketplaceOrder
	_ = json.Unmarshal([]byte(payload), &m)

	o := Order{
		ExternalID: externalID,
		Status:     status,
		Customer:   m.Customer.Name,
		Phone:      m.Customer.Phone,
		Total:      m.Total,
		Currency:   m.Currency,
		ItemCount:  len(m.Items),
	}
	o.Delivery = Delivery{Type: m.Delivery.Type, Point: m.Delivery.Point}
	o.Items = make([]Item, 0, len(m.Items))
	for _, it := range m.Items {
		o.Items = append(o.Items, Item{SKU: it.SKU, Name: it.Name, Qty: it.Qty, Price: it.Price})
	}
	o.CreatedAt, _ = time.Parse(time.RFC3339Nano, createdAt)
	o.UpdatedAt, _ = time.Parse(time.RFC3339Nano, updatedAt)
	return o, nil
}
