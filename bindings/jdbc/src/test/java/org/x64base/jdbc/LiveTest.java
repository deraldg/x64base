// Copyright (c) 2026 Derald Grimwood
// Licensed under the GNU GPL v3; see LICENSING.md
package org.x64base.jdbc;

import java.io.*;
import java.math.BigDecimal;
import java.nio.file.*;
import java.sql.*;
import java.time.*;
import java.util.concurrent.*;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.condition.EnabledIf;
import org.junit.jupiter.params.ParameterizedTest;
import org.junit.jupiter.params.provider.ValueSource;
import static org.junit.jupiter.api.Assertions.*;

@EnabledIf(value="configured", disabledReason="No isolated sqld configured")
class LiveTest extends ScratchHost {
    static boolean configured() {
        return System.getenv("X64BASE_JDBC_BUILD_ROOT") != null || System.getenv("X64BASE_JDBC_TEST_PORT") != null;
    }
    private Connection open(String database) throws Exception {
        if (System.getenv("X64BASE_JDBC_BUILD_ROOT") != null) return connect(database, false);
        int port = Integer.parseInt(System.getenv("X64BASE_JDBC_TEST_PORT"));
        assertNotEquals(8766, port);
        String member = "member.ai.codex.local";
        Path token = Path.of(System.getenv("LOCALAPPDATA"), "x64base", "bbs", "tokens", member + ".token");
        return DriverManager.getConnection("jdbc:x64base://127.0.0.1:" + port + "/" + database,
                member, Files.readString(token).trim());
    }

    @Test void cascadeOverlapAndLimit() throws Exception {
        try (Connection c = open("cascade"); Statement a = c.createStatement(); Statement b = c.createStatement()) {
            a.setFetchSize(2);
            a.setMaxRows(7);
            ResultSet first = a.executeQuery("SELECT ITEM_ID, SKU FROM CASCADE_Items");
            assertTrue(first.next());
            String sku = first.getString("sku");
            assertFalse(sku.isEmpty());
            assertTrue(b.execute("SELECT SKU FROM CASCADE_Items"));
            assertTrue(b.getResultSet().next());
            assertEquals(sku, b.getResultSet().getString(1));
            for (int i = 2; i <= 7; ++i) assertTrue(first.next());
            assertFalse(first.next());
            assertFalse(b.getMoreResults());
            assertTrue(c.isValid(2));
        }
    }

    @Test void executeQueryPreservesReadOnlyWriteErrors() throws Exception {
        try (Connection c = open("cascade"); Statement s = c.createStatement();
             PreparedStatement p = c.prepareStatement("INSERT INTO CASCADE_Items (SKU) VALUES (?)")) {
            for (String sql : new String[]{"INSERT INTO CASCADE_Items (SKU) VALUES ('read-only')",
                    "UPDATE CASCADE_Items SET SKU = 'read-only' WHERE 1 = 0",
                    "DELETE FROM CASCADE_Items WHERE 1 = 0"}) {
                assertEquals("25006", assertThrows(SQLException.class, () -> s.executeQuery(sql)).getSQLState(), sql);
            }
            p.setString(1, "read-only");
            assertEquals("25006", assertThrows(SQLException.class, p::executeQuery).getSQLState());
            assertTrue(c.isValid(2));
        }
    }

    @Test void cascadePreparedAndReadOnly() throws Exception {
        try (Connection c = open("cascade"); Statement s = c.createStatement();
             PreparedStatement p = c.prepareStatement("SELECT SKU FROM CASCADE_Items WHERE SKU = ?")) {
            s.setFetchSize(1);
            String sku;
            try (ResultSet r = s.executeQuery("SELECT SKU FROM CASCADE_Items")) {
                assertTrue(r.next());
                sku = r.getString(1);
            }
            p.setString(1, sku);
            ResultSet r = p.executeQuery();
            assertTrue(r.next());
            assertEquals(sku, r.getString(1));
            p.setString(1, "x' OR 1=1 OR 'a'='a");
            assertFalse(p.executeQuery().next());
            assertTrue(r.isClosed());
            SQLException e = assertThrows(SQLException.class,
                    () -> s.executeUpdate("INSERT INTO CASCADE_Items (SKU) VALUES ('read-only')"));
            assertEquals("25006", e.getSQLState());
            assertFalse(e.getMessage().isBlank());
            assertTrue(c.isValid(2));
        }
    }

    @Test void browseCascade() throws Exception {
        try (Connection c = open("cascade"); Statement s = c.createStatement()) {
            DatabaseMetaData m = c.getMetaData();
            String table = "CASCADE_Items";
            s.setFetchSize(1);
            s.setMaxRows(2);
            s.setEscapeProcessing(false);
            try (ResultSet data = s.executeQuery("SELECT SKU FROM CASCADE_Items");
                 ResultSet r = m.getTables(c.getCatalog(), null, table, new String[]{"TABLE"})) {
                assertTrue(r.next());
                assertEquals(10, r.getMetaData().getColumnCount());
                assertEquals(Types.VARCHAR, r.getMetaData().getColumnType(r.findColumn("TABLE_NAME")));
                assertTrue(table.equalsIgnoreCase(r.getString("TABLE_NAME")));
                assertTrue(data.next());
                assertTrue(data.next());
            }
            try (ResultSet r = m.getColumns(null, "", table, "SK_")) {
                assertEquals(24, r.getMetaData().getColumnCount());
                assertTrue(r.next());
                assertEquals("SKU", r.getString("COLUMN_NAME"));
                assertFalse(r.next());
            }
            try (ResultSet r = m.getPrimaryKeys(null, null, table)) {
                assertEquals(6, r.getMetaData().getColumnCount());
                while (r.next()) assertTrue(table.equalsIgnoreCase(r.getString("TABLE_NAME")));
            }
            try (ResultSet r = m.getIndexInfo(null, null, table, true, false)) {
                assertEquals(17, r.getMetaData().getColumnCount());
                assertEquals(14, r.findColumn("X64_CONTAINER"));
                while (r.next()) assertFalse(r.getBoolean("NON_UNIQUE"));
            }
            try (ResultSet r = m.getImportedKeys(null, null, table)) {
                assertEquals(19, r.getMetaData().getColumnCount());
                assertEquals(19, r.findColumn("X64_SIDECAR"));
                while (r.next()) assertTrue(table.equalsIgnoreCase(r.getString("FKTABLE_NAME")));
            }
            try (ResultSet r = m.getTables(null, null, "%", new String[]{"VIEW"});
                 ResultSet other = m.getColumns("other", null, table, null)) {
                assertFalse(r.next());
                assertFalse(other.next());
            }
            assertTrue(c.isValid(2));
        }
    }

    @Test void sqlselCapabilities() throws Exception {
        try (Connection c = open("fixtures"); Statement s = c.createStatement()) {
            DatabaseMetaData m = c.getMetaData();
            assertTrue(m.supportsOuterJoins());
            assertTrue(m.supportsLimitedOuterJoins());
            assertTrue(m.supportsFullOuterJoins());
            assertFalse(m.supportsUnion());
            assertFalse(m.supportsUnionAll());
            assertTrue(m.supportsSubqueriesInExists());
            assertTrue(m.supportsSubqueriesInComparisons());
            assertTrue(m.supportsCorrelatedSubqueries());
            assertFalse(m.supportsExpressionsInOrderBy());
            for (String sql : new String[]{
                    "SELECT a.ID FROM typed a LEFT OUTER JOIN typed b ON a.ID = b.ID",
                    "SELECT a.ID FROM typed a FULL OUTER JOIN typed b ON a.ID = b.ID",
                    "SELECT a.ID FROM typed a WHERE EXISTS (SELECT b.ID FROM typed b WHERE b.ID = a.ID)",
                    "SELECT ID FROM typed WHERE ID = (SELECT MAX(ID) FROM typed)"}) {
                try (ResultSet rows = s.executeQuery(sql)) {
                    assertTrue(rows.next(), sql);
                }
            }
            for (String operator : new String[]{"UNION", "UNION ALL"}) {
                String sql = "SELECT ID FROM typed " + operator + " SELECT ID FROM typed";
                try (ResultSet rows = s.executeQuery(sql)) {
                    assertTrue(rows.next(), sql);
                }
                SQLException error = assertThrows(SQLException.class, () -> s.executeQuery(sql + " ORDER BY ID"));
                assertEquals("0A000", error.getSQLState(), operator);
            }
            for (String expression : new String[]{"ID + 1", "UPPER(LABEL)"}) {
                SQLException error = assertThrows(SQLException.class,
                        () -> s.executeQuery("SELECT ID, LABEL FROM typed ORDER BY " + expression));
                assertEquals("42000", error.getSQLState(), expression);
            }
        }
    }

    @Test void exportedKeysAndCrossReference() throws Exception {
        try (Connection c = open("cascade")) {
            DatabaseMetaData m = c.getMetaData();
            String parent = "CASCADE_Items", child = "CASCADE_BOM_Headers";
            boolean found = false;
            try (ResultSet r = m.getExportedKeys(c.getCatalog(), "", "cascade_items")) {
                assertEquals(19, r.findColumn("X64_SIDECAR"));
                String last = "";
                int seq = 0;
                while (r.next()) {
                    assertTrue(parent.equalsIgnoreCase(r.getString("PKTABLE_NAME")));
                    String name = r.getString("FKTABLE_NAME");
                    int key = r.getInt("KEY_SEQ");
                    assertTrue(last.compareTo(name) < 0 || last.equals(name) && seq <= key);
                    last = name;
                    seq = key;
                    found |= child.equalsIgnoreCase(name);
                }
                assertTrue(found);
            }
            try (ResultSet r = m.getCrossReference(null, null, parent, c.getCatalog(), "", "cascade_bom_headers")) {
                assertTrue(r.next());
                do {
                    assertTrue(parent.equalsIgnoreCase(r.getString("PKTABLE_NAME")));
                    assertTrue(child.equalsIgnoreCase(r.getString("FKTABLE_NAME")));
                    assertTrue("Item_ID".equalsIgnoreCase(r.getString("FKCOLUMN_NAME")));
                } while (r.next());
            }
            try (ResultSet miss = m.getExportedKeys(null, null, "CASCADE_I%");
                 ResultSet pattern = m.getCrossReference(null, null, parent, null, null, "CASCADE_B_M_Headers");
                 ResultSet catalog = m.getCrossReference(null, null, parent, "other", null, child)) {
                assertFalse(miss.next());
                assertFalse(pattern.next());
                assertFalse(catalog.next());
            }
        }
    }

    @Test void cascadeKeysAndUniqueFilter() throws Exception {
        try (Connection c = open("cascade")) {
            DatabaseMetaData m = c.getMetaData();
            String table = "CASCADE_BOM_Headers";
            try (ResultSet r = m.getPrimaryKeys(null, null, table)) {
                assertTrue(r.next());
                assertEquals("BOM_ID", r.getString("COLUMN_NAME"));
                assertEquals(1, r.getShort("KEY_SEQ"));
            }
            try (ResultSet r = m.getImportedKeys(null, null, table)) {
                assertTrue(r.next());
                assertTrue("CASCADE_Items".equalsIgnoreCase(r.getString("PKTABLE_NAME")));
                assertTrue("Item_ID".equalsIgnoreCase(r.getString("FKCOLUMN_NAME")));
                assertEquals(1, r.getShort("KEY_SEQ"));
            }
            java.util.Set<String> unique = new java.util.HashSet<>();
            int total = 0;
            try (ResultSet r = m.getIndexInfo(null, null, table, false, true)) {
                while (r.next()) {
                    total++;
                    if (!r.getBoolean("NON_UNIQUE")) unique.add(r.getString("INDEX_NAME"));
                }
            }
            assertTrue(total > unique.size());
            try (ResultSet r = m.getIndexInfo(null, null, table, true, true)) {
                while (r.next()) assertTrue(unique.remove(r.getString("INDEX_NAME")));
                assertTrue(unique.isEmpty());
            }
            try (ResultSet r = m.getPrimaryKeys(null, null, "CASCADE_B_M_Headers")) {
                assertFalse(r.next());
            }
        }
    }

    @Test void types() throws Exception {
        try (Connection c = open("fixtures"); PreparedStatement s = c.prepareStatement(
                "SELECT ID, LABEL, AMT, BORN, ACTIVE, MOMENT, NUM, REALVAL FROM typed WHERE ID = ?")) {
            s.setInt(1, 1);
            ResultSet r = s.executeQuery();
            ResultSetMetaData m = r.getMetaData();
            assertEquals(8, m.getColumnCount());
            int[] types = {Types.BIGINT, Types.CHAR, Types.DECIMAL, Types.DATE, Types.BOOLEAN,
                    Types.TIMESTAMP_WITH_TIMEZONE, Types.INTEGER, Types.DOUBLE};
            assertTrue(r.next());
            for (int i = 1; i <= types.length; ++i) {
                assertEquals(types[i-1], m.getColumnType(i));
                assertEquals(r.getObject(i).getClass().getName(), m.getColumnClassName(i));
                assertEquals(i, r.findColumn(m.getColumnLabel(i)));
            }
            assertEquals(1L, r.getLong("ID"));
            assertEquals("one", r.getString("LABEL"));
            assertEquals(2, m.getScale(3));
            assertEquals(new BigDecimal("12.50"), r.getBigDecimal("AMT"));
            assertEquals(LocalDate.of(2024,1,15), r.getObject("BORN", LocalDate.class));
            assertEquals(r.getDate("BORN").toLocalDate(), r.getObject("BORN"));
            assertTrue(r.getBoolean("ACTIVE"));
            OffsetDateTime utc = OffsetDateTime.parse("2024-01-15T12:00:00.250Z");
            assertEquals("2024-01-15 12:00:00.250", r.getString("MOMENT"));
            assertEquals(utc, r.getObject("MOMENT", OffsetDateTime.class));
            assertEquals(utc.toInstant(), r.getTimestamp(6).toInstant());
            assertEquals(42, r.getInt("NUM"));
            assertEquals(2.5, r.getDouble("REALVAL"));
            assertFalse(r.next());
        }
    }

    @Test void vfp() throws Exception {
        try (Connection c = open("fixtures"); Statement s = c.createStatement();
             ResultSet r = s.executeQuery("SELECT PRICE, FVAL FROM other")) {
            assertTrue(r.next());
            assertTrue(r.getMetaData().isCurrency(1));
            assertEquals(19, r.getMetaData().getPrecision(1));
            assertEquals(4, r.getMetaData().getScale(1));
            assertEquals(new BigDecimal("12.3456"), r.getBigDecimal(1));
            assertEquals(new BigDecimal("1.25"), r.getBigDecimal(2));
        }
    }

    @Test void storedNullAndBlanks() throws Exception {
        try (Connection c = open("fixtures"); Statement s = c.createStatement()) {
            s.setFetchSize(1);
            ResultSet r = s.executeQuery("SELECT LABEL FROM rows");
            assertTrue(r.next());
            assertEquals("abcdef", r.getString(1));
            assertTrue(r.next());
            assertNull(r.getObject(1));
            assertTrue(r.wasNull());
            assertTrue(r.next());
            assertEquals("", r.getString(1));
            assertFalse(r.wasNull());
            r = s.executeQuery("SELECT AMT FROM typed WHERE ID = 2");
            assertTrue(r.next());
            assertEquals(0, r.getInt(1));
            assertTrue(r.wasNull());
            assertNull(s.getWarnings());
        }
    }

    @ParameterizedTest @ValueSource(strings={"BORN","MOMENT","ACTIVE"})
    void blankPolicy(String field) throws Exception {
        String sql = "SELECT " + field + " FROM typed";
        try (Connection c = open("fixtures"); Statement s = c.createStatement(); ResultSet r = s.executeQuery(sql)) {
            assertTrue(r.next());
            SQLException e = assertThrows(SQLException.class, r::next);
            assertEquals(field.equals("ACTIVE") ? "22018" : "22007", e.getSQLState());
            assertTrue(c.isValid(2));
        }
        try (Connection c = open("fixtures?blankAsNull=true"); Statement s = c.createStatement();
             ResultSet r = s.executeQuery(sql)) {
            assertTrue(r.next());
            assertNull(r.getWarnings());
            assertTrue(r.next());
            assertNull(r.getObject(1));
            assertEquals("01000", s.getWarnings().getSQLState());
            assertEquals("01000", r.getWarnings().getSQLState());
            assertFalse(r.next());
        }
    }

    @Test void memos() throws Exception {
        try (Connection c = open("fixtures"); Statement s = c.createStatement()) {
            ResultSet r = s.executeQuery("SELECT NOTES FROM notes WHERE ID = 1");
            assertTrue(r.next());
            assertEquals(Types.LONGVARCHAR, r.getMetaData().getColumnType(1));
            StringWriter text = new StringWriter();
            r.getCharacterStream(1).transferTo(text);
            assertEquals(200000, text.getBuffer().length());
            assertEquals("x".repeat(200000), text.toString());
            r = s.executeQuery("SELECT NOTES FROM images WHERE ID = 1");
            assertTrue(r.next());
            assertEquals(Types.LONGVARBINARY, r.getMetaData().getColumnType(1));
            assertEquals("610062", r.getString(1));
            assertArrayEquals(new byte[]{97,0,98}, r.getBinaryStream(1).readAllBytes());
            r = s.executeQuery("SELECT PIC FROM vfpmemo WHERE ID = 1");
            assertTrue(r.next());
            assertArrayEquals(new byte[]{103,0,112}, r.getBytes(1));
        }
    }

    @ParameterizedTest @ValueSource(booleans={true,false})
    void cancel(boolean timeout) throws Exception {
        try (Connection c = open("fixtures"); Statement s = c.createStatement()) {
            ScheduledExecutorService worker = Executors.newSingleThreadScheduledExecutor();
            try {
                Future<?> sent = null;
                if (timeout) s.setQueryTimeout(1);
                else sent = worker.schedule(() -> { s.cancel(); return null; }, 400, TimeUnit.MILLISECONDS);
                SQLException e = assertThrows(SQLException.class, () -> {
                    try (ResultSet r = s.executeQuery(
                            "SELECT COUNT(*) FROM big A, big B, big C WHERE A.ID + B.ID + C.ID < 0")) {
                        r.next();
                    }
                });
                if (sent != null) sent.get(5, TimeUnit.SECONDS);
                assertEquals("57014", e.getSQLState());
                assertEquals(timeout, e instanceof SQLTimeoutException);
                assertTrue(c.isValid(2));
                assertTrue(s.executeQuery("SELECT ID FROM rows").next());
            } finally { worker.shutdownNow(); }
        }
    }

    @Test void parameterComparisons() throws Exception {
        try (Connection c = open("fixtures");
             PreparedStatement date = c.prepareStatement("SELECT ID FROM typed WHERE BORN = ? AND ID = 1");
             PreparedStatement time = c.prepareStatement("SELECT ID FROM typed WHERE MOMENT = ? AND ID = 1");
             PreparedStatement minus = c.prepareStatement("SELECT 3--1 AS N FROM typed WHERE ID = ?")) {
            date.setTimestamp(1, Timestamp.from(Instant.parse("2024-01-15T00:00:00Z")));
            assertTrue(date.executeQuery().next());
            time.setTimestamp(1, Timestamp.from(Instant.parse("2024-01-15T12:00:00.2509Z")));
            assertFalse(time.executeQuery().next());
            time.setTimestamp(1, Timestamp.from(Instant.parse("2024-01-15T12:00:00.250Z")));
            assertTrue(time.executeQuery().next());
            minus.setObject(1, "1", Types.INTEGER);
            ResultSet r = minus.executeQuery();
            assertTrue(r.next());
            assertEquals(4, r.getInt(1));
            assertFalse(r.next());
            minus.setObject(1, "2", JDBCType.INTEGER);
            assertTrue(minus.executeQuery().next());
        }
    }
}
