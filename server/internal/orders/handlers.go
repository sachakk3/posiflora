package orders

import (
	"encoding/json"
	"errors"
	"io"
	"log"
	"net/http"
)

// Handler wires the HTTP API to the store.
type Handler struct {
	store *Store
	// debugFailures enables the deterministic "lost response" simulation.
	debugFailures bool
}

func NewHandler(store *Store, debugFailures bool) *Handler {
	return &Handler{store: store, debugFailures: debugFailures}
}

// Register mounts the API routes using Go 1.22+ method+path patterns.
func (h *Handler) Register(mux *http.ServeMux) {
	mux.HandleFunc("GET /healthz", func(w http.ResponseWriter, _ *http.Request) {
		w.WriteHeader(http.StatusOK)
	})
	mux.HandleFunc("GET /api/orders", h.listOrders)
	mux.HandleFunc("POST /api/orders/import", h.importOrder)
	mux.HandleFunc("GET /api/orders/{externalId}", h.getOrder)
	mux.HandleFunc("POST /api/orders/{externalId}/issue", h.issueOrder)
}

type importResponse struct {
	Order         Order `json:"order"`
	AlreadyExists bool  `json:"already_exists"`
}

type apiError struct {
	Error string `json:"error"`
	Code  string `json:"code"`
}

func (h *Handler) importOrder(w http.ResponseWriter, r *http.Request) {
	body, err := io.ReadAll(io.LimitReader(r.Body, 1<<20))
	if err != nil {
		writeError(w, http.StatusBadRequest, "VALIDATION", "cannot read request body")
		return
	}

	order, created, err := h.store.Import(r.Context(), body)
	if err != nil {
		if errors.Is(err, ErrInvalidInput) {
			writeError(w, http.StatusBadRequest, "VALIDATION", err.Error())
			return
		}
		writeError(w, http.StatusInternalServerError, "INTERNAL", err.Error())
		return
	}

	code := http.StatusOK
	if created {
		code = http.StatusCreated
	}
	writeJSON(w, code, importResponse{Order: order, AlreadyExists: !created})
}

func (h *Handler) issueOrder(w http.ResponseWriter, r *http.Request) {
	externalID := r.PathValue("externalId")

	order, err := h.store.Issue(r.Context(), externalID)
	if err != nil {
		if errors.Is(err, ErrNotFound) {
			writeError(w, http.StatusNotFound, "NOT_FOUND", "order not found")
			return
		}
		writeError(w, http.StatusInternalServerError, "INTERNAL", err.Error())
		return
	}

	// Deterministic lost-response simulation, gated behind DEBUG_FAILURES=1.
	// The issue above is already committed; aborting now drops the connection
	// so the client sees a transport error while the DB holds "issued".
	if h.debugFailures && r.Header.Get("X-Simulate-Drop-Response") == "1" {
		log.Printf("debug: dropping response for issued order %s", externalID)
		panic(http.ErrAbortHandler)
	}

	writeJSON(w, http.StatusOK, order)
}

func (h *Handler) getOrder(w http.ResponseWriter, r *http.Request) {
	order, err := h.store.Get(r.Context(), r.PathValue("externalId"))
	if err != nil {
		if errors.Is(err, ErrNotFound) {
			writeError(w, http.StatusNotFound, "NOT_FOUND", "order not found")
			return
		}
		writeError(w, http.StatusInternalServerError, "INTERNAL", err.Error())
		return
	}
	writeJSON(w, http.StatusOK, order)
}

func (h *Handler) listOrders(w http.ResponseWriter, r *http.Request) {
	list, err := h.store.List(r.Context())
	if err != nil {
		writeError(w, http.StatusInternalServerError, "INTERNAL", err.Error())
		return
	}
	writeJSON(w, http.StatusOK, map[string]any{"orders": list})
}

func writeJSON(w http.ResponseWriter, code int, v any) {
	w.Header().Set("Content-Type", "application/json; charset=utf-8")
	w.WriteHeader(code)
	_ = json.NewEncoder(w).Encode(v)
}

func writeError(w http.ResponseWriter, code int, errCode, msg string) {
	writeJSON(w, code, apiError{Error: msg, Code: errCode})
}
