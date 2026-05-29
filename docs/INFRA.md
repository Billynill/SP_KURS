# Инфраструктурный слой (клиент–сервер, кластер, логи, телеметрия)

Зона ответственности: режимы запуска, отказоустойчивость, клиент–сервер, entrypoint/storage, heartbeat, async GUID, access logs, метрики.

## Состав приложений

| Бинарник | Назначение |
|----------|------------|
| `sp_client` | Лёгкий терминал: интерактивный режим или пакетный (`sp_client script.sql`) |
| `sp_entrypoint` | Многопоточный балансировщик, шардирование, heartbeat, агрегация метрик |
| `sp_storage_node` | Узел хранения: исполнение запросов, access log, метрики, async-очередь |
| `storage_demo` | Тест storage engine (как раньше) |

## Режимы клиента

```text
sp_client                      # интерактивно, команды до ';'
sp_client scripts\demo.sql     # пакетный режим
sp_client --host 127.0.0.1 --port 9000
```

Дополнительные команды клиента:

- `GET_STATUS <uuid>;` — статус асинхронной операции
- `METRICS;` — телеметрия кластера (агрегат с entrypoint)

## Запуск кластера (Windows)

```powershell
cmake -S . -B build
cmake --build build --config Release
.\scripts\start_cluster.ps1
.\build\Release\sp_client.exe scripts\demo.sql
```

## Протокол

TCP, кадр: 4 байта длины (big-endian) + JSON.

Пример запроса:

```json
{"type":"query","client_id":"...","handler_id":"client","body":"CREATE DATABASE school;"}
```

Ответ (синхронный):

```json
{"ok":true,"data":"...","status_code":200}
```

Ответ (асинхронный, долгие DDL/массовый INSERT):

```json
{"ok":true,"async":true,"job_id":"<uuid-v4>","status_code":202}
```

## Шардирование

Entrypoint извлекает ключ шарда из SQL (`USE db`, `CREATE DATABASE db`, `db.table`) и выбирает storage через `hash(key) % alive_nodes`. Без ключа — round-robin.

## Heartbeat

Каждые N мс entrypoint шлёт `PING` на storage. При таймауте выполняется `spawn_command` узла (перезапуск процесса).

Динамическое добавление узла (stdin entrypoint):

```text
ADD_NODE storage-2 127.0.0.1 9103
DROP_NODE storage-1
```

## Access Logs

Формат строки (`logs/*.log`):

```text
start|finish|client_id|handler_id|status_code|request_body
```

## Телеметрия

На каждом storage и entrypoint: `current_rps`, `avg_rps_10m`, `max_rps_10m`, `avg_latency_ms_10s`, `error_rate_1m`.

Entrypoint каждые 5 с печатает агрегат в консоль; клиент — по команде `METRICS;`.

## Интеграция с SQL-слоем

Реализация запросов: `sp::server::IQueryExecutor`. Сейчас подключён `StorageQueryExecutor` (админ-команды + заглушка). Команда парсера должна реализовать `execute(sql)` и быть зарегистрирована в `RequestHandler`.

## Отказоустойчивость

- `install_crash_guards()` + `run_safe` на границах потоков
- Ошибки сети/парсинга → JSON с `ok:false`, без `std::terminate` из запроса
