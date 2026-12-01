package main

import (
	"log"
	"net/http"
	"os"
	"path/filepath"

	"posiflora/server/internal/orders"
)

func main() {
	dbPath := env("DB_PATH", "./data/app.db")
	if err := os.MkdirAll(filepath.Dir(dbPath), 0o755); err != nil {
		log.Fatalf("create db dir: %v", err)
	}

	store, err := orders.Open(dbPath)
	if err != nil {
		log.Fatalf("open store: %v", err)
	}
	defer store.Close()

	debugFailures := os.Getenv("DEBUG_FAILURES") == "1"
	h := orders.NewHandler(store, debugFailures)
	mux := http.NewServeMux()
	h.Register(mux)

	addr := ":" + env("PORT", "8080")
	log.Printf("api listening on %s (db=%s, debug_failures=%v)", addr, dbPath, debugFailures)
	if err := http.ListenAndServe(addr, mux); err != nil {
		log.Fatal(err)
	}
}

func env(key, def string) string {
	if v := os.Getenv(key); v != "" {
		return v
	}
	return def
}
