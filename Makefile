# Posiflora — marketplace order import & POS issuance demo.
#
# Common flows:
#   make test                      # Go integration tests under -race
#   make run-api                   # API on :8080, DB at server/data/app.db
#   make run-web                   # Angular dev server on :4200 (proxies /api)
#   make build-pos                 # Qt 6 POS binary into pos/build/
#   make reset                     # drop the demo database
#   make demo                      # two concurrent imports of the fixture
#
# Enable the deterministic lost-response switch for the demo:
#   make run-api DEBUG_FAILURES=1

SHELL := /bin/bash

PORT           ?= 8080
DB_PATH        ?= ./data/app.db
DEBUG_FAILURES ?= 0
API            ?= http://localhost:$(PORT)

.PHONY: help test run-api run-web build-web build-pos reset demo

help:
	@echo "Targets:"
	@echo "  test        run Go tests with -race"
	@echo "  run-api     start the Go API (PORT=$(PORT), DB_PATH=$(DB_PATH))"
	@echo "  run-web     start the Angular admin on :4200"
	@echo "  build-web   production build of the Angular admin"
	@echo "  build-pos   build the Qt 6 POS application (requires Qt 6 + CMake)"
	@echo "  reset       delete the demo database"
	@echo "  demo        run scripts/demo-concurrent-import.sh against $(API)"
	@echo ""
	@echo "Set DEBUG_FAILURES=1 to enable X-Simulate-Drop-Response on run-api."

test:
	cd server && go test -race ./...

run-api:
	cd server && PORT=$(PORT) DB_PATH=$(DB_PATH) DEBUG_FAILURES=$(DEBUG_FAILURES) go run ./cmd/api

run-web:
	cd web && npm start

build-web:
	cd web && npm run build

build-pos:
	cmake -S pos -B pos/build
	cmake --build pos/build --parallel

reset:
	rm -f server/data/app.db server/data/app.db-shm server/data/app.db-wal

demo:
	API=$(API) scripts/demo-concurrent-import.sh
