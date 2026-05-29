# Query Engine — соответствие заданию

## 1. Парсер и JSON (базовое)

| Требование | Статус | Реализация |
|------------|--------|------------|
| Лексер | ✅ | `src/query/lexer.cpp` |
| Парсер | ✅ | `src/query/parser.cpp` |
| Регистронезависимые ключевые слова | ✅ | |
| Запрет смешанного регистра (`CrEaTe`) | ✅ | `has_mixed_case()` |
| Строки в `"..."` | ✅ | |
| Команды завершаются `;` | ✅ | |
| CREATE/DROP DATABASE, USE | ✅ | |
| CREATE/DROP TABLE | ✅ | |
| INSERT, UPDATE, DELETE, SELECT | ✅ | |
| SELECT `*`, алиасы `AS` | ✅ | |
| JSON-массив объектов для SELECT | ✅ | `src/query/json.cpp` |
| Синтаксическая валидация | ✅ | парсер |
| Семантическая валидация | ✅ | `src/query/semantic.cpp` |
| Понятные ошибки | ✅ | `ERROR: ...` / `result.error` |

## 2. WHERE и агрегаты (#11, #12)

| Требование | Статус |
|------------|--------|
| AND, OR, скобки | ✅ |
| Сравнения ==, !=, <, >, <=, >= | ✅ |
| BETWEEN [lo, hi) | ✅ |
| LIKE (regex) | ✅ |
| SUM, COUNT, AVG | ✅ |
| Использование индекса (eq/range) | ✅ `eval.cpp` + executor |

## 3. RBAC (#9)

| Требование | Статус |
|------------|--------|
| Хэш пароля + соль | ✅ `rbac/crypto.cpp` |
| JWT при LOGIN | ✅ `rbac/jwt.cpp` |
| AUTH с JWT для сессии | ✅ |
| Проверка JWT на запросах | ✅ `authorize()` |
| GRANT / REVOKE | ✅ |
| Права: READ, WRITE, CREATE/DROP TABLE, DROP DATABASE | ✅ |
| Группы | ✅ `CREATE GROUP`, `ADD USER ... TO GROUP` |
| Права по умолчанию | ✅ `SET DEFAULT ... FOR USER\|GROUP` |
| Личные + групповые + default grants | ✅ `auth_store::check()` |
