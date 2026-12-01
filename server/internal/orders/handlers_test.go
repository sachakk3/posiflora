package orders_test

import (
	"bytes"
	"encoding/json"
	"fmt"
	"net/http"
	"net/http/httptest"
	"path/filepath"
	"sync"
	"testing"

	"posiflora/server/internal/orders"
)

const sampleOrderTmpl = `{
  "order_id": %q,
  "marketplace": "ozon",
  "customer": {"name": "Иван Петров", "phone": "+7 900 000-00-00"},
  "delivery": {"type": "pickup", "point": "ПВЗ Тверская, 1"},
  "items": [
    {"sku": "SKU-001", "name": "Кружка", "qty": 2, "price": 450.00},
    {"sku": "SKU-014", "name": "Термос", "qty": 1, "price": 1890.00}
  ],
  "total": 2790.00,
  "currency": "RUB"
}`

func sample(id string) []byte { return []byte(fmt.Sprintf(sampleOrderTmpl, id)) }

func newServer(t *testing.T) *httptest.Server {
	t.Helper()
	dir := t.TempDir()
	st, err := orders.Open(filepath.Join(dir, "test.db"))
	if err != nil {
		t.Fatalf("open store: %v", err)
	}
	t.Cleanup(func() { _ = st.Close() })

	mux := http.NewServeMux()
	orders.NewHandler(st, true).Register(mux)

	ts := httptest.NewServer(mux)
	t.Cleanup(ts.Close)
	return ts
}

func doPost(t *testing.T, url string, body []byte, headers map[string]string) (*http.Response, error) {
	t.Helper()
	req, err := http.NewRequest(http.MethodPost, url, bytes.NewReader(body))
	if err != nil {
		t.Fatalf("new request: %v", err)
	}
	req.Header.Set("Content-Type", "application/json")
	for k, v := range headers {
		req.Header.Set(k, v)
	}
	return http.DefaultClient.Do(req)
}

func mustStatus(t *testing.T, resp *http.Response, want int) {
	t.Helper()
	defer resp.Body.Close()
	if resp.StatusCode != want {
		t.Fatalf("status = %d, want %d", resp.StatusCode, want)
	}
}

func getOrder(t *testing.T, base, id string) orders.Order {
	t.Helper()
	resp, err := http.Get(base + "/api/orders/" + id)
	if err != nil {
		t.Fatalf("get order: %v", err)
	}
	defer resp.Body.Close()
	if resp.StatusCode != http.StatusOK {
		t.Fatalf("get order status = %d", resp.StatusCode)
	}
	var o orders.Order
	if err := json.NewDecoder(resp.Body).Decode(&o); err != nil {
		t.Fatalf("decode order: %v", err)
	}
	return o
}

func listOrders(t *testing.T, base string) []orders.Order {
	t.Helper()
	resp, err := http.Get(base + "/api/orders")
	if err != nil {
		t.Fatalf("list: %v", err)
	}
	defer resp.Body.Close()
	var body struct {
		Orders []orders.Order `json:"orders"`
	}
	if err := json.NewDecoder(resp.Body).Decode(&body); err != nil {
		t.Fatalf("decode list: %v", err)
	}
	return body.Orders
}

// TestImportDistinguishesCreateAndExisting checks 201 vs 200 and body flag.
func TestImportDistinguishesCreateAndExisting(t *testing.T) {
	ts := newServer(t)

	resp, err := doPost(t, ts.URL+"/api/orders/import", sample("MP-1"), nil)
	if err != nil {
		t.Fatal(err)
	}
	mustStatus(t, resp, http.StatusCreated)

	resp, err = doPost(t, ts.URL+"/api/orders/import", sample("MP-1"), nil)
	if err != nil {
		t.Fatal(err)
	}
	defer resp.Body.Close()
	if resp.StatusCode != http.StatusOK {
		t.Fatalf("second import status = %d, want 200", resp.StatusCode)
	}
	var ir struct {
		Order         orders.Order `json:"order"`
		AlreadyExists bool         `json:"already_exists"`
	}
	if err := json.NewDecoder(resp.Body).Decode(&ir); err != nil {
		t.Fatal(err)
	}
	if !ir.AlreadyExists {
		t.Fatal("already_exists should be true on re-import")
	}
	if ir.Order.Status != orders.StatusNew {
		t.Fatalf("status = %q, want new", ir.Order.Status)
	}
}

// TestConcurrentImportOnEmptyDB is the core guarantee: N simultaneous imports
// of the same file against an empty DB leave exactly one order and exactly one
// 201, the rest 200. N=20 proves it is not a 2-way fluke.
func TestConcurrentImportOnEmptyDB(t *testing.T) {
	ts := newServer(t)
	const n = 20

	type result struct {
		code int
		err  error
	}
	results := make(chan result, n)
	var wg sync.WaitGroup
	for i := 0; i < n; i++ {
		wg.Add(1)
		go func() {
			defer wg.Done()
			resp, err := doPost(t, ts.URL+"/api/orders/import", sample("MP-RACE"), nil)
			if err != nil {
				results <- result{err: err}
				return
			}
			_ = resp.Body.Close()
			results <- result{code: resp.StatusCode}
		}()
	}
	wg.Wait()
	close(results)

	var created, existed int
	for r := range results {
		if r.err != nil {
			t.Fatalf("request error: %v", r.err)
		}
		switch r.code {
		case http.StatusCreated:
			created++
		case http.StatusOK:
			existed++
		default:
			t.Fatalf("unexpected status %d", r.code)
		}
	}
	if created != 1 {
		t.Fatalf("want exactly one 201, got %d (200s=%d)", created, existed)
	}
	if existed != n-1 {
		t.Fatalf("want %d 200s, got %d", n-1, existed)
	}
	if got := len(listOrders(t, ts.URL)); got != 1 {
		t.Fatalf("want 1 order, got %d", got)
	}
}

// TestIssueIsIdempotent: repeating issue keeps status issued.
func TestIssueIsIdempotent(t *testing.T) {
	ts := newServer(t)
	if resp, err := doPost(t, ts.URL+"/api/orders/import", sample("MP-2"), nil); err != nil {
		t.Fatal(err)
	} else {
		mustStatus(t, resp, http.StatusCreated)
	}

	for i := 0; i < 2; i++ {
		resp, err := doPost(t, ts.URL+"/api/orders/MP-2/issue", nil, nil)
		if err != nil {
			t.Fatal(err)
		}
		defer resp.Body.Close()
		if resp.StatusCode != http.StatusOK {
			t.Fatalf("issue #%d status = %d", i+1, resp.StatusCode)
		}
		var o orders.Order
		if err := json.NewDecoder(resp.Body).Decode(&o); err != nil {
			t.Fatal(err)
		}
		if o.Status != orders.StatusIssued {
			t.Fatalf("issue #%d status = %q, want issued", i+1, o.Status)
		}
	}
}

// TestImportAfterIssueKeepsIssued: re-import must not downgrade an issued order.
func TestImportAfterIssueKeepsIssued(t *testing.T) {
	ts := newServer(t)
	if resp, err := doPost(t, ts.URL+"/api/orders/import", sample("MP-3"), nil); err != nil {
		t.Fatal(err)
	} else {
		mustStatus(t, resp, http.StatusCreated)
	}
	if resp, err := doPost(t, ts.URL+"/api/orders/MP-3/issue", nil, nil); err != nil {
		t.Fatal(err)
	} else {
		mustStatus(t, resp, http.StatusOK)
	}

	if resp, err := doPost(t, ts.URL+"/api/orders/import", sample("MP-3"), nil); err != nil {
		t.Fatal(err)
	} else {
		mustStatus(t, resp, http.StatusOK)
	}

	if got := getOrder(t, ts.URL, "MP-3"); got.Status != orders.StatusIssued {
		t.Fatalf("status after re-import = %q, want issued", got.Status)
	}
}

// TestConcurrentImportAndIssueFinalIssued races import and issue; final state
// must be issued.
func TestConcurrentImportAndIssueFinalIssued(t *testing.T) {
	ts := newServer(t)
	if resp, err := doPost(t, ts.URL+"/api/orders/import", sample("MP-4"), nil); err != nil {
		t.Fatal(err)
	} else {
		mustStatus(t, resp, http.StatusCreated)
	}

	var wg sync.WaitGroup
	wg.Add(2)
	go func() {
		defer wg.Done()
		if resp, err := doPost(t, ts.URL+"/api/orders/MP-4/issue", nil, nil); err == nil {
			_ = resp.Body.Close()
		}
	}()
	go func() {
		defer wg.Done()
		if resp, err := doPost(t, ts.URL+"/api/orders/import", sample("MP-4"), nil); err == nil {
			_ = resp.Body.Close()
		}
	}()
	wg.Wait()

	if got := getOrder(t, ts.URL, "MP-4"); got.Status != orders.StatusIssued {
		t.Fatalf("final status = %q, want issued", got.Status)
	}
}

func TestIssueUnknownIs404(t *testing.T) {
	ts := newServer(t)
	resp, err := doPost(t, ts.URL+"/api/orders/NOPE/issue", nil, nil)
	if err != nil {
		t.Fatal(err)
	}
	mustStatus(t, resp, http.StatusNotFound)
}

func TestBadJSONIs400(t *testing.T) {
	ts := newServer(t)
	resp, err := doPost(t, ts.URL+"/api/orders/import", []byte("{not json"), nil)
	if err != nil {
		t.Fatal(err)
	}
	mustStatus(t, resp, http.StatusBadRequest)
}

// TestMissingExternalIDIs400 covers the second half of PRD requirement 8:
// a well-formed JSON body without order_id is a validation error, not a panic.
func TestMissingExternalIDIs400(t *testing.T) {
	ts := newServer(t)
	body := []byte(`{"marketplace":"ozon","total":0,"items":[]}`)
	resp, err := doPost(t, ts.URL+"/api/orders/import", body, nil)
	if err != nil {
		t.Fatal(err)
	}
	mustStatus(t, resp, http.StatusBadRequest)
}

// TestDroppedResponseKeepsIssued reproduces the lost-response scenario: the
// server commits the issue then drops the connection; the client sees a
// transport error while a subsequent GET shows issued.
func TestDroppedResponseKeepsIssued(t *testing.T) {
	ts := newServer(t)
	if resp, err := doPost(t, ts.URL+"/api/orders/import", sample("MP-DROP"), nil); err != nil {
		t.Fatal(err)
	} else {
		mustStatus(t, resp, http.StatusCreated)
	}

	_, err := doPost(t, ts.URL+"/api/orders/MP-DROP/issue", nil, map[string]string{
		"X-Simulate-Drop-Response": "1",
	})
	if err == nil {
		t.Fatal("expected a transport error from the dropped response")
	}

	if got := getOrder(t, ts.URL, "MP-DROP"); got.Status != orders.StatusIssued {
		t.Fatalf("status after dropped response = %q, want issued", got.Status)
	}
}
