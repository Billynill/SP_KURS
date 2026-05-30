# Курсовой проект: СУБД (вариант 3, B*-дерево)

## Сборка

```bash
cmake -S . -B build
cmake --build build
```

## Запуск

```bash
./build/storage_tests          # тесты storage
./build/prog                   # интерактивный режим
./build/prog scripts/demo.sql  # пример сценария
bash scripts/run_revert_demo.sh  # демонстрация REVERT
./build/dbms_server server --help  # сетевой сервер (модуль infrastructure)
```

## Модули

| Каталог | Назначение |
|---------|------------|
| `src/storage`, `include/storage` | Движок хранения, B*-индекс, string pool, WAL |
| `src/query`, `include/query` | Лексер, парсер, исполнитель SQL-подобных команд |
| `src/auth` | Пользователи, JWT, права на БД |
| `infrastructure/` | TCP-сервер, кластер, логи, метрики |

## Данные на диске

Рабочая папка по умолчанию: `data/`

- `catalog.txt` — список баз
- `databases/<имя>/tables/<таблица>/` — `schema.txt`, `data.bin`, `strings.pool`, `index_*.bstar`
- `wal/journal.wal` — журнал изменений (JSONL)
- `auth/` — пользователи и политики доступа

## Основные команды SQL-подобного языка

`CREATE/DROP DATABASE`, `USE`, `CREATE/DROP TABLE`, `INSERT`, `SELECT`, `DELETE`, `UPDATE`,  
`CREATE USER`, `LOGIN`, `GRANT`, `REVERT [таблица] yyyy.mm.dd-hh:mm:ss.msmsms;`

`SELECT` возвращает JSON-массив. Ключевые слова — только в нижнем регистре.

