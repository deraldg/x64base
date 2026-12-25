// Copyright (c) 2026 Derald Grimwood
// Licensed under the GNU GPL v3; see LICENSING.md
package org.x64base.jdbc;

import java.sql.*;
import java.io.*;
import java.nio.charset.StandardCharsets;
import java.util.stream.Stream;
import org.junit.jupiter.params.ParameterizedTest;
import org.junit.jupiter.params.provider.MethodSource;
import org.junit.jupiter.api.*;
import org.junit.jupiter.api.condition.EnabledIfEnvironmentVariable;
import static org.junit.jupiter.api.Assertions.*;

@EnabledIfEnvironmentVariable(named="X64BASE_JDBC_BUILD_ROOT", matches=".+")
class WriteTest extends ScratchHost {
    private static final String INSERT = "INSERT INTO customers (CUST_ID,NAME) VALUES (5,'Five')";

    static Connection writer() throws Exception { return connect("keyed?readOnly=false", false); }

    @AfterEach void restore() throws Exception { reset(); }

    @Test void queryRefusesWritesBeforeExecution() throws Exception {
        try (Connection c = writer(); Statement s = c.createStatement()) {
            assertThrows(SQLException.class, () -> s.executeQuery(INSERT));
            assertEquals(0, read(c, "SELECT NAME FROM customers WHERE CUST_ID = 5", ""));
            assertEquals(1, s.executeUpdate(INSERT));
            try (PreparedStatement p = c.prepareStatement("  update customers SET NAME = ? WHERE CUST_ID = 5")) {
                p.setString(1, "Changed");
                assertThrows(SQLException.class, p::executeQuery);
            }
            assertThrows(SQLException.class, () -> s.executeQuery("DELETE FROM customers WHERE CUST_ID = 5"));
            assertEquals(1, read(c, "SELECT NAME FROM customers WHERE CUST_ID = 5", "Five"));
        }
    }

    @Test void multilineMemo() throws Exception {
        String memo = "a\r\n".repeat(10000);
        try (Connection c = writer();
             PreparedStatement p = c.prepareStatement("UPDATE t_memo SET NOTES = ? WHERE ID = 1")) {
            p.setString(1, memo);
            assertEquals(1, p.executeUpdate());
            assertEquals(1, read(c, "SELECT NOTES FROM t_memo WHERE ID = 1", memo));
        }
    }

    @Test void textInSetAndWhere() throws Exception {
        try (Connection c = writer();
             Statement insert = c.createStatement();
             PreparedStatement p = c.prepareStatement("UPDATE customers SET NAME = ? WHERE NAME = ?")) {
            assertEquals(1, insert.executeUpdate(INSERT));
            String previous = "Five";
            for (String value : new String[]{"O'Brien", "a\\b", "end\\", "a\tb", "Zo\u00eb's", "Done"}) {
                p.setString(1, value);
                p.setString(2, previous);
                assertEquals(1, p.executeUpdate());
                assertEquals(1, read(c, "SELECT NAME FROM customers WHERE CUST_ID = 5", value));
                previous = value;
            }
        }
    }

    @Test void keys() throws Exception {
        try (Connection c = writer(); Statement s = c.createStatement()) {
            assertFalse(s.execute(INSERT + ",(6,'Six')", Statement.RETURN_GENERATED_KEYS));
            assertNull(s.getResultSet());
            assertEquals(2, s.getUpdateCount());
            ResultSet keys = s.getGeneratedKeys();
            assertTrue(keys.next());
            String first = keys.getString("ROW_KEY");
            assertNotNull(first);
            assertTrue(keys.next());
            assertNotEquals(first, keys.getString(1));
            assertFalse(keys.next());
            assertFalse(s.getMoreResults());
            assertTrue(keys.isClosed());
            assertEquals(-1, s.getUpdateCount());
            assertTrue(c.getMetaData().supportsGetGeneratedKeys());
        }
    }

    @Test void manual() throws Exception {
        try (Connection c = writer(); PreparedStatement p = c.prepareStatement(INSERT, Statement.RETURN_GENERATED_KEYS)) {
            c.setAutoCommit(false);
            assertEquals(1, p.executeUpdate());
            assertEquals("01000", p.getWarnings().getSQLState());
            assertFalse(p.getGeneratedKeys().next());
            assertTrue(c.isValid(2));
            c.commit();
            assertFalse(c.getAutoCommit());
            c.rollback();
            assertThrows(SQLFeatureNotSupportedException.class, c::setSavepoint);
        }
    }

    static Stream<String> probes() throws Exception {
        Process p = new ProcessBuilder("pwsh", "-NoProfile", "-File", "src/test/probes.ps1")
                .redirectError(ProcessBuilder.Redirect.INHERIT).start();
        String text = new String(p.getInputStream().readAllBytes(), StandardCharsets.UTF_8);
        assertEquals(0, p.waitFor());
        assertFalse(text.isBlank());
        return text.lines();
    }

    private static int read(Connection c, String sql, String first) throws Exception {
        try (Statement s = c.createStatement(); ResultSet r = s.executeQuery(sql)) {
            int n = 0;
            while (r.next()) {
                if (++n == 1 && !first.isEmpty()) {
                    int i = 0;
                    for (String expected : first.split("[|]", -1)) {
                        ++i;
                        if (expected.equals("NULL")) assertNull(r.getObject(i));
                        else if (r.getObject(i) instanceof byte[]) {
                            StringBuilder hex = new StringBuilder();
                            for (byte b : r.getBytes(i)) hex.append(String.format("%02X", b));
                            assertEquals(expected, hex.toString());
                        } else assertEquals(expected, r.getString(i));
                    }
                }
            }
            if (!first.isEmpty()) assertTrue(n > 0);
            return n;
        }
    }

    private static byte[] binaryMemo(String length) {
        byte[] bytes = new byte[Integer.parseInt(length)];
        for (int i = 0; i < bytes.length; i++) bytes[i] = (byte) i;
        return bytes;
    }

    private static void bind(PreparedStatement p, String params) throws Exception {
        if (params.isEmpty()) return;
        int i = 0;
        for (String pair : params.split("[|]")) {
            String[] part = pair.split(":", 2);
            String value = part[1];
            ++i;
            switch (part[0]) {
                case "int": p.setInt(i, Integer.parseInt(value)); break;
                case "decimal": p.setBigDecimal(i, new java.math.BigDecimal(value)); break;
                case "char": case "wchar": p.setString(i, value); break;
                case "wlong": case "dae-wchar": p.setString(i, "a".repeat(Integer.parseInt(value))); break;
                case "binary":
                    byte[] bytes = new byte[value.length()/2];
                    for (int j = 0; j < bytes.length; ++j)
                        bytes[j] = (byte) Integer.parseInt(value.substring(2*j, 2*j+2), 16);
                    p.setBytes(i, bytes);
                    break;
                case "binlong": case "dae-binary": p.setBytes(i, binaryMemo(value)); break;
                default: fail(pair);
            }
        }
    }

    @ParameterizedTest @MethodSource("probes")
    void matrix(String probe) throws Exception {
        String[] f = probe.split("\t", -1);
        String id = f[0];
        if (id.equals("write.char-wchar-insert")) assertTrue(f[2].endsWith("Zo\u00eb"), f[2]);
        boolean ro = id.startsWith("write.access-attr") || id.equals("write.readonly-default");
        try (Connection c = ro ? connect("keyed", false) : writer()) {
            DatabaseMetaData md = c.getMetaData();
            switch (id) {
                case "write.access-readwrite": assertFalse(md.isReadOnly()); return;
                case "write.access-attr-substituted":
                    assertThrows(SQLFeatureNotSupportedException.class, () -> c.setReadOnly(false));
                    assertTrue(md.isReadOnly());
                    return;
                case "txn.info-capable":
                    assertTrue(md.supportsTransactions());
                    assertTrue(md.supportsDataManipulationTransactionsOnly());
                    return;
                case "txn.info-default-isolation":
                    assertEquals(Connection.TRANSACTION_READ_COMMITTED, md.getDefaultTransactionIsolation());
                    return;
                case "txn.info-isolation-option":
                    assertTrue(md.supportsTransactionIsolationLevel(Connection.TRANSACTION_READ_COMMITTED));
                    assertFalse(md.supportsTransactionIsolationLevel(Connection.TRANSACTION_SERIALIZABLE));
                    return;
                case "txn.info-multiple-active":
                    try (Connection other = writer()) { assertTrue(other.isValid(2) && c.isValid(2)); }
                    return;
                case "txn.info-insert-statement":
                    try (Statement s = c.createStatement()) { assertEquals(1, s.executeUpdate(INSERT)); }
                    return;
                case "write.memo-blank-slot-prev":
                    try (Statement s = c.createStatement()) { s.executeUpdate("INSERT INTO t_memo (ID) VALUES (2)"); }
                    break;
            }
            String expected = f[3];
            if (id.startsWith("write.foreign-format-")) expected = "55000";
            if (id.equals("write.memo-binary-in-where")) expected = "42000";
            String state = "";
            int count = -1;
            for (String sql : f[1].split("[|]")) {
                try {
                    if (sql.equals("ATTR:101=1")) c.setReadOnly(true);
                    else if (sql.startsWith("ATTR:102=")) c.setAutoCommit(sql.endsWith("1"));
                    else if (sql.startsWith("ATTR:108=")) {
                        c.setTransactionIsolation(Integer.parseInt(sql.substring(9)));
                        assertEquals(Connection.TRANSACTION_READ_COMMITTED, c.getTransactionIsolation());
                        if (c.getWarnings() != null) state = c.getWarnings().getSQLState();
                    } else if (sql.equals("ENDTRAN:COMMIT")) c.commit();
                    else if (sql.equals("ENDTRAN:ROLLBACK")) c.rollback();
                    else if (sql.equals("DISCONNECT")) {
                        c.close();
                        try (Connection other = writer()) {
                            assertEquals(4, read(other, "SELECT CUST_ID FROM customers", ""));
                        }
                        return;
                    } else if (sql.startsWith("PEEK:")) {
                        try (Connection other = writer()) { count = read(other, sql.substring(5), ""); }
                    } else if (sql.startsWith("SELECT")) count = read(c, sql, "");
                    else try (PreparedStatement p = c.prepareStatement(sql.replaceFirst("^TRY:", ""))) {
                        bind(p, f[2]);
                        assertFalse(p.execute());
                        count = p.getUpdateCount();
                        assertTrue(count >= 0);
                        if (p.getWarnings() != null && !id.startsWith("txn.")) state = p.getWarnings().getSQLState();
                    }
                } catch (SQLException e) {
                    if (expected.isEmpty()) throw e;
                    assertEquals(expected, e.getSQLState(), e.getMessage());
                    state = e.getSQLState();
                    if (!sql.startsWith("TRY:")) break;
                }
            }
            assertEquals(expected, state);
            if (!f[8].isEmpty()) assertNotEquals(f[8], state);
            if (count >= 0 && !f[4].isEmpty()) assertEquals(Integer.parseInt(f[4]), count);
            if (!f[5].isEmpty()) {
                int rows = read(c, f[5], f[7]);
                if (!f[6].isEmpty()) assertEquals(Integer.parseInt(f[6]), rows);
            }
            if (id.equals("write.memo-binary-insert-long") || id.equals("write.memo-dae-binary")) {
                int row = id.endsWith("long") ? 2 : 1;
                try (Statement s = c.createStatement();
                     ResultSet r = s.executeQuery("SELECT NOTES FROM t_blob WHERE ID = " + row)) {
                    assertTrue(r.next());
                    assertArrayEquals(binaryMemo(f[2].split(":")[1]), r.getBytes(1));
                    assertFalse(r.next());
                }
            }
            if (id.equals("write.memo-long-param") || id.equals("write.memo-dae-text"))
                read(c, "SELECT ID, NOTES FROM t_memo WHERE ID = 1", "1|" + "a".repeat(id.endsWith("text") ? 30000 : 20000));
        }
    }

    @Test void refusalsKeepSessionUsable() throws Exception {
        try (Connection c = connect("keyed?readOnly=false", true); Statement s = c.createStatement()) {
            assertEquals("42501", assertThrows(SQLException.class, () -> s.executeUpdate(INSERT)).getSQLState());
            assertTrue(c.isValid(2));
        }
        try (Connection c = connect("fixtures?readOnly=false", false); Statement s = c.createStatement()) {
            assertEquals("55000", assertThrows(SQLException.class,
                    () -> s.executeUpdate("UPDATE typed SET LABEL = 'x' WHERE ID = 1")).getSQLState());
            assertTrue(c.isValid(2));
        }
        try (Connection c = writer(); Statement s = c.createStatement()) {
            assertThrows(SQLFeatureNotSupportedException.class, () -> c.setReadOnly(true));
            assertEquals("23000", assertThrows(SQLException.class, () ->
                    s.executeUpdate("INSERT INTO customers (ROW_KEY,CUST_ID) VALUES (99,5)")).getSQLState());
            assertEquals(1, s.executeLargeUpdate(INSERT));
            assertEquals(1, s.getLargeUpdateCount());
            assertFalse(s.execute("UPDATE customers SET NAME = 'Fifth' WHERE CUST_ID = 5"));
            assertEquals(1, s.getUpdateCount());
            assertFalse(s.getGeneratedKeys().next());
            assertEquals(1, s.executeUpdate("DELETE FROM customers WHERE CUST_ID = 5"));
            assertEquals(0, s.executeUpdate("DELETE FROM customers WHERE CUST_ID = 5"));
            assertTrue(s.execute("SELECT CUST_ID FROM customers"));
            assertEquals(-1, s.getUpdateCount());
        }
    }

    @Test void cursorAcrossCommit() throws Exception {
        try (Connection c = writer(); Statement s = c.createStatement()) {
            c.setAutoCommit(false);
            s.executeUpdate(INSERT);
            s.setFetchSize(1);
            try (ResultSet r = s.executeQuery("SELECT CUST_ID FROM customers")) {
                assertTrue(r.next());
                c.commit();
                int n = 1;
                while (r.next()) ++n;
                assertEquals(5, n);
                assertEquals(ResultSet.HOLD_CURSORS_OVER_COMMIT, r.getHoldability());
                assertTrue(c.getMetaData().supportsOpenCursorsAcrossCommit());
            }
        }
    }
}
