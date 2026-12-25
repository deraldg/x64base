# Reading and Writing x64base Tables over JDBC

```yaml
page_id: USER-JDBC-01
title: Reading and writing tables over JDBC
audience: writes Java and knows SQL; may not know xBase
status: DEVELOPMENT-RUNTIME-VERIFIED
last_verified: 2026-12-25
runtime_scope: development, local SQL server, Cascade reads and isolated test tables
```

The driver is experimental. There is no published jar. With Maven and
JDK 11 or newer, run these commands from the repository root in PowerShell
to build the driver and open JShell with the classes on its class path.

```powershell
mvn -f bindings/jdbc/pom.xml compile
jshell --class-path bindings/jdbc/target/classes
```

In JShell, run `java.sql.DriverManager.getDriver("jdbc:x64base://127.0.0.1:8766/cascade")`.
You should see `org.x64base.jdbc.X64BaseDriver`. Type `/exit` to return to PowerShell.

Connections are local only (loopback). Your BBS member needs `data.sql.read`.
Check the SQL server with `.\start_sqld.ps1 status`. If it is stopped, run
`.\start_sqld.ps1 start`. The default port is `8766`.

## 1. Connecting and logging in

For the Cascade sample tables, use the database name `cascade`. The JDBC user is your BBS
member key. The password is that member's token. Keep the token out of the
URL and the source file.

On Windows the live test reads the token from
`%LOCALAPPDATA%\x64base\bbs\tokens\<member>.token`. Pass your member key
and the server port to this method. The examples use `java.sql.*`,
`java.nio.file.Files` and `java.nio.file.Path`.

```java
static Connection open(String member, int port) throws Exception {
    Path token = Path.of(System.getenv("LOCALAPPDATA"), "x64base",
                         "bbs", "tokens", member + ".token");
    String url = "jdbc:x64base://127.0.0.1:" + port + "/cascade";
    return DriverManager.getConnection(url, member, Files.readString(token).trim());
}
```

## 2. Reading a few rows

This method prints up to seven stock codes (SKUs). Call `next()` to move
to the first row and again for each following row. The query selects
`SKU` in capitals. You can read it by the label `"sku"`.

```java
static void listItems(String member, int port) throws Exception {
    try (Connection c = open(member, port);
         Statement s = c.createStatement()) {
        s.setMaxRows(7);
        try (ResultSet rows = s.executeQuery("SELECT ITEM_ID, SKU FROM CASCADE_Items")) {
            while (rows.next()) {
                System.out.println(rows.getString("sku"));
            }
        }
    }
}
```

To look up one of those codes, pass it as a parameter. Here `c` is an
open connection and `sku` is the string you just read.

```java
try (PreparedStatement p = c.prepareStatement("SELECT SKU FROM CASCADE_Items WHERE SKU = ?")) {
    p.setString(1, sku);
    try (ResultSet rows = p.executeQuery()) {
        if (rows.next()) {
            System.out.println(rows.getString(1));
        }
    }
}
```

Executing the prepared statement again closes its previous result. If you
need to keep reading the first result while you run a second query, use
two statements on the same connection.

## 3. Finding tables, columns and keys

Use `c.getMetaData()` to ask about the database. This example finds the
items table and prints the name of the column matching `SK_`. The
underscore matches one character, so the second loop prints `SKU`.

```java
DatabaseMetaData m = c.getMetaData();
String table = "CASCADE_Items";
try (ResultSet t = m.getTables(c.getCatalog(), null, table, new String[]{"TABLE"})) {
    while (t.next()) {
        System.out.println(t.getString("TABLE_NAME"));
    }
}
try (ResultSet cols = m.getColumns(null, "", table, "SK_")) {
    while (cols.next()) {
        System.out.println(cols.getString("COLUMN_NAME"));
    }
}
```

| To find | Call on `m` |
| --- | --- |
| The table's primary key | `getPrimaryKeys(null, null, table)` |
| Unique indexes | `getIndexInfo(null, null, table, true, false)` |
| Keys that refer to other tables | `getImportedKeys(null, null, table)` |
| Keys in other tables that refer to this one | `getExportedKeys(c.getCatalog(), "", "cascade_items")` |

For example, the exported keys include `CASCADE_BOM_Headers`. To find
the column on that side of the relationship, call
`m.getCrossReference(null, null, table, c.getCatalog(), "", "cascade_bom_headers")`.
The `FKCOLUMN_NAME` field identifies `Item_ID`.

## 4. Blanks and NULL

A blank character field reads as an empty string. A stored NULL reads as
`null` with `getObject`. If `getInt` returns zero, call `wasNull()` straight
away to tell whether the value was NULL.

On the test tables, `next()` raises SQLSTATE `22007` for a blank date or
timestamp and `22018` for a blank logical field. To read past those blanks,
append `?blankAsNull=true` to the database name in the URL. The field then
reads as NULL and `getWarnings()` on both the statement and the result
set reports `01000`. The next call to `next()` clears the warning on the
result set. The statement keeps it.

## 5. Limits and errors

Read the SQLSTATE with `SQLException.getSQLState()`. These are the cases
checked on the live server.

| Operation | Result |
| --- | --- |
| `INSERT` into `CASCADE_Items` on the read-only connection | `25006`. The connection stays valid. |
| Cancel a long query with `Statement.cancel()` or let it exceed `setQueryTimeout(1)` | `57014`. The timeout throws `SQLTimeoutException`. You can run another query on the statement. |
| `SELECT SKU FROM CASCADE_Items UNION SELECT SKU FROM CASCADE_Items ORDER BY SKU` | `0A000` |
| `SELECT SKU FROM CASCADE_Items ORDER BY UPPER(SKU)` | `42000` |
| Bad token | `28000` |
| Unknown database | `3D000` |
| No server listening on the port | `08001` |
| Unknown table | `42S02` |
| Unknown column | `42S22` |

## 6. Writing rows

Connections start read-only. To write, open a new connection with
`readOnly=false`. The server must serve the database as `read_write`,
your member needs `data.sql.write`, and the table must have a declared
primary key. Calling `setReadOnly` cannot change the mode after login.

This example uses the keyed test database on the isolated test host.
Use the port, member and token supplied by that host. Each successful
statement commits immediately by default.

```java
String url = "jdbc:x64base://127.0.0.1:" + port + "/keyed?readOnly=false";
try (Connection c = DriverManager.getConnection(url, member, token);
     PreparedStatement p = c.prepareStatement(
         "INSERT INTO customers (CUST_ID,NAME) VALUES (?,?)",
         Statement.RETURN_GENERATED_KEYS)) {
    p.setInt(1, 8);
    p.setString(2, "Eight");
    System.out.println(p.executeUpdate());
    try (ResultSet keys = p.getGeneratedKeys()) {
        while (keys.next()) System.out.println(keys.getObject("ROW_KEY"));
    }
}
```

`executeUpdate` returns the affected row count for INSERT, UPDATE and
DELETE. With `execute`, a write returns `false`. Read the count with
`getUpdateCount()` and any generated keys separately. The engine assigns
the primary key. Supplying it yourself raises `23000`. A read-only
connection raises `25006`, a reader without write permission gets
`42501`, and a table without a primary key gives `55000`.

Use `setBytes` to insert or update a binary memo and `getBytes` to read it
back. Binary memo parameters in a WHERE clause raise `42000`. The driver
rejects INSERT, UPDATE and DELETE in `executeQuery` before sending them.
JDBC batches (`addBatch`) are unsupported.

To group changes, call `c.setAutoCommit(false)`, then `c.commit()` on
success or `c.rollback()` on failure. Both leave auto-commit off.
Turning it back on commits pending changes. Closing with changes pending
rolls them back. Use the JDBC methods for transaction control. SQL
`BEGIN` and `COMMIT` and JDBC savepoints are unsupported.

Inside a transaction, INSERT reports warning `01000` on the statement.
The key is assigned at commit, so `getGeneratedKeys()` is empty.
Use auto-commit and XWP 1.3 or later when you need the keys immediately.
