# posiflora

Демо сквозного сценария «заказ маркетплейса → импорт в веб-админке → выдача на кассе»
из [`docs/PRD.md`](docs/PRD.md).

Три клиента/компонента работают с одним источником правды — Go API и SQLite:

| Каталог  | Что это | Стек |
| -------- | ------- | ---- |
| `server/` | REST API, гарантии уникальности и идемпотентности | Go 1.26, `net/http`, SQLite (`modernc.org/sqlite`, без cgo) |
| `web/`    | Админка: импорт файла, список заказов, автообновление | Angular 20 (standalone + signals) |
| `pos/`    | Касса: список заказов, карточка, асинхронная выдача, сверка | Qt 6 Widgets + Network, CMake |

> Как проверялся код, написанный с помощью ИИ, — см. [`docs/VERIFICATION.md`](docs/VERIFICATION.md).

## Разработка в devcontainer

Рекомендуемый способ получить Go 1.26, Node 22, Qt 6 и CMake одной командой —
открыть репозиторий в VS Code и выбрать **Reopen in Container**. Конфигурация
лежит в `.devcontainer/`:

- базовый образ `mcr.microsoft.com/devcontainers/base:ubuntu-24.04`;
- devcontainer-фичи: Go 1.26 и Node 22;
- в образе: `build-essential`, `cmake`, `qt6-base-dev` (Widgets + Network),
  `xvfb` и библиотеки для xcb-плагина Qt;
- `postCreateCommand` подтягивает Go-модули и npm-зависимости;
- проброшены порты `8080` (API) и `4200` (админка).

Внутри контейнера все команды ниже работают как есть, включая `make build-pos`.
Smoke-запуск POS без дисплея:

```bash
xvfb-run ./pos/build/posiflora_pos
# или
QT_QPA_PLATFORM=offscreen ./pos/build/posiflora_pos
```

Без devcontainer установите инструменты на хост:

```bash
sudo apt-get install -y build-essential cmake qt6-base-dev
```

## Быстрый старт

Требуется Go 1.26+ и Node.js 20+; Qt 6 + CMake нужны только для кассы.
Проще всего использовать devcontainer из раздела выше.

```bash
make test          # интеграционные тесты API под -race
make reset         # чистая БД перед демонстрацией
make run-api       # API на http://localhost:8080
make run-web       # админка на http://localhost:4200 (проксирует /api)
```

Первый запуск веб-админки требует зависимостей:

```bash
cd web && npm install
```

Касса (Linux, Qt 6 Widgets + Network):

```bash
make build-pos
./pos/build/posiflora_pos
```

Адрес API для кассы по умолчанию `http://localhost:8080`; переопределяется
переменной окружения `POSIFLORA_API`.

## API

| Метод | Путь | Назначение |
| ----- | ---- | ---------- |
| `GET`  | `/healthz` | liveness |
| `POST` | `/api/orders/import` | импорт файла маркетплейса; `201` — создан, `200` + `already_exists:true` — уже был |
| `POST` | `/api/orders/{externalId}/issue` | выдача; идемпотентна, `404` для неизвестного ID |
| `GET`  | `/api/orders` | список заказов |
| `GET`  | `/api/orders/{externalId}` | один заказ (используется для сверки) |

Внешний ID заказа — поле `order_id` во входном JSON. Первичная гарантия
уникальности — `UNIQUE(external_id)` в SQLite и `INSERT ... ON CONFLICT DO NOTHING`;
предварительной проверки «а есть ли уже такой?» нет, поэтому гонка не может
создать дубль.

Переменные окружения API: `PORT` (по умолчанию `8080`), `DB_PATH`
(`./data/app.db` относительно `server/`), `DEBUG_FAILURES=1` — включает
детерминированную симуляцию потери ответа (см. ниже).

## Проверка

Ниже — три сценария из PRD и способ их воспроизвести.

### 1. Конкурентный импорт: ровно один заказ, один `201` и один `200`

```bash
make reset
make run-api &            # отдельный терминал
make demo
```

`scripts/demo-concurrent-import.sh` отправляет два одновременных импорта
`fixtures/marketplace-order.json` и печатает коды ответов. Ожидаемо:

```text
request A: HTTP 201  {"order":{...},"already_exists":false}
request B: HTTP 200  {"order":{...},"already_exists":true}
```

в списке `GET /api/orders` — ровно один заказ. То же покрыто тестом
`TestConcurrentImportOnEmptyDB` с N=20.

Ручной вариант:

```bash
curl -i -X POST http://localhost:8080/api/orders/import \
  -H 'Content-Type: application/json' \
  --data-binary @fixtures/marketplace-order.json
```

### 2. Идемпотентная выдача и импорт после выдачи

```bash
curl -i -X POST http://localhost:8080/api/orders/MP-100500/issue   # 200, status=issued
curl -i -X POST http://localhost:8080/api/orders/MP-100500/issue   # снова 200, issued
curl -i -X POST http://localhost:8080/api/orders/import \
  -H 'Content-Type: application/json' \
  --data-binary @fixtures/marketplace-order.json                    # 200, статус остался issued
```

Покрыто тестами `TestIssueIsIdempotent`, `TestImportAfterIssueKeepsIssued`,
`TestConcurrentImportAndIssueFinalIssued`.

Веб-админка: импорт показывает «Заказ создан» / «Заказ уже был импортирован» /
текст ошибки и отражает смену статуса после выдачи на кассе (опрос раз в 3 с плюс
кнопка «Обновить»).

### 3. Потерянный ответ → «результат неизвестен» → сверка → `issued`

Сценарий воспроизводится без правки клиентов. Сервер должен быть запущен с
`DEBUG_FAILURES=1`, чтобы понимать заголовок `X-Simulate-Drop-Response: 1`:

```bash
make run-api DEBUG_FAILURES=1
```

**На кассе:** откройте заказ, включите чекбокс «Симулировать потерю ответа» и
нажмите «Выдать». Сервер фиксирует выдачу и обрывает соединение, поэтому касса
показывает «Результат неизвестен» и предлагает «Сверить с сервером». После сверки
заказ отображается как «Выдан». Если закрыть карточку до ответа, состояние
«результат неизвестен» остаётся в списке заказов, и сверка доступна оттуда же.

**Через curl:**

```bash
curl -sS -i -X POST http://localhost:8080/api/orders/MP-100500/issue \
  -H 'X-Simulate-Drop-Response: 1'
# curl: (52) Empty reply from server  — ответ потерян

curl -s http://localhost:8080/api/orders/MP-100500
# {"external_id":"MP-100500","status":"issued",...}
```

На сервере выдача уже закоммичена, клиент видит транспортную ошибку — именно это
касса трактует как «результат неизвестен», а не как отказ.

Покрыто тестом `TestDroppedResponseKeepsIssued`.

## Структура

- `server/internal/orders/store.go` — схема, `Import` (`ON CONFLICT DO NOTHING`),
  идемпотентный `Issue`, чтение.
- `server/internal/orders/handlers.go` — HTTP-слой, коды `201`/`200`, `400`,
  `404` и переключатель потери ответа.
- `web/src/app/` — импорт файла, список, статусы, опрос.
- `pos/src/` — `OrderService` владеет сетью и переживает закрытие карточки,
  `MainWindow` хранит список и «неизвестные» заказы, `OrderDialog` — карточка.
- `fixtures/marketplace-order.json` — пример заказа маркетплейса.
