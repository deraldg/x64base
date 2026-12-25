// Copyright (c) 2026 Derald Grimwood
// Licensed under the GNU GPL v3; see LICENSING.md
package org.x64base.jdbc;

import java.io.*;
import java.net.*;
import java.sql.*;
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
                assertThrows(SQLFeatureNotSupportedException.class, c::createStatement);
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
                "localhost/db?ssl=true", "localhost/db?readOnly=false", "localhost/db?blankAsNull=maybe")) {
            SQLException e = assertThrows(SQLException.class,
                    () -> driver.connect("jdbc:x64base://" + address + (address.contains("?") ? "&" : "?") + "user=test&password=" + TOKEN, new Properties()));
            assertTrue(Set.of("08001", "0A000").contains(e.getSQLState()));
            assertFalse(e.toString().contains(TOKEN));
        }
    }
}
