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
import org.junit.jupiter.api.condition.EnabledIfEnvironmentVariable;
import org.junit.jupiter.params.ParameterizedTest;
import org.junit.jupiter.params.provider.ValueSource;
import static org.junit.jupiter.api.Assertions.*;

@EnabledIfEnvironmentVariable(named="X64BASE_JDBC_TEST_PORT", matches="[0-9]+",
        disabledReason="No isolated read-only sqld address configured")
class LiveTest {
    private Connection open(String database) throws Exception {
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

    // The session decoder currently refuses VFP V fields. Exercise real VARCHAR
    // frames via XWP TABLES without implementing DatabaseMetaData (step 3).
    @Test void cascadeVarchar() throws Exception {
        try (Connection c = open("cascade")) {
            Query owner = new Query(c.unwrap(XwpConnection.class), null);
            Rows result = owner.connection.request(owner, 'M', (byte) 1, "CASCADE_Items", "");
            try (ResultSet r = result.as(ResultSet.class)) {
                assertTrue(r.next());
                int name = r.findColumn("TABLE_NAME");
                assertEquals(Types.VARCHAR, r.getMetaData().getColumnType(name));
                assertEquals("CASCADE_ITEMS", r.getString(name).toUpperCase(java.util.Locale.ROOT));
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
