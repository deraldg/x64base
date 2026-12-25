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
    private int nonce;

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
                           boolean blankAsNull, int fetchSize, int connectMs, int socketMs) throws SQLException {
        Socket socket = new Socket(Proxy.NO_PROXY);
        boolean success = false;
        try {
            socket.connect(address, connectMs);
            socket.setSoTimeout(socketMs == 0 ? connectMs :
                    connectMs == 0 ? socketMs : Math.min(connectMs, socketMs));
            XwpConnection connection = new XwpConnection(socket, database);
            connection.timed.start(connectMs, socketMs);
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
                "blank_as_null", blank ? "1" : "0", "fetch_size", Integer.toString(fetch), "read_only", "1");
        Xwp.Message welcome = expect('w');
        if ((short) welcome.fields.get(0) != major ||
                Short.toUnsignedInt((short) welcome.fields.get(1)) > minor) throw Xwp.invalid();
        Xwp.send(output, 'A', member, token);
        if (!member.equals(expect('a').fields.get(0))) throw Xwp.invalid();
        ready();
    }

    private Xwp.Message expect(char type) throws IOException, SQLException {
        input.mark(1);
        int actual = input.readUnsignedByte();
        input.reset();
        if (actual != type && actual != 'e') throw violation(actual);
        Xwp.Message message;
        try {
            message = codec.read(input, false);
        } catch (SQLException invalid) {
            throw violation(actual);
        }
        if (message.type == 'e') {
            String state = ((Xwp.State) message.fields.get(1)).value;
            int vendor = (int) message.fields.get(2);
            // A login peer may echo secrets in its text. Keep only structured diagnostics.
            if (state.equals("28000"))
                throw new SQLInvalidAuthorizationSpecException("Authentication failed", state, vendor);
            throw new SQLException("XWP request refused", state, vendor);
        }

        return message;
    }

    private SQLException violation(int type) {
        try {
            Xwp.send(output, 'e', 0, new Xwp.State("08P01"), 0, "protocol violation",
                    "frame type " + type + " at offset 0");
        } catch (IOException | SQLException ignored) {
            // Preserve the original protocol error even if the peer has disconnected.
        }
        return Xwp.invalid();
    }

    private void ready() throws IOException, SQLException {
        if ((byte) expect('z').fields.get(0) != 'I') throw Xwp.invalid();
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
        try { Xwp.send(output, 'X'); }
        catch (IOException e) { throw new SQLException("Could not send BYE", "08006", e); }
        finally { disconnect(socket); }
    }

    public boolean isClosed() { return socket.isClosed(); }

    private void checkOpen() throws SQLException {
        if (isClosed()) throw new SQLException("Connection closed", "08003");
    }

    private SQLException unsupported() throws SQLException {
        checkOpen();
        return new SQLFeatureNotSupportedException("Operation unavailable on this XWP connection", "0A000");
    }

    public boolean isReadOnly() throws SQLException { checkOpen(); return true; }
    public void setReadOnly(boolean value) throws SQLException { checkOpen(); if (!value) throw unsupported(); }
    public String getCatalog() throws SQLException { checkOpen(); return database; }
    public boolean getAutoCommit() throws SQLException { checkOpen(); return true; }
    public void setAutoCommit(boolean value) throws SQLException { checkOpen(); if (!value) throw unsupported(); }
    public SQLWarning getWarnings() throws SQLException { checkOpen(); return null; }
    public void clearWarnings() throws SQLException { checkOpen(); }
    public boolean isWrapperFor(Class<?> type) { return type.isInstance(this); }
    public <T> T unwrap(Class<T> type) throws SQLException {
        if (!isWrapperFor(type)) throw new SQLException("Not a wrapper for that type", "HY000");
        return type.cast(this);
    }

    public void abort(Executor executor) throws SQLException {
        if (executor == null) throw new SQLException("Missing executor", "HY009");
        disconnect(socket);
    }

    public Statement createStatement() throws SQLException { throw unsupported(); }
    public Statement createStatement(int t, int c) throws SQLException { throw unsupported(); }
    public Statement createStatement(int t, int c, int h) throws SQLException { throw unsupported(); }
    public PreparedStatement prepareStatement(String s) throws SQLException { throw unsupported(); }
    public PreparedStatement prepareStatement(String s, int keys) throws SQLException { throw unsupported(); }
    public PreparedStatement prepareStatement(String s, int[] ids) throws SQLException { throw unsupported(); }
    public PreparedStatement prepareStatement(String s, String[] names) throws SQLException { throw unsupported(); }
    public PreparedStatement prepareStatement(String s, int t, int c) throws SQLException { throw unsupported(); }
    public PreparedStatement prepareStatement(String s, int t, int c, int h) throws SQLException { throw unsupported(); }
    public CallableStatement prepareCall(String s) throws SQLException { throw unsupported(); }
    public CallableStatement prepareCall(String s, int t, int c) throws SQLException { throw unsupported(); }
    public CallableStatement prepareCall(String s, int t, int c, int h) throws SQLException { throw unsupported(); }
    public String nativeSQL(String s) throws SQLException { throw unsupported(); }
    public void commit() throws SQLException { throw unsupported(); }
    public void rollback() throws SQLException { throw unsupported(); }
    public void rollback(Savepoint point) throws SQLException { throw unsupported(); }
    public DatabaseMetaData getMetaData() throws SQLException { throw unsupported(); }
    public void setCatalog(String name) throws SQLException { throw unsupported(); }
    public void setTransactionIsolation(int level) throws SQLException { throw unsupported(); }
    public int getTransactionIsolation() throws SQLException { throw unsupported(); }
    public Map<String, Class<?>> getTypeMap() throws SQLException { throw unsupported(); }
    public void setTypeMap(Map<String, Class<?>> map) throws SQLException { throw unsupported(); }
    public void setHoldability(int hold) throws SQLException { throw unsupported(); }
    public int getHoldability() throws SQLException { throw unsupported(); }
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
    public String getSchema() throws SQLException { throw unsupported(); }
    public void setNetworkTimeout(Executor executor, int ms) throws SQLException { throw unsupported(); }
    public int getNetworkTimeout() throws SQLException { throw unsupported(); }
}
