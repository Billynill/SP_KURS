# SP DBMS — Storage Engine (B\*-tree)

Модуль физического хранения для курсовой по системному программированию (вариант **B\*-tree**).

## Сборка

```bash
mkdir -p build && cd build
cmake ..
cmake --build .
./storage_demo
```

### Клиент–серверный кластер

```bash
cmake --build build
./build/sp_storage_node --port 9101 --id storage-0 --data data/shard0 &
./build/sp_storage_node --port 9102 --id storage-1 --data data/shard1 &
./build/sp_entrypoint --port 9000
./build/sp_client scripts/demo.sql    # пакетный режим
./build/sp_client                     # интерактивный режим
```

Подробнее: [docs/INFRA.md](docs/INFRA.md).

## Иерархия на диске

```
<root>/
  <database_name>/
    strings.pool          # string interning (один пул на БД)
    tables/
      <table_name>/
        schema.bin        # схема (типы, NOT NULL, INDEXED, DEFAULT)
        rows.bin          # записи (без дублирования в индексе)
        index_<col>.bstar # B*-дерево: ключ → offset в rows.bin
```

## API для команды (парсер / executor)

Подключение: `#include "storage_engine.hpp"`, линковка с `sp_storage`.

| Компонент | Назначение |
|-----------|------------|
| `SystemCatalog` | CREATE/DROP/USE database |
| `Database` | CREATE/DROP table, общий `StringPool` |
| `Table` | INSERT/UPDATE/DELETE/GET, поиск по индексу |
| `BStarTree` | B\*-индекс (ключ + offset) |

### Пример вставки

```cpp
sp::storage::SystemCatalog catalog("/path/to/data");
catalog.create_database("school");
catalog.use_database("school");

sp::storage::TableSchema schema;
schema.table_name = "users";
schema.columns = {
    {"id", sp::storage::ColumnType::Int, sp::storage::ColumnModifier::Indexed, std::nullopt},
    {"email", sp::storage::ColumnType::String, sp::storage::ColumnModifier::Indexed, std::nullopt},
    {"role", sp::storage::ColumnType::String, sp::storage::ColumnModifier::HasDefault,
     sp::storage::Value::make_string_ref(0)}, // ref задаётся после intern
};

catalog.active_database()->create_table(schema);
auto* t = catalog.active_database()->get_table("users");

uint32_t email = t->string_pool().intern("a@b.c");
sp::storage::RowHandle h;
t->insert_row({sp::storage::Value::make_int(1), sp::storage::Value::make_string_ref(email),
               sp::storage::Value::make_null()}, h); // NULL → DEFAULT для role
```

### Поиск по индексу

```cpp
auto key = sp::storage::IndexKey::from_value(sp::storage::Value::make_int(1),
                                             sp::storage::ColumnType::Int);
auto offsets = table->lookup_by_index("id", key);
```

## Реализованные требования

- Двухуровневая иерархия: система → БД → таблицы → записи в файлах
- **B\*-tree**: заполнение узлов ≥ 2/3, при переполнении — перераспределение с соседом, затем split
- **INDEXED**: уникальность, NOT NULL, автоиндекс на диске
- Индекс хранит только ключ и `offset` (без копии записи)
- **String interning**: `StringPool` на уровне БД, в записях — `uint32_t` ref
- **DEFAULT**: модификатор в схеме, подстановка при INSERT с пропущенным полем

## Интеграция

Слой SQL (парсер/executor) должен:

1. При `CREATE TABLE` собрать `TableSchema` и вызвать `Database::create_table`
2. Для строковых литералов вызывать `StringPool::intern` перед `insert_row`
3. Для `SELECT ... WHERE` по INDEXED-колонке — `lookup_by_index` / `lookup_range`
4. После операций — `catalog.persist()` (или точечно `table->persist()`)

---

## Query Engine (парсер, executor, RBAC)

Сборка (из корня репозитория):

```bash
mkdir -p build && cd build
cmake ..
cmake --build .
./sp_dbms              # интерактивный режим
./sp_dbms script.sql   # пакетный режим
ctest                  # storage_demo + query_smoke
```

### Поддерживаемый SQL

- Метаданные: `CREATE/DROP DATABASE`, `USE`
- DDL: `CREATE TABLE` (`INT`/`STRING`, `NOT NULL`, `INDEXED`, `DEFAULT`)
- DML: `INSERT ... VALUE (...)`, `UPDATE`, `DELETE`, `SELECT` (`*`, алиасы `AS`)
- WHERE: `==`, `!=`, `<`, `>`, `<=`, `>=`, `BETWEEN`, `LIKE` (regex), `AND`/`OR`, скобки
- Агрегаты: `SUM(col)`, `COUNT(col)`, `AVG(col)`
- RBAC: `CREATE USER`, `CREATE GROUP`, `ADD USER ... TO GROUP`, `GRANT`/`REVOKE`, `SET DEFAULT ... FOR USER|GROUP`, `LOGIN`, `AUTH`, `LOGOUT`
- Семантическая проверка: `include/query/semantic.hpp` (типы, столбцы, `INSERT` arity, `SELECT *` vs список)

Успешный `SELECT` печатает **JSON-массив объектов**. Ошибки: `ERROR: <описание>`.

### Пример сессии

```sql
CREATE USER admin PASSWORD "secret";
LOGIN admin PASSWORD "secret";
CREATE DATABASE school;
USE school;
GRANT READ ON school TO USER admin;
GRANT WRITE ON school TO USER admin;
GRANT CREATE_TABLE ON school TO USER admin;
CREATE TABLE users (id INT INDEXED, name STRING NOT NULL);
INSERT INTO users (id, name) VALUE (1, "Ann");
SELECT * FROM users WHERE id == 1;
```

### Структура модуля

| Путь | Назначение |
|------|------------|
| `include/query/lexer.hpp` | Лексер |
| `include/query/parser.hpp` | Парсер AST |
| `include/query/eval.hpp` | Вычисление WHERE |
| `include/query/engine.hpp` | Executor + интеграция со storage |
| `include/query/rbac/` | JWT, хэш паролей, ACL |
| `include/query_engine.hpp` | Точка входа для других команд |
