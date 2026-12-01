# PRD: Marketplace order import & POS issuance

Status: draft · Owner: sachakk3 · Last updated: 2026-12-01

## Problem

A marketplace order has to be brought into the system by a manager (web admin)
and handed over by a cashier (POS terminal). Today there is no shared source of
truth: without one, the same order can be imported twice, a re-import can clobber
an already-issued order, and a lost network response after issuance leaves the
cashier unsure whether the handover was recorded. Each of these is a real
business loss (duplicate fulfillments, orders reverting to "new" after handover,
double-checking by phone).

## Goals

- G1. Exactly one order per external marketplace ID exists after any number of
  import requests, including simultaneous imports against an empty database.
- G2. The import API response lets a client tell "created" apart from "already
  existed" without a second request.
- G3. Issuance is persisted and idempotent: repeating the issue command yields
  the same result; a concurrent import never downgrades an issued order.
- G4. Both clients (Angular web admin, Qt POS) render server state and converge
  to `issued` after a handover, including after a lost response that the client
  reconciles.

## Non-goals

- Multi-store / multi-tenant isolation — the task scopes a single preconfigured store; one implicit store is enough.
- Authentication / authorization — out of scope for the demo; all endpoints are open on localhost.
- Payments, stock reservation, refunds, order editing — not part of the import/issue flow.
- Push transport (SSE/WebSocket) — polling is sufficient and simpler to demonstrate.
- Updating stored payload on re-import — re-import is insert-only by design (see G3).
- Offline mode on the POS — the POS requires server connectivity; "unknown" is reconciled online.
- Localization beyond RU status labels on the two clients.

## Users and stories

| User | Story | Why it matters |
| ---- | ----- | -------------- |
| Manager | As a manager, I want to load a marketplace order file and be told whether it was created or already imported, so that I don't create duplicates. | Prevents double import. |
| Manager | As a manager, I want the list to refresh and show issuance done at the POS, so that web and cash register agree. | Shared source of truth. |
| Cashier | As a cashier, I want to open an order, hand it over, and get an unambiguous confirmation that never silently hangs the UI, so that I can continue serving customers. | Throughput + trust. |
| Cashier | As a cashier, if the confirmation is lost, I want to reconcile against the server, so that I know whether the order was actually issued. | No double handover / no false retry. |

## Requirements

1. The system must store orders keyed by a unique external marketplace ID and reject any second order with the same ID.
2. Importing the same file twice must leave exactly one order and must not change its status.
3. The import API must return a response that distinguishes a newly created order from an already-known one (distinct success signal).
4. Two import requests for the same new order, issued concurrently against an empty database, must yield exactly one created order and one "already existed" outcome.
5. The issue command must set the order status to issued and must be idempotent: calling it again on an issued order returns the same issued state.
6. If an import of an existing order and an issue of that same order overlap, the final status after a successful issue must be issued (import must never downgrade it).
7. Issuing an unknown external ID must be reported as not-found.
8. Malformed import input (invalid JSON or missing external ID) must be reported as a validation error.
9. The web admin must show an in-progress indicator during import and report one of: created, already existed, error.
10. The web admin must let the manager refresh the list on demand and must reflect issuance performed on the POS.
11. The POS must issue without blocking the UI and must show an in-progress "confirmation not yet received" state while the request is in flight.
12. On a lost/failed issue response, the POS must show an "unknown result" state and offer to reconcile with the server.
13. After reconciliation, if the order was issued server-side, the POS must display issued.
14. If the order window is closed while a request is in flight or its response is unknown, the POS must not lose the result and must surface the unknown state elsewhere (order list) so reconciliation is still possible.
15. The lost-response condition must be reproducible on demand without editing clients, and must be documented.

## Success metrics

| Metric | Current | Target | How measured |
| ------ | ------- | ------ | ------------ |
| Orders per external ID after concurrent import | n/a (no system) | exactly 1 | Go integration test + demo script |
| Distinct outcomes for 2 concurrent imports on empty DB | n/a | one `201`, one `200` | Integration test asserts status codes |
| Issue calls that change final state on repeat | n/a | 0 (idempotent) | Test: two issues -> both issued |
| Final status under import+issue race | n/a | `issued` | Test: concurrent import+issue |
| Manual verification scenarios passing | 0/3 | 3/3 | README "Проверка" section walked through |

## Risks and assumptions

- Assumption: the reviewer can run Go and npm locally; Qt 6 build is documented but may not be assembled in this environment.
- Assumption: a single SQLite file is an acceptable "preconfigured store" for the exercise.
- Risk: demonstrating true simultaneity is timing-dependent; mitigated by a stress variant (N=20) in tests and a deterministic lost-response switch.
- Risk: SQLite writer serialization may hide a race; mitigated by relying on the UNIQUE constraint + `ON CONFLICT` rather than a pre-check, proven by the N=20 test.
- Risk: Qt cannot be compiled here, so POS behavior is delivered as code + build docs, verified by review, not by an executed binary.

## Open questions

| Question | Owner | Needed by |
| -------- | ----- | --------- |
| None blocking; POS runtime verification depends on a machine with Qt 6 + CMake. | sachakk3 | before final demo |

## Rollout

No migration: fresh DB file created at startup; `make reset` drops it for the demo.
"Done" means: `make test` passes under `-race`, the demo script shows one order /
one `201` + one `200`, the Angular flow shows created/exists/error and live status,
and the Qt code + README reproduce unknown -> reconcile -> issued.

---

## Appendix A — Implemented design decisions (the "how")

Kept separate from requirements. These were agreed during the design grill.

- Backend: Go 1.26 + SQLite (WAL, `modernc.org/sqlite`, no cgo), port :8080.
- Schema: `orders(id PK, external_id TEXT UNIQUE NOT NULL, status TEXT, payload TEXT, created_at, updated_at)`; DDL via `CREATE TABLE IF NOT EXISTS` at startup; `DB_PATH` env.
- Import: single `INSERT ... ON CONFLICT(external_id) DO NOTHING`; `RowsAffected` -> `201 Created` (created) or `200 OK` (existing, `already_exists:true`).
- Issue: `POST /api/orders/{externalId}/issue` -> unconditional `UPDATE ... SET status='issued'` -> idempotent `200`; `404` if unknown.
- Read: `GET /api/orders`, `GET /api/orders/{externalId}`; list projects customer/total/items from stored payload (payload not returned in list).
- Lost-response: request header `X-Simulate-Drop-Response: 1`, honored only when `DEBUG_FAILURES=1`; after commit, `panic(http.ErrAbortHandler)` drops the connection.
- Angular 20 standalone + signals + `HttpClient`, `:4200` with dev proxy to `:8080`; import via file picker; manual refresh + 3 s poll.
- Qt 6 Widgets + Network, CMake; list + 5 s poll; detail dialog; central `OrderService` (QObject) owns network/state; async issue; unknown-state banner/row after dialog close.
- Fixture: `fixtures/marketplace-order.json` with `order_id` as the external ID.
- Tests: Go integration tests (concurrent import N=2 & N=20, idempotent issue, import-after-issue, race, 404/400) under `-race`.
- Demo: `scripts/demo-concurrent-import.sh` (bash + curl).
- Runner: Makefile targets `run-api`, `run-web`, `build-pos`, `reset`, `test`.
