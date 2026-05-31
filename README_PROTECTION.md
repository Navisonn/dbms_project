# DBMS Course Project — protection guide

Variant: **4 — B*+-tree index**.

Implemented base requirements:

- C++14+ mini DBMS.
- Databases and tables hierarchy.
- Typed columns: `INT`, `STRING`.
- Constraints: `NOT_NULL`, `INDEXED`, `DEFAULT`.
- File persistence through storage files.
- SQL-like commands.
- Interactive mode, batch mode, and TCP client/server mode.
- JSON output for successful `SELECT` queries.
- B*+-tree-based index for `INDEXED` columns.

Implemented additional tasks:

| Task | Feature | Current state |
|---|---|---|
| 2 | String interning | Implemented through shared string pool |
| 3 | Client-server architecture | Implemented: `db_server` and `db_client` |
| 5 | Heartbeat | Implemented for registered storage nodes |
| 6 | Async queue | Implemented through worker queue and GUID tasks |
| 7 | Access logs | Implemented as JSON-lines log records |
| 8 | Telemetry | Implemented: RPS, avg/max windows, error rate |
| 9 | RBAC + JWT | Implemented: users, JWT, default/user/group permissions |
| 10 | DEFAULT values | Implemented in `CREATE TABLE` and `INSERT` |
| 11 | Composite WHERE | Implemented: `AND`, `OR`, parentheses |
| 12 | Aggregates | Implemented: `COUNT`, `SUM`, `AVG` |

## Build

```bash
cmake -S . -B build
cmake --build build
```

Expected binaries:

```text
dbms       local interactive/batch executable
db_server  TCP server
db_client  TCP client
```

## Local batch demo

```bash
./build/dbms scripts/demo_local.sql
```

This script demonstrates:

- register/login;
- database creation;
- default rights;
- table creation with `INDEXED`, `NOT_NULL`, `DEFAULT`;
- `INSERT INTO table (columns) VALUE ...` syntax;
- composite `WHERE` without spaces around operators;
- aliases;
- aggregate functions.

## Client-server demo

Terminal 1:

```bash
./build/db_server 5432
```

Terminal 2:

```bash
./build/db_client 127.0.0.1 5432
```

Then enter commands manually from `scripts/demo_client_server.txt`.

Important: the client automatically sends `AUTH <jwt>` to the server after successful `LOGIN`.

## Async queue demo

After login and database setup:

```sql
RUN SELECT COUNT(*) AS total FROM users;
CHECK <guid>;
RESULT <guid>;
```

`RUN` immediately returns a GUID. `CHECK` returns the task status. `RESULT` returns the final query result.

## Telemetry demo

In the TCP client:

```text
METRICS
```

or:

```text
TELEMETRY
```

The server returns JSON metrics:

- current RPS;
- average RPS for 10 minutes;
- max RPS for 10 minutes;
- average processing time for 10 seconds;
- error rate for 1 minute.

## Heartbeat demo

Start entrypoint server:

```bash
./build/db_server 5432
```

Start storage node:

```bash
./build/db_server 6001
```

In the client connected to `5432`:

```text
ADD_STORAGE 127.0.0.1 6001 ./build/db_server 6001
STORAGE_NODES
```

Stop the storage process. The entrypoint heartbeat thread will detect failed checks and log them to:

```text
storage_heartbeat.log
```

If a restart command was supplied, the manager will try to start the node again.

## Access logs

The server writes access logs to:

```text
access.log
```

Each entry contains:

- request body;
- client id;
- handler id;
- start time;
- finish time;
- duration;
- status;
- return code.

## RBAC demo idea

Example flow:

```sql
REGISTER alice pass;
LOGIN alice pass;
CREATE DATABASE shop;
SET_DEFAULT_RIGHTS shop READ;
CREATE_GROUP readers;
ADD_USER_TO_GROUP alice readers;
GRANT GROUP readers ON shop READ;
USE shop;
```

Then `SELECT` is allowed when the database and table exist, while write operations require `WRITE`.

## Notes for oral defense

1. `INDEXED` columns are unique and cannot contain `NULL`.
2. Indexed search is used for equality search by indexed columns.
3. `BStarPlusTree` differs from a classic B+-tree by attempting redistribution before split.
4. RBAC check is performed before executing sensitive SQL operations.
5. JWT proves the user identity; RBAC decides whether the operation is allowed.
6. Async requests are stored by GUID and processed by worker threads.
7. Telemetry uses fixed time buckets instead of unbounded vectors.
8. Heartbeat periodically sends `PING` and expects `PONG`.
