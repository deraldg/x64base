// Copyright (c) 2026 Derald Grimwood
// Licensed under the GNU GPL v3; see LICENSING.md
package org.x64base.jdbc;

import java.sql.*;
import java.util.concurrent.*;

final class Query extends JdbcObject {
    private static final ScheduledThreadPoolExecutor TIMER = new ScheduledThreadPoolExecutor(1, r -> {
        Thread t = new Thread(r, "x64base-query-timeout");
        t.setDaemon(true);
        return t;
    });
    static { TIMER.setRemoveOnCancelPolicy(true); }

    final XwpConnection connection;
    final Parameters parameters;
    int fetch, maxRows;
    private int seconds;
    private boolean closed;
    private Rows current, keys;
    private long updateCount = -1;
    SQLWarning warnings;

    Query(XwpConnection connection, String sql) {
        this.connection = connection;
        parameters = sql == null ? null : new Parameters(sql);
        fetch = connection.defaultFetch;
    }

    // Separate from the connection monitor. A late timer cannot cancel the next request.
    private Object running;
    private boolean expired;
    private ScheduledFuture<?> timer;

    synchronized void arm() {
        expired = false;
        Object ticket = running = new Object();
        if (seconds > 0) timer = TIMER.schedule(() -> {
            synchronized (this) {
                if (ticket != running) return;
                expired = true;
                try { connection.cancelQuery(); }
                catch (SQLException failure) { connection.breakSession(); }
            }
        }, seconds, TimeUnit.SECONDS);
    }

    synchronized void disarm() {
        running = null;
        if (timer != null) timer.cancel(false);
        timer = null;
    }

    synchronized boolean timedOut() { return expired; }

    private synchronized void cancel() throws SQLException {
        if (running != null) connection.cancelQuery();
    }

    private void release() throws SQLException {
        if (current != null) current.close();
        if (keys != null) keys.close();
        keys = current = null;
        updateCount = -1;
    }

    private ResultSet result() {
        return current == null ? null : current.as(ResultSet.class);
    }

    @Override Object call(String method, Object[] args) throws SQLException {
        if (method.equals("cancel")) {
            cancel();
            return null;
        }
        synchronized (connection) {
            if (method.equals("isClosed")) return closed || connection.isClosed();
            if (method.equals("close")) {
                closed = true;
                release();
                return null;
            }
            if (closed || connection.isClosed()) throw new SQLException("Statement closed", "HY010");
            switch (method) {
                case "setEscapeProcessing": break; // SQLSEL passes through unchanged.
                case "getConnection": return connection;
                case "getFetchSize": return fetch;
                case "setFetchSize": fetch = nonnegative((int) args[0]); break;
                case "getFetchDirection": return ResultSet.FETCH_FORWARD;
                case "setFetchDirection":
                    if ((int) args[0] != ResultSet.FETCH_FORWARD) throw unsupported();
                    break;
                case "getResultSetType": return ResultSet.TYPE_FORWARD_ONLY;
                case "getResultSetConcurrency": return ResultSet.CONCUR_READ_ONLY;
                case "getResultSetHoldability": return connection.getHoldability();
                case "getMaxRows": return maxRows;
                case "setMaxRows": maxRows = nonnegative((int) args[0]); break;
                case "getQueryTimeout": return seconds;
                case "setQueryTimeout": seconds = nonnegative((int) args[0]); break;
                case "clearWarnings": warnings = null; break;
                case "getWarnings": return warnings;
                case "getUpdateCount": return (int) updateCount;
                case "getLargeUpdateCount": return updateCount;
                case "getGeneratedKeys":
                    if (!connection.supportsKeys()) throw unsupported();
                    if (keys == null) {
                        keys = new Rows(this, 0);
                        keys.columns = new Columns("GENERATED_KEY", Types.VARCHAR);
                    }
                    return keys.as(ResultSet.class);
                case "getResultSet": return result();
                case "getMoreResults":
                    if (args.length > 0 && (int) args[0] == Statement.KEEP_CURRENT_RESULT) throw unsupported();
                    release();
                    return false;
                case "executeQuery": case "execute": case "executeUpdate": case "executeLargeUpdate":
                    if (parameters == null && args.length == 2) {
                        if (!(args[1] instanceof Integer)) throw unsupported();
                        int mode = (int) args[1];
                        if (mode != Statement.NO_GENERATED_KEYS &&
                                (mode != Statement.RETURN_GENERATED_KEYS || !connection.supportsKeys()))
                            throw unsupported();
                    } else if (args.length != (parameters == null ? 1 : 0)) throw unsupported();
                    String sql = parameters == null ? (String) args[0] : parameters.render();
                    if (sql == null) throw new SQLException("Missing SQL", "HY009");
                    if (method.equals("executeQuery") && !connection.isReadOnly() && Parameters.isDml(sql))
                        throw new SQLException("Use executeUpdate or execute for writes", "02000");
                    release();
                    warnings = null;
                    Rows response = connection.request(this, 'Q', sql, fetch, maxRows);
                    if (response.updateCount >= 0) {
                        updateCount = response.updateCount;
                        if (response.columns != null) keys = response;
                        if (method.equals("execute")) return false;
                        if (method.equals("executeLargeUpdate")) return updateCount;
                        if (method.equals("executeUpdate")) return (int) updateCount;
                        throw new SQLException("No query result", "02000");
                    }
                    current = response;
                    if (method.equals("execute")) return true;
                    if (method.equals("executeQuery")) return result();
                    release();
                    throw new SQLException("Query returned a result set", "0100E");
                case "clearParameters": parameters.clear(); break;
                default:
                    if (parameters == null) throw unsupported();
                    parameters.bind(method, args);
            }
            return null;
        }
    }
}
