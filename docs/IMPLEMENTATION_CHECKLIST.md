# Implementation checklist

## Base task

- [x] Database collection level.
- [x] Table collection level.
- [x] Typed rows.
- [x] `INT` and `STRING` values.
- [x] `NOT_NULL`.
- [x] `INDEXED`.
- [x] B*+-tree index for variant 4.
- [x] File persistence.
- [x] Informative validation errors.
- [x] JSON output for `SELECT`.

## Additional tasks

### 2. String interning

Implemented with string pool and shared string references.

### 3. Client-server

Implemented with TCP server and TCP client.

### 5. Heartbeat

Implemented with storage node registry, TCP `PING/PONG`, failure counter, status output, log file, and restart command.

### 6. Async queue

Implemented with GUID tasks, queue, worker threads, `RUN`, `CHECK`, `RESULT`.

### 7. Access logs

Implemented JSON-lines logging with client id, handler id, request, timestamps, status and return code.

### 8. Telemetry

Implemented fixed-window metrics: current RPS, average/max RPS for 10 minutes, average processing time for 10 seconds, error rate for one minute.

### 9. RBAC/JWT

Implemented account storage, salted password hashes, JWT login, default rights, user rights, group rights and permission checking before SQL execution.

### 10. DEFAULT

Implemented `DEFAULT value` in table schema and missing-value substitution during insert.

### 11. Composite WHERE

Implemented `AND`, `OR`, parentheses, comparison operators without mandatory spaces.

### 12. Aggregates

Implemented `COUNT`, `SUM`, `AVG`, aliases and multiple aggregate expressions.

## Этап 13. Ручной SQL Lexer + AST

Добавлен отдельный слой синтаксического анализа:

- `SqlLexer` вручную разбивает SQL-запрос на токены: идентификаторы, ключевые слова, числа, строки, операторы, скобки и разделители.
- `SqlToken` хранит тип токена, исходный текст, позицию, строку и колонку.
- `SqlAst` описывает дерево верхнего уровня: вид команды, имена БД/таблицы, колонки, SELECT-элементы, INSERT-строки и WHERE-фрагмент.
- `SqlAstParser` строит AST перед выполнением запроса и заранее отлавливает грубые синтаксические ошибки.

Executor пока сохранён совместимым со старым кодом, но теперь проект имеет нормальную основу для дальнейшего перехода к архитектуре `Lexer -> AST -> Executor`.
