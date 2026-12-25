// Copyright (c) 2026 Derald Grimwood
// Licensed under the GNU GPL v3; see LICENSING.md
package org.x64base.jdbc;

import java.io.*;
import java.net.*;
import java.sql.*;
import java.util.Map;
import java.util.Properties;
import java.util.concurrent.Executor;

final class XwpConnection implements Connection {
    private final Socket socket;
    private final DataInputStream input;
    private final TimedInput timed;
    private final OutputStream output;
    private final Xwp codec = new Xwp();
    private final String database;
    private Catalog metadata;
    private int nonce;
    private boolean authenticated;
    private boolean readOnly, inTransaction;
    private boolean autoCommit = true;

    private XwpConnection(Socket socket, String database) throws IOException {
        this.socket = socket;
        this.database = database;
        timed = new TimedInput(socket.getInputStream());
        input = new DataInputStream(new BufferedInputStream(timed));
        output = socket.getOutputStream();
    }

    // A read timeout alone restarts for each fragment. Bound the whole exchange.
    private final class TimedInput extends FilterInputStream {
        private long deadline;
        private int idle;

        TimedInput(InputStream in) { super(in); }

        void start(int timeout, int idleTimeout) {
            deadline = timeout == 0 ? 0 : System.nanoTime() + timeout * 1_000_000L;
            idle = idleTimeout;
        }

        @Override public int read(byte[] data, int offset, int length) throws IOException {
            if (deadline != 0) {
                long left = deadline - System.nanoTime();
                if (left <= 0) throw new SocketTimeoutException("XWP deadline expired");
                int ms = (int) ((left + 999_999) / 1_000_000);
                socket.setSoTimeout(idle == 0 ? ms : Math.min(ms, idle));
            }
            return super.read(data, offset, length);
        }
    }

    static Connection open(InetSocketAddress address, String database, String member, String token,
                           boolean readOnly, boolean blankAsNull, int fetchSize, int connectMs, int socketMs) throws SQLException {
        Socket socket = new Socket(Proxy.NO_PROXY);
        boolean success = false;
        try {
            socket.connect(address, connectMs);
            socket.setSoTimeout(socketMs == 0 ? connectMs :
                    connectMs == 0 ? socketMs : Math.min(connectMs, socketMs));
            XwpConnection connection = new XwpConnection(socket, database);
            connection.timed.start(connectMs, socketMs);
            connection.readOnly = readOnly;
            connection.login(member, token, blankAsNull, fetchSize);
            connection.timed.start(0, socketMs);
            socket.setSoTimeout(socketMs);
            success = true;
            return connection;
        } catch (IOException e) {
            throw new SQLNonTransientConnectionException("XWP connection failed",
                    socket.isConnected() ? "08006" : "08001", e);
        } finally {
            if (!success) disconnect(socket);
        }
    }

    private void login(String member, String token, boolean blank, int fetch) throws IOException, SQLException {
        short major = 1, minor = 4;
        Xwp.send(output, (char) 0, major, minor);
        Xwp.send(output, 'H', major, minor, "x64base-jdbc", "0.1.0", database, (short) 3,
                "blank_as_null", blank ? "1" : "0", "fetch_size", Integer.toString(fetch), "read_only", readOnly ? "1" : "0");
        Xwp.Message welcome = expect('w');
        if ((short) welcome.fields.get(0) != major ||
                Short.toUnsignedInt((short) welcome.fields.get(1)) > minor) throw Xwp.invalid();
        version = (short) welcome.fields.get(1);
        if (!readOnly && version < 2) throw unsupported();
        session = (int) welcome.fields.get(4);
        cancelKey = (long) welcome.fields.get(5);
        defaultFetch = fetch;
        Xwp.send(output, 'A', member, token);
        if (!member.equals(expect('a').fields.get(0))) throw Xwp.invalid();
        ready();
        metadata = new Catalog(this, member, (String) welcome.fields.get(2), (String) welcome.fields.get(3));
        authenticated = true;
    }

    private int session, nextId;
    private long cancelKey;
    private short version;
    int defaultFetch;
    private SQLWarning warnings;
    private Rows active;

    private Xwp.Message expect(char type) throws IOException, SQLException {
        for (;;) {
            Xwp.Message m = readFrame();
            if (m.type == type) return m;
            if (m.type == 'n') {
                // Even a login notice could contain an echoed credential.
                notice(m, null, !authenticated);
                continue;
            }
            if (m.type != 'e') throw violation(m.type);
            String state = ((Xwp.State) m.fields.get(1)).value;
            int vendor = (int) m.fields.get(2);
            if (state.equals("28000"))
                throw new SQLInvalidAuthorizationSpecException("Authentication failed", state, vendor);
            throw new SQLException("XWP request refused", state, vendor);
        }
    }

    private Xwp.Message readFrame() throws IOException, SQLException {
        input.mark(1);
        int actual = input.readUnsignedByte();
        input.reset();
        try { return codec.read(input, false); }
        catch (SQLException invalid) { throw violation(actual); }
    }

    private void notice(Xwp.Message m, Rows rows, boolean redact) throws SQLException {
        int id = (int) m.fields.get(0);
        SQLWarning warning = new SQLWarning(redact ? "XWP connection notice" : (String) m.fields.get(2),
                ((Xwp.State) m.fields.get(1)).value);
        if (id == 0) {
            if (warnings == null) warnings = warning;
            else warnings.setNextWarning(warning);
        } else if (rows != null && id == rows.id) rows.notice(warning);
        else throw violation(m.type);
    }

    private Xwp.Message reply(Rows rows) throws IOException, SQLException {
        Xwp.Message m;
        while ((m = readFrame()).type == 'n') notice(m, rows, false);
        if (m.type != 'z' && (m.fields.isEmpty() || !m.fields.get(0).equals(rows.id)
                && !(m.type == 'e' && m.fields.get(0).equals(0)))) throw violation(m.type);
        return m;
    }

    // XWP 7.3 has only one server cursor. Detach just the unread tail on overlap.
    synchronized Rows request(Query owner, char type, Object... arguments) throws SQLException {
        checkOpen();
        while (active != null) fetch(active);
        if (++nextId == 0) ++nextId;
        Rows rows = new Rows(owner, nextId);
        Object[] fields = new Object[arguments.length+1];
        fields[0] = nextId;
        System.arraycopy(arguments, 0, fields, 1, arguments.length);
        exchange(rows, type, fields);
        return rows;
    }

    synchronized void fetch(Rows rows) throws SQLException {
        checkOpen();
        if (active == rows) exchange(rows, 'F', rows.id, rows.fetch);
    }

    synchronized void discard(Rows rows) throws SQLException {
        if (!isClosed() && active == rows) exchange(rows, 'C', rows.id);
    }

    private void exchange(Rows rows, char request, Object... fields) throws SQLException {
        try {
            Xwp.send(output, request, fields);
            rows.owner.arm();
            active = null;
            Xwp.Message m = reply(rows);
            if ((request == 'Q' || request == 'M') && m.type == 'd') {
                rows.describe(m);
                m = reply(rows);
            }
            long before = rows.received;
            while (request != 'C' && m.type == 'r' && rows.columns != null) {
                rows.read(m, this::readFrame);
                m = reply(rows);
            }
            if (m.type == 'e') {
                String state = ((Xwp.State) m.fields.get(1)).value;
                String text = (String) m.fields.get(3);
                int code = (int) m.fields.get(2);
                SQLException error = rows.owner.timedOut() && state.equals("57014")
                        ? new SQLTimeoutException(text, state, code) : new SQLException(text, state, code);
                if (state.startsWith("08") || state.startsWith("28") || state.equals("57P01")) {
                    disconnect(socket);
                    throw error;
                }
                if (rows.columns == null || request == 'C') {
                    requireReady(reply(rows));
                    throw error;
                }
                rows.failure = error;
                m = reply(rows);
            } else if (request != 'C') {
                if (m.type != 'c') throw violation(m.type);
                long count = (long) m.fields.get(1);
                boolean more = (byte) m.fields.get(2) != 0;
                String tag = (String) m.fields.get(3);
                if (request == 'Q' && ("INSERT".equals(tag) || "UPDATE".equals(tag) || "DELETE".equals(tag))) {
                    // INSERT can carry a key result, separate from the JDBC update count.
                    if (readOnly || more || count < 0 || (rows.columns != null &&
                            (!"INSERT".equals(tag) || count != rows.received))) throw violation(m.type);
                    rows.updateCount = count;
                } else if (rows.columns == null || count != rows.received) throw violation(m.type);
                if (more) {
                    if (before == rows.received) throw violation(m.type);
                    active = rows;
                }
                m = reply(rows);
            }
            requireReady(m);
        } catch (IOException e) {
            disconnect(socket);
            throw new SQLNonTransientConnectionException("XWP exchange failed", "08006", e);
        } catch (SQLException e) {
            if ("08P01".equals(e.getSQLState()) && !isClosed()) throw violation(request);
            throw e;
        } finally {
            rows.owner.disarm();
        }
    }

    private void requireReady(Xwp.Message m) throws SQLException {
        if (m.type != 'z') throw violation(m.type);
        inTransaction = (byte) m.fields.get(0) == 'T';
        if (inTransaction && autoCommit) throw violation(m.type);
    }

    // Independent socket: the connection monitor is held by the blocked reader.
    void cancelQuery() throws SQLException {
        try (Socket other = new Socket(Proxy.NO_PROXY)) {
            other.connect(socket.getRemoteSocketAddress(), 3000);
            other.setSoTimeout(3000);
            Xwp.send(other.getOutputStream(), (char) 0, (short) 1, version);
            Xwp.send(other.getOutputStream(), 'K', session, cancelKey);
            if (other.getInputStream().read() != -1) throw Xwp.invalid();
        } catch (IOException e) {
            throw new SQLException("XWP cancel failed", "08006", e);
        }
    }

    private SQLException violation(int type) {
        try {
            Xwp.send(output, 'e', 0, new Xwp.State("08P01"), 0, "protocol violation",
                    "frame type " + type + " at offset 0");
        } catch (IOException | SQLException ignored) {
            // Preserve the original protocol error even if the peer has disconnected.
        }
        disconnect(socket);
        return Xwp.invalid();
    }

    private void ready() throws IOException, SQLException {
        requireReady(expect('z'));
    }

    public synchronized boolean isValid(int seconds) throws SQLException {
        if (seconds < 0) throw new SQLException("Negative validation timeout", "HY092");
        if (isClosed()) return false;
        try {
            int previous = socket.getSoTimeout();
            timed.start((int) Math.min(seconds * 1000L, Integer.MAX_VALUE), previous);
            Xwp.send(output, 'P', ++nonce);
            if ((int) expect('p').fields.get(0) != nonce) throw Xwp.invalid();
            ready();
            timed.start(0, previous);
            socket.setSoTimeout(previous);
            return true;
        } catch (IOException | SQLException failure) {
            disconnect(socket);
            return false;
        }
    }

    private static void disconnect(Socket socket) {
        try { socket.close(); } catch (IOException ignored) { /* already unusable */ }
    }

    public synchronized void close() throws SQLException {
        if (isClosed()) return;
        try {
            if (inTransaction) rollback();
            Xwp.send(output, 'X');
        }
        catch (IOException e) { throw new SQLException("Could not send BYE", "08006", e); }
        finally { disconnect(socket); }
    }

    public boolean isClosed() { return socket.isClosed(); }

    void checkOpen() throws SQLException {
        if (isClosed()) throw new SQLException("Connection closed", "08003");
    }

    private SQLException unsupported() throws SQLException {
        checkOpen();
        return new SQLFeatureNotSupportedException("Operation unavailable on this XWP connection", "0A000");
    }

    public boolean isReadOnly() throws SQLException { checkOpen(); return readOnly; }
    public void setReadOnly(boolean value) throws SQLException { checkOpen(); if (value != readOnly) throw unsupported(); }
    public String getCatalog() throws SQLException { checkOpen(); return database; }
    boolean supportsTransactions() { return version >= 2; }
    boolean supportsKeys() { return version >= 3; }

    public synchronized boolean getAutoCommit() throws SQLException { checkOpen(); return autoCommit; }

    public synchronized void setAutoCommit(boolean value) throws SQLException {
        checkOpen();
        if (autoCommit == value) return;
        transaction(value ? 1 : 2);
        autoCommit = value;
    }

    private void transaction(int op) throws SQLException {
        checkOpen();
        if (!supportsTransactions()) throw unsupported();
        if (op >= 3 && autoCommit) throw new SQLException("Auto-commit enabled", "25000");
        while (active != null) fetch(active);
        try {
            Xwp.send(output, 'T', (byte) op);
            Xwp.Message m;
            do {
                m = readFrame();
                if (m.type == 'n') notice(m, null, false);
            } while (m.type == 'n');
            if (m.type == 'e') {
                SQLException error = new SQLException((String) m.fields.get(3),
                        ((Xwp.State) m.fields.get(1)).value, (int) m.fields.get(2));
                ready();
                throw error;
            }
            requireReady(m);
            if (inTransaction) throw violation(m.type);
        } catch (IOException e) {
            disconnect(socket);
            throw new SQLNonTransientConnectionException("XWP transaction failed", "08006", e);
        }
    }
    public SQLWarning getWarnings() throws SQLException { checkOpen(); return warnings; }
    public void clearWarnings() throws SQLException { checkOpen(); warnings = null; }
    public boolean isWrapperFor(Class<?> type) { return type.isInstance(this); }
    public <T> T unwrap(Class<T> type) throws SQLException {
        if (!isWrapperFor(type)) throw new SQLException("Not a wrapper for that type", "HY000");
        return type.cast(this);
    }

    void breakSession() { disconnect(socket); }

    public void abort(Executor executor) throws SQLException {
        if (executor == null) throw new SQLException("Missing executor", "HY009");
        disconnect(socket);
    }

    private void mode(int t, int c, int h) throws SQLException {
        if (t != ResultSet.TYPE_FORWARD_ONLY || c != ResultSet.CONCUR_READ_ONLY || h != getHoldability())
            throw unsupported();
    }

    public Statement createStatement() throws SQLException {
        checkOpen();
        return new Query(this, null).as(Statement.class);
    }
    public Statement createStatement(int t, int c) throws SQLException {
        return createStatement(t, c, getHoldability());
    }
    public Statement createStatement(int t, int c, int h) throws SQLException {
        mode(t, c, h);
        return createStatement();
    }
    public PreparedStatement prepareStatement(String s) throws SQLException {
        checkOpen();
        if (s == null) throw new SQLException("Missing SQL", "HY009");
        return new Query(this, s).as(PreparedStatement.class);
    }
    public PreparedStatement prepareStatement(String s, int keys) throws SQLException {
        if (keys != Statement.NO_GENERATED_KEYS && (keys != Statement.RETURN_GENERATED_KEYS || !supportsKeys())) throw unsupported();
        return prepareStatement(s);
    }
    public PreparedStatement prepareStatement(String s, int t, int c) throws SQLException {
        return prepareStatement(s, t, c, getHoldability());
    }
    public PreparedStatement prepareStatement(String s, int t, int c, int h) throws SQLException {
        mode(t, c, h);
        return prepareStatement(s);
    }
    public PreparedStatement prepareStatement(String s, int[] ids) throws SQLException { throw unsupported(); }
    public PreparedStatement prepareStatement(String s, String[] names) throws SQLException { throw unsupported(); }
    public CallableStatement prepareCall(String s) throws SQLException { throw unsupported(); }
    public CallableStatement prepareCall(String s, int t, int c) throws SQLException { throw unsupported(); }
    public CallableStatement prepareCall(String s, int t, int c, int h) throws SQLException { throw unsupported(); }
    public String nativeSQL(String s) throws SQLException { throw unsupported(); }
    public synchronized void commit() throws SQLException { transaction(3); }
    public synchronized void rollback() throws SQLException { transaction(4); }
    public void rollback(Savepoint point) throws SQLException { throw unsupported(); }
    public synchronized DatabaseMetaData getMetaData() throws SQLException {
        checkOpen();
        return metadata.as(DatabaseMetaData.class);
    }

    String url() {
        String host = socket.getInetAddress() instanceof Inet6Address ? "[::1]" : "127.0.0.1";
        return "jdbc:x64base://" + host + ":" + socket.getPort() + "/" + database;
    }
    public void setCatalog(String name) throws SQLException { throw unsupported(); }
    public synchronized void setTransactionIsolation(int level) throws SQLException {
        checkOpen();
        if (!supportsTransactions()) throw unsupported();
        if (level == TRANSACTION_READ_COMMITTED) return;
        if (level != TRANSACTION_READ_UNCOMMITTED)
            throw new SQLFeatureNotSupportedException("Only READ_COMMITTED available", "HYC00");
        SQLWarning w = new SQLWarning("Using READ_COMMITTED", "01S02");
        if (warnings == null) warnings = w;
        else warnings.setNextWarning(w);
    }
    public int getTransactionIsolation() throws SQLException { checkOpen(); return supportsTransactions() ? TRANSACTION_READ_COMMITTED : TRANSACTION_NONE; }
    public Map<String, Class<?>> getTypeMap() throws SQLException { throw unsupported(); }
    public void setTypeMap(Map<String, Class<?>> map) throws SQLException { throw unsupported(); }
    public void setHoldability(int hold) throws SQLException { throw unsupported(); }
    public int getHoldability() throws SQLException { checkOpen(); return supportsTransactions() ? ResultSet.HOLD_CURSORS_OVER_COMMIT : ResultSet.CLOSE_CURSORS_AT_COMMIT; }
    public Savepoint setSavepoint() throws SQLException { throw unsupported(); }
    public Savepoint setSavepoint(String name) throws SQLException { throw unsupported(); }
    public void releaseSavepoint(Savepoint point) throws SQLException { throw unsupported(); }
    public Clob createClob() throws SQLException { throw unsupported(); }
    public Blob createBlob() throws SQLException { throw unsupported(); }
    public NClob createNClob() throws SQLException { throw unsupported(); }
    public SQLXML createSQLXML() throws SQLException { throw unsupported(); }
    public void setClientInfo(String name, String value) throws SQLClientInfoException { throw new SQLClientInfoException(); }
    public void setClientInfo(Properties props) throws SQLClientInfoException { throw new SQLClientInfoException(); }
    public String getClientInfo(String name) throws SQLException { throw unsupported(); }
    public Properties getClientInfo() throws SQLException { throw unsupported(); }
    public Array createArrayOf(String name, Object[] values) throws SQLException { throw unsupported(); }
    public Struct createStruct(String name, Object[] values) throws SQLException { throw unsupported(); }
    public void setSchema(String name) throws SQLException { throw unsupported(); }
    public String getSchema() throws SQLException { checkOpen(); return null; }
    public void setNetworkTimeout(Executor executor, int ms) throws SQLException { throw unsupported(); }
    public int getNetworkTimeout() throws SQLException { throw unsupported(); }
}
