package orders

import "time"

// Order status values. These are the canonical machine values; clients map
// them to human labels (Новый / Выдан).
const (
	StatusNew    = "new"
	StatusIssued = "issued"
)

// Order is the API representation of a stored order. Display fields
// (customer, total, ...) are projected from the stored raw payload.
type Order struct {
	ExternalID string    `json:"external_id"`
	Status     string    `json:"status"`
	CreatedAt  time.Time `json:"created_at"`
	UpdatedAt  time.Time `json:"updated_at"`
	Customer   string    `json:"customer"`
	Phone      string    `json:"phone"`
	Total      float64   `json:"total"`
	Currency   string    `json:"currency"`
	ItemCount  int       `json:"item_count"`
	Items      []Item    `json:"items"`
	Delivery   Delivery  `json:"delivery"`
}

// Item is a single line of the order, projected from the stored payload.
type Item struct {
	SKU   string  `json:"sku"`
	Name  string  `json:"name"`
	Qty   int     `json:"qty"`
	Price float64 `json:"price"`
}

// Delivery is the delivery or pickup descriptor, projected from the payload.
type Delivery struct {
	Type  string `json:"type"`
	Point string `json:"point"`
}

// marketplaceOrder mirrors the incoming marketplace JSON. Only the fields we
// project for display are declared; the whole document is stored verbatim as
// payload, so unknown fields are preserved.
type marketplaceOrder struct {
	OrderID     string `json:"order_id"`
	Marketplace string `json:"marketplace"`
	Customer    struct {
		Name  string `json:"name"`
		Phone string `json:"phone"`
	} `json:"customer"`
	Delivery struct {
		Type  string `json:"type"`
		Point string `json:"point"`
	} `json:"delivery"`
	Items []struct {
		SKU   string  `json:"sku"`
		Name  string  `json:"name"`
		Qty   int     `json:"qty"`
		Price float64 `json:"price"`
	} `json:"items"`
	Total     float64 `json:"total"`
	Currency  string  `json:"currency"`
	CreatedAt string  `json:"created_at"`
}
