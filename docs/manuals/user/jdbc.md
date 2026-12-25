# Reading x64base Tables over JDBC

```yaml
page_id: USER-JDBC-01
title: Reading tables over JDBC
audience: writes Java and knows SQL; may not know xBase
status: DEVELOPMENT-RUNTIME-VERIFIED
last_verified: 2026-12-25
runtime_scope: development, local read-only SQL server, Cascade and test tables
```

> Experimental. These examples use the development driver on the Java
> class path. There is no published jar. The examples follow the live
> checks in `bindings/jdbc/src/test/java/org/x64base/jdbc/LiveTest.java`.

## 1. Connecting and logging in

To read the Cascade sample tables, use the port of the SQL server running
on your machine and the database name `cascade`. The JDBC user is your BBS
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
set reports `01000`.

## 5. Limits and errors

Read the SQLSTATE with `SQLException.getSQLState()`. These are the cases
checked on the live server.

| Operation | Result |
| --- | --- |
| `INSERT` into `CASCADE_Items` on the read-only connection | `25006`. The connection stays valid. |
| Cancel a long query with `Statement.cancel()` or let it exceed `setQueryTimeout(1)` | `57014`. The timeout throws `SQLTimeoutException`. You can run another query on the statement. |
| Combine two `SELECT ID FROM typed` queries with `UNION` or `UNION ALL` | Both return rows. Adding `ORDER BY ID` gives `0A000`. |
| Sort the test table by `ORDER BY ID + 1` or `ORDER BY UPPER(LABEL)` | `42000`. |
