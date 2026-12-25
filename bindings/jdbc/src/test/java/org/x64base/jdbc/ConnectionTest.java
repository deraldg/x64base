// Copyright (c) 2026 Derald Grimwood
// Licensed under the GNU GPL v3; see LICENSING.md
package org.x64base.jdbc;

import java.io.*;
import java.net.*;
import java.sql.*;
import java.time.*;
import java.util.*;
import java.util.concurrent.*;
import org.junit.jupiter.api.*;
import org.junit.jupiter.params.ParameterizedTest;
import org.junit.jupiter.params.provider.ValueSource;
import static org.junit.jupiter.api.Assertions.*;

@Timeout(10)
class ConnectionTest {
    private static final String URL = "jdbc:x64base://127.0.0.1:";
    private static final String MEMBER = "member.test";
    private static final String TOKEN = "dummy-test-value";

    interface Peer { void run(DataInputStream in, OutputStream out) throws Exception; }
    interface Client { void run(String url) throws Exception; }

    private void exchange(Peer peer, Client client) throws Exception {
        try (ServerSocket server = new ServerSocket(0, 1, InetAddress.getByName("127.0.0.1"))) {
            server.setSoTimeout(3000);
            FutureTask<Void> task = new FutureTask<>(() -> {
                try (Socket socket = server.accept()) {
                    socket.setSoTimeout(3000);
                    DataInputStream in = new DataInputStream(socket.getInputStream());
                    assertArrayEquals(new byte[]{88,87,80,0,0,1,0,4}, in.readNBytes(8));
                    Xwp.Message hello = new Xwp().read(in, false);
                    assertEquals('H', hello.type);
                    assertEquals(List.of((short) 1, (short) 4, "x64base-jdbc", "0.1.0", "cascade",
                            (short) 3, "blank_as_null", "1", "fetch_size", "25", "read_only", "1"), hello.fields);
                    peer.run(in, socket.getOutputStream());
                }
                return null;
            });
            new Thread(task, "fake-xwp").start();
            client.run(URL + server.getLocalPort() + "/cascade?blankAsNull=true&fetchSize=25&socketTimeout=3");
            task.get(5, TimeUnit.SECONDS);
        }
    }

    private void auth(DataInputStream in, OutputStream out) throws Exception {
        Xwp.send(out, 'w', (short) 1, (short) 0, "x64base_sqld", "test", 9, 42L, 1,
                (short) 5, "database", "cascade", "access", "read_only", "max_frame", "16777216",
                "max_batch_rows", "5000", "accepted", "blank_as_null,fetch_size,read_only");
        Xwp.Message auth = new Xwp().read(in, false);
        assertEquals('A', auth.type);
        assertEquals(List.of(MEMBER, TOKEN), auth.fields);
    }

    private void login(DataInputStream in, OutputStream out) throws Exception {
        auth(in, out);
        Xwp.send(out, 'a', MEMBER, "Test");
        Xwp.send(out, 'z', (byte) 'I');
    }

    @Test
    void serviceDiscoveryLoginPingAndBye() throws Exception {
        exchange((in, out) -> {
            login(in, out);
            Xwp.Message ping = new Xwp().read(in, false);
            assertEquals('P', ping.type);
            Xwp.send(out, 'p', ping.fields.get(0));
            Xwp.send(out, 'z', (byte) 'I');
            assertEquals('X', new Xwp().read(in, false).type);
            assertEquals(-1, in.read());
        }, url -> {
            try (Connection c = DriverManager.getConnection(url, MEMBER, TOKEN)) {
                assertTrue(c.isReadOnly());
                assertEquals("cascade", c.getCatalog());
                assertThrows(SQLFeatureNotSupportedException.class, () -> c.setReadOnly(false));
                assertSame(c, c.createStatement().getConnection());
                assertThrows(SQLException.class, () -> c.isValid(-1));
                assertTrue(c.isValid(2));
                c.close();
                assertTrue(c.isClosed());
                assertFalse(c.isValid(0));
            }
        });
    }

    @ParameterizedTest
    @ValueSource(strings = {"28000", "3D000", "08P01", "53300"})
    void refusal(String state) throws Exception {
        exchange((in, out) -> {
            if (state.equals("28000")) auth(in, out);
            Xwp.send(out, 'e', 0, new Xwp.State(state), 17, TOKEN, TOKEN);
            assertEquals(-1, in.read());
        }, url -> {
            SQLException e = assertThrows(SQLException.class, () -> DriverManager.getConnection(url, MEMBER, TOKEN));
            assertEquals(state, e.getSQLState());
            assertEquals(17, e.getErrorCode());
            assertFalse(e.toString().contains(TOKEN));
        });
    }

    @Test
    void truncatedWelcome() throws Exception {
        exchange((in, out) -> out.write(new byte[]{'w',0,0,0,42,0,1}), url ->
                assertEquals("08006", assertThrows(SQLException.class,
                        () -> DriverManager.getConnection(url, MEMBER, TOKEN)).getSQLState()));
    }

    @Test
    void neverAuthenticateOnUnnegotiatedVersion() throws Exception {
        exchange((in, out) -> {
            Xwp.send(out, 'w', (short) 1, (short) 5, "server", "test", 1, 1L, 0, (short) 0);
            assertEquals(-1, in.read());
        }, url -> assertEquals("08P01", assertThrows(SQLException.class,
                () -> DriverManager.getConnection(url, MEMBER, TOKEN)).getSQLState()));
    }

    @Test
    void wrongNonceClosesConnection() throws Exception {
        exchange((in, out) -> {
            login(in, out);
            Xwp.Message ping = new Xwp().read(in, false);
            Xwp.send(out, 'p', (int) ping.fields.get(0) + 1);
            assertEquals(-1, in.read());
        }, url -> {
            try (Connection c = DriverManager.getConnection(url, MEMBER, TOKEN)) {
                assertFalse(c.isValid(1));
                assertTrue(c.isClosed());
            }
        });
    }

    @Test
    void outOfOrderReadyGetsProtocolErrorInsteadOfCredentials() throws Exception {
        exchange((in, out) -> {
            Xwp.send(out, 'z', (byte) 'I');
            Xwp.Message error = new Xwp().read(in, false);
            assertEquals('e', error.type);
            assertEquals("08P01", ((Xwp.State) error.fields.get(1)).value);
            assertEquals(-1, in.read());
        }, url -> assertEquals("08P01", assertThrows(SQLException.class,
                () -> DriverManager.getConnection(url, MEMBER, TOKEN)).getSQLState()));
    }

    @Test
    void incompletePongTimesOut() throws Exception {
        exchange((in, out) -> {
            login(in, out);
            assertEquals('P', new Xwp().read(in, false).type);
            out.write('p');
            assertEquals(-1, in.read());
        }, url -> {
            try (Connection c = DriverManager.getConnection(url, MEMBER, TOKEN)) {
                assertFalse(c.isValid(1));
                assertTrue(c.isClosed());
            }
        });
    }

    @Test
    void urlsFailClosed() throws Exception {
        Driver driver = DriverManager.getDriver(URL + "8766/cascade");
        assertNull(driver.connect("jdbc:other:db", null));
        for (String address : List.of("example.org/db", "[::2]/db", "127.0.0.2/db", "localhost@other/db",
                "localhost:0/db", "localhost:65536/db", "localhost/../db", "localhost/db?fetchSize=0",
                "localhost/db?ssl=true", "localhost/db?readOnly=no", "localhost/db?blankAsNull=maybe")) {
            SQLException e = assertThrows(SQLException.class,
                    () -> driver.connect("jdbc:x64base://" + address + (address.contains("?") ? "&" : "?") + "user=test&password=" + TOKEN, new Properties()));
            assertTrue(Set.of("08001", "0A000").contains(e.getSQLState()));
            assertFalse(e.toString().contains(TOKEN));
        }
    }

    private void describe(OutputStream out) throws Exception {
        Xwp.send(out, 'd', 1, (short) 1, "Body", "Notes", (byte) 'M', 0, (short) 0, (byte) 1,
                Types.LONGVARCHAR, "LONGVARCHAR");
    }

    @Test
    void noticeOrderingAndSplitUtf8() throws Exception {
        exchange((in, out) -> {
            Xwp.send(out, 'n', 0, new Xwp.State("01000"), TOKEN, "");
            login(in, out);
            assertEquals(List.of(1, "SELECT Body FROM Notes", 25, 0), new Xwp().read(in, false).fields);
            Xwp.send(out, 'n', 1, new Xwp.State("01000"), "query warning", "");
            describe(out);
            Xwp.send(out, 'n', 1, new Xwp.State("01004"), "row warning", "");
            Xwp.send(out, 'r', 1, (short) 1, (byte) 2);
            Xwp.send(out, 'l', 1, (short) 0, -1L, (byte) 0, new byte[]{(byte) 0xc3});
            Xwp.send(out, 'l', 1, (short) 0, 2L, (byte) 1, new byte[]{(byte) 0xa9});
            Xwp.send(out, 'c', 1, 1L, (byte) 1, "SELECT");
            Xwp.send(out, 'n', 0, new Xwp.State("01000"), "session warning", "");
            Xwp.send(out, 'z', (byte) 'I');
            Xwp.Message fetch = new Xwp().read(in, false);
            assertEquals('F', fetch.type);
            assertEquals(List.of(1, 2), fetch.fields);
            Xwp.send(out, 'r', 1, (short) 1, (byte) 1, "");
            Xwp.send(out, 'c', 1, 2L, (byte) 0, "SELECT");
            Xwp.send(out, 'z', (byte) 'I');
            assertEquals('X', new Xwp().read(in, false).type);
        }, url -> {
            try (Connection c = DriverManager.getConnection(url, MEMBER, TOKEN); Statement s = c.createStatement()) {
                assertFalse(c.getWarnings().getMessage().contains(TOKEN));
                c.clearWarnings();
                ResultSet r = s.executeQuery("SELECT Body FROM Notes");
                assertEquals("session warning", c.getWarnings().getMessage());
                assertEquals("query warning", s.getWarnings().getMessage());
                assertEquals("01004", s.getWarnings().getNextWarning().getSQLState());
                assertTrue(r.next());
                assertEquals("row warning", r.getWarnings().getMessage());
                assertEquals("\u00e9", r.getString("body"));
                r.setFetchSize(2);
                assertTrue(r.next());
                assertNull(r.getWarnings());
                assertEquals("", r.getString(1));
                assertFalse(r.wasNull());
                assertFalse(r.next());
            }
        });
    }

    @ParameterizedTest
    @ValueSource(strings={"missing","column","length","statement","utf8","early","notice"})
    void longCellRequiresItsChunks(String problem) throws Exception {
        exchange((in, out) -> {
            login(in, out);
            assertEquals('Q', new Xwp().read(in, false).type);
            describe(out);
            if (problem.equals("early")) Xwp.send(out, 'r', 1, (short) 2, (byte) 2, (byte) 0);
            else {
                Xwp.send(out, 'r', 1, (short) 1, (byte) 2);
                switch (problem) {
                    case "missing": Xwp.send(out, 'c', 1, 1L, (byte) 0, "SELECT"); break;
                    case "notice": Xwp.send(out, 'n', 1, new Xwp.State("01000"), "interleaved", ""); break;
                    default:
                        Xwp.send(out, 'l', problem.equals("statement") ? 2 : 1,
                                (short) (problem.equals("column") ? 1 : 0), problem.equals("length") ? 2L : 1L,
                                (byte) 1, new byte[]{(byte) (problem.equals("utf8") ? 255 : 65)});
                }
            }
            Xwp.Message refusal = new Xwp().read(in, false);
            assertEquals('e', refusal.type);
            assertEquals("08P01", ((Xwp.State) refusal.fields.get(1)).value);
            assertEquals(-1, in.read());
        }, url -> {
            try (Connection c = DriverManager.getConnection(url, MEMBER, TOKEN); Statement s = c.createStatement()) {
                assertEquals("08P01", assertThrows(SQLException.class, () -> s.executeQuery("SELECT Body FROM Notes")).getSQLState());
                assertTrue(c.isClosed());
            }
        });
    }

    @Test
    void statementErrorsRetainTextAndSession() throws Exception {
        exchange((in, out) -> {
            login(in, out);
            assertEquals('Q', new Xwp().read(in, false).type);
            Xwp.send(out, 'n', 1, new Xwp.State("01000"), "before error", "");
            Xwp.send(out, 'e', 1, new Xwp.State("42S02"), 17, "Unknown table", "");
            Xwp.send(out, 'z', (byte) 'I');
            Xwp.Message ping = new Xwp().read(in, false);
            Xwp.send(out, 'n', 0, new Xwp.State("01000"), "ping", "");
            Xwp.send(out, 'p', ping.fields.get(0));
            Xwp.send(out, 'z', (byte) 'I');
            assertEquals('X', new Xwp().read(in, false).type);
        }, url -> {
            try (Connection c = DriverManager.getConnection(url, MEMBER, TOKEN); Statement s = c.createStatement()) {
                SQLException e = assertThrows(SQLException.class, () -> s.execute("SELECT * FROM missing"));
                assertEquals("Unknown table", e.getMessage());
                assertEquals("42S02", e.getSQLState());
                assertEquals(17, e.getErrorCode());
                assertEquals("before error", s.getWarnings().getMessage());
                assertTrue(c.isValid(2));
                assertEquals("ping", c.getWarnings().getMessage());
            }
        });
    }

    @Test
    void parametersAreTypedAndNeverRescanned() throws Exception {
        exchange((in, out) -> {
            login(in, out);
            Xwp.Message q = new Xwp().read(in, false);
            assertEquals("SELECT '?', \"?\", ('?''\\\\\"\u00e9'), "
                    + "(1000), .T., ('20241231'), NULL FROM t", q.fields.get(1));
            describe(out);
            Xwp.send(out, 'c', 1, 0L, (byte) 0, "SELECT");
            Xwp.send(out, 'z', (byte) 'I');
            assertEquals('X', new Xwp().read(in, false).type);
        }, url -> {
            try (Connection c = DriverManager.getConnection(url, MEMBER, TOKEN);
                 PreparedStatement s = c.prepareStatement("SELECT '?', \"?\", ?, ?, ?, ?, ? FROM t")) {
                assertThrows(SQLFeatureNotSupportedException.class, () -> s.execute("other"));
                assertThrows(SQLException.class, () -> s.setInt(0, 1));
                assertThrows(SQLException.class, () -> s.setDouble(2, Double.NaN));
                s.setString(1, "?'\\\"\u00e9");
                s.setBigDecimal(2, new java.math.BigDecimal("1E+3"));
                s.setBoolean(3, true);
                s.setDate(4, java.sql.Date.valueOf("2024-12-31"));
                s.setNull(5, Types.CHAR);
                assertFalse(s.executeQuery().next());
                s.clearParameters();
                assertEquals("07002", assertThrows(SQLException.class, s::executeQuery).getSQLState());
            }
        });
    }

    @Test
    void overlappingCursorKeepsItsRemainingRowsAndDeferredError() throws Exception {
        exchange((in, out) -> {
            login(in, out);
            assertEquals('Q', new Xwp().read(in, false).type);
            describe(out);
            Xwp.send(out, 'r', 1, (short) 1, (byte) 1, "one");
            Xwp.send(out, 'c', 1, 1L, (byte) 1, "SELECT");
            Xwp.send(out, 'z', (byte) 'I');
            assertEquals('F', new Xwp().read(in, false).type);
            Xwp.send(out, 'r', 1, (short) 1, (byte) 1, "two");
            Xwp.send(out, 'e', 1, new Xwp.State("22018"), 0, "Bad row", "");
            Xwp.send(out, 'z', (byte) 'I');
            assertEquals(List.of(2, "SELECT ID FROM t", 25, 1), new Xwp().read(in, false).fields);
            Xwp.send(out, 'd', 2, (short) 1, "ID", "t", (byte) 'N', 18, (short) 0,
                    (byte) 1, Types.BIGINT, "BIGINT");
            Xwp.send(out, 'r', 2, (short) 1, (byte) 1, 4294967296L);
            Xwp.send(out, 'c', 2, 1L, (byte) 0, "SELECT");
            Xwp.send(out, 'z', (byte) 'I');
            assertEquals('X', new Xwp().read(in, false).type);
        }, url -> {
            try (Connection c = DriverManager.getConnection(url, MEMBER, TOKEN);
                 Statement a = c.createStatement(); Statement b = c.createStatement()) {
                ResultSet r = a.executeQuery("SELECT Body FROM Notes");
                b.setMaxRows(1);
                ResultSet other = b.executeQuery("SELECT ID FROM t");
                assertTrue(other.next());
                assertEquals(4294967296L, other.getLong(1));
                assertEquals("22003", assertThrows(SQLException.class, () -> other.getInt(1)).getSQLState());
                assertTrue(r.next());
                assertEquals("one", r.getString(1));
                assertTrue(r.next());
                assertEquals("two", r.getString(1));
                assertEquals("22018", assertThrows(SQLException.class, r::next).getSQLState());
                assertFalse(other.next());
                a.close();
                assertTrue(r.isClosed());
            }
        });
    }

    private String literal(Object value, Object type) throws SQLException {
        Parameters p = new Parameters("?");
        p.bind("setObject", new Object[]{1, value, type});
        return p.render();
    }

    @Test void midnightTimestampUsesIsoDate() throws Exception {
        Parameters p = new Parameters("BORN = ?");
        p.bind("setTimestamp", new Object[]{1, Timestamp.from(Instant.parse("2024-01-15T00:00:00Z"))});
        assertEquals("BORN = ('2024-01-15')", p.render());
    }

    @Test void timestampPreservesSignificantDigits() throws Exception {
        Parameters p = new Parameters("?");
        for (String suffix : new String[]{"", ".25", ".2509", ".000000001", ".123456789"}) {
            p.bind("setTimestamp", new Object[]{1, Timestamp.from(Instant.parse("2024-01-15T12:00:00" + suffix + "Z"))});
            assertEquals("('2024-01-15 12:00:00" + suffix + "')", p.render());
        }
    }

    @Test void sqlselSkipsOnlyQuotedMarkers() throws Exception {
        Parameters p = new Parameters("SELECT 3--1, '?', \"?\" FROM typed WHERE ID = ? /* ? */");
        p.bind("setInt", new Object[]{1, 7});
        p.bind("setInt", new Object[]{2, 8});
        assertEquals("SELECT 3--1, '?', \"?\" FROM typed WHERE ID = (7) /* (8) */", p.render());
    }

    @Test void typedSetObjectConvertsBeforeRendering() throws Exception {
        assertEquals("('42')", literal(42, Types.VARCHAR));
        assertEquals("('1')", literal(true, JDBCType.CHAR));
        assertEquals("(-0.25)", literal(" -.25 ", Types.DECIMAL));
        assertEquals("1", literal(true, Types.INTEGER));
        assertEquals(".F.", literal("0", JDBCType.BOOLEAN));
        assertEquals("('20240115')", literal("2024-01-15", Types.DATE));
        assertEquals("('2024-01-15')", literal(LocalDate.of(2024,1,15), Types.TIMESTAMP));
        assertEquals("NULL", literal(null, Types.INTEGER));
        assertEquals("22018", assertThrows(SQLException.class, () -> literal("1 OR 1=1", Types.INTEGER)).getSQLState());
        assertEquals("22018", assertThrows(SQLException.class, () -> literal(2, Types.BIT)).getSQLState());
        assertEquals("22007", assertThrows(SQLException.class, () -> literal("2024-02-30", Types.DATE)).getSQLState());
        assertEquals("22008", assertThrows(SQLException.class, () ->
                literal(Instant.parse("2024-01-15T00:00:00.000000001Z"), Types.DATE)).getSQLState());
        assertEquals("07006", assertThrows(SQLException.class, () -> literal(new byte[1], Types.CHAR)).getSQLState());
    }

    @Test void c1ControlsStayInText() throws Exception {
        assertEquals("('\u0080\u0085\u009f')", literal("\u0080\u0085\u009f", Types.VARCHAR));
    }

    @Test void binaryStrings() throws Exception {
        assertEquals("0001ABFF", Values.get("getString", new Object[]{1}, new byte[]{0,1,-85,-1}));
    }

    @Test void timestampStrings() throws Exception {
        OffsetDateTime t = OffsetDateTime.parse("2024-01-15T12:00:00Z");
        assertEquals("2024-01-15 12:00:00", Values.get("getString", new Object[]{1}, t));
        assertEquals("2024-01-15 12:00:00.250", Values.get("getString", new Object[]{1}, t.plusNanos(250000000)));
    }

    @Test void indexesFilterExactNameAndUniquenessAcrossBatches() throws Exception {
        exchange((in, out) -> {
            login(in, out);
            Xwp.Message request = new Xwp().read(in, false);
            assertEquals('M', request.type);
            assertEquals(List.of(1, (byte) 4, "A_B", ""), request.fields);
            Xwp.send(out, 'd', 1, (short) 2,
                    "TABLE_NAME", "", (byte) '?', 0, (short) 0, (byte) 1, Types.VARCHAR, "VARCHAR",
                    "NON_UNIQUE", "", (byte) '?', 0, (short) 0, (byte) 1, Types.BOOLEAN, "BOOLEAN");
            Xwp.send(out, 'r', 1, (short) 2,
                    (byte) 1, "AXB", (byte) 1, (byte) 0,
                    (byte) 1, "A_B", (byte) 1, (byte) 1);
            Xwp.send(out, 'c', 1, 2L, (byte) 1, "META");
            Xwp.send(out, 'z', (byte) 'I');
            assertEquals('F', new Xwp().read(in, false).type);
            Xwp.send(out, 'r', 1, (short) 1, (byte) 1, "A_B", (byte) 1, (byte) 0);
            Xwp.send(out, 'c', 1, 3L, (byte) 0, "META");
            Xwp.send(out, 'z', (byte) 'I');
            assertEquals('X', new Xwp().read(in, false).type);
        }, url -> {
            try (Connection c = DriverManager.getConnection(url, MEMBER, TOKEN);
                 ResultSet r = c.getMetaData().getIndexInfo(null, null, "A_B", true, false)) {
                assertTrue(r.next());
                assertEquals(1, r.getRow());
                assertEquals("A_B", r.getString(1));
                assertFalse(r.getBoolean(2));
                assertFalse(r.next());
            }
        });
    }

    private static void emptyCatalog(ResultSet rows, String labels, String types) throws SQLException {
        try (rows) {
            ResultSetMetaData columns = rows.getMetaData();
            String[] names = labels.split(" ");
            assertEquals(names.length, columns.getColumnCount());
            assertEquals(names.length, types.length());
            for (int i = 0; i < names.length; i++) {
                assertEquals(names[i], columns.getColumnLabel(i + 1));
                int type = types.charAt(i) == 'I' ? Types.INTEGER :
                        types.charAt(i) == 'S' ? Types.SMALLINT : Types.VARCHAR;
                assertEquals(type, columns.getColumnType(i + 1), names[i]);
            }
            assertFalse(rows.next());
        }
    }

    @Test void emptyRoutineAndClientCatalogs() throws Exception {
        exchange((in, out) -> {
            login(in, out);
            assertEquals('X', new Xwp().read(in, false).type);
        }, url -> {
            try (Connection c = DriverManager.getConnection(url, MEMBER, TOKEN)) {
                DatabaseMetaData m = c.getMetaData();
                String procedure = "PROCEDURE_CAT PROCEDURE_SCHEM PROCEDURE_NAME ";
                String function = "FUNCTION_CAT FUNCTION_SCHEM FUNCTION_NAME ";
                String parameter = "COLUMN_NAME COLUMN_TYPE DATA_TYPE TYPE_NAME PRECISION LENGTH SCALE RADIX NULLABLE REMARKS ";
                String tail = "CHAR_OCTET_LENGTH ORDINAL_POSITION IS_NULLABLE SPECIFIC_NAME";
                emptyCatalog(m.getProcedures(null, null, "%"), procedure +
                        "RESERVED1 RESERVED2 RESERVED3 REMARKS PROCEDURE_TYPE SPECIFIC_NAME", "VVVVVVVSV");
                emptyCatalog(m.getFunctions(null, null, "%"), function +
                        "REMARKS FUNCTION_TYPE SPECIFIC_NAME", "VVVVSV");
                emptyCatalog(m.getProcedureColumns(null, null, "%", "%"), procedure + parameter +
                        "COLUMN_DEF SQL_DATA_TYPE SQL_DATETIME_SUB " + tail, "VVVVSIVIISSSVVIIIIVV");
                emptyCatalog(m.getFunctionColumns(null, null, "%", "%"), function + parameter + tail,
                        "VVVVSIVIISSSVIIVV");
                emptyCatalog(m.getClientInfoProperties(), "NAME MAX_LEN DEFAULT_VALUE DESCRIPTION", "VIVV");
            }
        });
    }

    @Test void localCatalogsNeedNoMetaRequest() throws Exception {
        exchange((in, out) -> {
            login(in, out);
            assertEquals('X', new Xwp().read(in, false).type);
        }, url -> {
            try (Connection c = DriverManager.getConnection(url, MEMBER, TOKEN); Statement s = c.createStatement()) {
                DatabaseMetaData m = c.getMetaData();
                assertSame(c, m.getConnection());
                assertEquals(MEMBER, m.getUserName());
                assertEquals(url.split("[?]")[0], m.getURL());
                assertEquals("test", m.getDatabaseProductVersion());
                assertEquals(" ", m.getIdentifierQuoteString());
                assertTrue(m.isReadOnly());
                assertTrue(m.nullsAreSortedLow());
                assertFalse(m.nullsAreSortedHigh());
                assertFalse(m.nullsAreSortedAtStart());
                assertFalse(m.nullsAreSortedAtEnd());
                assertEquals(Connection.TRANSACTION_NONE, c.getTransactionIsolation());
                assertFalse(m.supportsTransactions());
                assertFalse(m.supportsBatchUpdates());
                assertFalse(m.supportsGetGeneratedKeys());
                assertTrue(m.supportsResultSetConcurrency(ResultSet.TYPE_FORWARD_ONLY, ResultSet.CONCUR_READ_ONLY));
                assertFalse(m.supportsResultSetConcurrency(ResultSet.TYPE_FORWARD_ONLY, ResultSet.CONCUR_UPDATABLE));
                assertFalse(m.supportsResultSetType(ResultSet.TYPE_SCROLL_INSENSITIVE));
                s.setEscapeProcessing(false);
                s.setEscapeProcessing(true);
                try (ResultSet r = m.getTypeInfo()) {
                    assertEquals(18, r.getMetaData().getColumnCount());
                    Set<Integer> codes = new HashSet<>();
                    Set<String> names = new HashSet<>();
                    int last = Integer.MIN_VALUE;
                    while (r.next()) {
                        int code = r.getInt("DATA_TYPE");
                        assertTrue(code >= last);
                        last = code;
                        codes.add(code);
                        assertTrue(names.add(r.getString("TYPE_NAME")));
                        if (r.getBoolean("FIXED_PREC_SCALE")) {
                            assertEquals("CURRENCY", r.getString("TYPE_NAME"));
                            assertEquals(4, r.getShort("MAXIMUM_SCALE"));
                        }
                        assertEquals(DatabaseMetaData.typeNullable, r.getShort("NULLABLE"));
                    }
                    assertEquals(Set.of(1,12,-5,3,4,8,16,91,2014,-1,-4), codes);
                }
                try (ResultSet r = m.getCatalogs(); ResultSet schemas = m.getSchemas(); ResultSet t = m.getTableTypes()) {
                    assertTrue(r.next());
                    assertEquals("cascade", r.getString(1));
                    assertFalse(schemas.next());
                    assertTrue(t.next());
                    assertEquals("TABLE", t.getString(1));
                }
            }
        });
    }

    @Test void unicodeTextStaysInsideSqlQuotes() throws Exception {
        String name = "Zo\u00eb \u6771\u4eac e\u0301 \ud83c\udf0d";
        assertEquals("('" + name + "')", literal(name, JDBCType.NVARCHAR));
        assertEquals("('\u00e9''\u00df\\\\\"\n\177')",
                literal("\u00e9'\u00df\\\"\n\177", Types.VARCHAR));
    }

    @Test void nulInTextIsRejectedAtBind() throws SQLException {
        Parameters p = new Parameters("?");
        assertEquals("22021", assertThrows(SQLException.class,
                () -> p.bind("setString", new Object[]{1, "a\0b"})).getSQLState());
    }

    @Test void binaryParametersKeepByteValues() throws Exception {
        byte[] data = {(byte) 0xc3, (byte) 0xa9, 0, (byte) 0xff};
        assertEquals("(CHR(195) + CHR(169) + CHR(0) + CHR(255))", literal(data, Types.VARBINARY));
    }

    @Test void unpairedSurrogateIsRejectedBeforeSending() {
        assertEquals("22021", assertThrows(SQLException.class, () -> literal("\ud800", Types.VARCHAR)).getSQLState());
    }
}
