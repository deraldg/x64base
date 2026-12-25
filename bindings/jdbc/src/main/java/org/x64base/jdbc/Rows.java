// Copyright (c) 2026 Derald Grimwood
// Licensed under the GNU GPL v3; see LICENSING.md
package org.x64base.jdbc;

import java.io.*;
import java.math.BigDecimal;
import java.nio.ByteBuffer;
import java.nio.charset.*;
import java.sql.*;
import java.time.*;
import java.util.ArrayDeque;
import java.util.List;

final class Rows extends JdbcObject {
    final Query owner;
    final int id;
    int fetch;
    long received;
    long updateCount = -1;
    Columns columns;
    SQLException failure;
    private final ArrayDeque<Object[]> pending = new ArrayDeque<>();
    java.util.function.Predicate<Object[]> filter;
    private Object[] row;

    void add(Object... values) {
        if (values.length != columns.count) throw new IllegalArgumentException("Catalog row width");
        pending.add(values);
        ++received;
    }
    private int position;
    private boolean closed, wasNull;
    private SQLWarning warnings;
    // A notice precedes its ROWS frame, which may be several next() calls away.
    private final java.util.Map<Long, SQLWarning> notices = new java.util.HashMap<>();

    Rows(Query owner, int id) {
        this.owner = owner;
        this.id = id;
        fetch = owner.fetch;
    }

    void describe(Xwp.Message m) throws SQLException { columns = new Columns(m); }

    void notice(SQLWarning warning) {
        if (owner.warnings == null) owner.warnings = warning;
        else owner.warnings.setNextWarning(warning);
        if (columns != null) {
            SQLWarning copy = new SQLWarning(warning.getMessage(), warning.getSQLState());
            SQLWarning head = notices.putIfAbsent(received, copy);
            if (head != null) head.setNextWarning(copy);
        }
    }

    interface Frames { Xwp.Message next() throws SQLException, IOException; }

    void read(Xwp.Message m, Frames frames) throws SQLException, IOException {
        List<Object> fields = m.fields;
        int count = Short.toUnsignedInt((short) fields.get(1));
        int at = 2;
        for (int r = 0; r < count; ++r) {
            Object[] values = new Object[columns.count];
            for (int i = 0; i < values.length; ++i) {
                byte tag = (byte) fields.get(at++);
                if (tag == 0) continue;
                if (tag == 2 && r != count-1) throw Xwp.invalid();
                Object raw = tag == 2 ? chunks(frames, i) : fields.get(at++);
                values[i] = decode(columns.type(i), raw);
            }
            pending.add(values);
            ++received;
        }
    }

    private Object chunks(Frames frames, int column) throws IOException, SQLException {
        ByteArrayOutputStream bytes = new ByteArrayOutputStream();
        long total = -1;
        for (;;) {
            Xwp.Message m = frames.next();
            List<Object> f = m.fields;
            if (m.type != 'l' || (int) f.get(0) != id || Short.toUnsignedInt((short) f.get(1)) != column)
                throw Xwp.invalid();
            long declared = (long) f.get(2);
            if (declared < -1 || declared > Integer.MAX_VALUE ||
                    (total != -1 && declared != -1 && declared != total)) throw Xwp.invalid();
            if (declared != -1) total = declared;
            byte[] data = (byte[]) f.get(4);
            long size = (long) bytes.size() + data.length;
            if (size > Integer.MAX_VALUE || (total != -1 && size > total)) throw Xwp.invalid();
            bytes.writeBytes(data);
            if ((byte) f.get(3) == 1) break;
        }
        if (total != -1 && bytes.size() != total) throw Xwp.invalid();
        if (columns.type(column) == Types.LONGVARBINARY) return bytes.toByteArray();
        ByteBuffer b = ByteBuffer.wrap(bytes.toByteArray());
        switch (columns.type(column)) {
            case Types.INTEGER: case Types.DATE: if (b.remaining() == 4) return b.getInt(); break;
            case Types.DOUBLE: case Types.TIMESTAMP_WITH_TIMEZONE: case Types.BIGINT:
                if (b.remaining() == 8) return b.getLong();
                break;
            case Types.BOOLEAN: if (b.remaining() == 1 && (b.get(0) & 254) == 0) return b.get(); break;
            default:
                try {
                    String text = StandardCharsets.UTF_8.newDecoder().decode(b).toString();
                    if (text.indexOf(0) < 0 && !text.startsWith("\ufeff")) return text;
                } catch (CharacterCodingException bad) { throw Xwp.invalid(); }
        }
        throw Xwp.invalid();
    }

    private static Object decode(int type, Object raw) throws SQLException {
        try {
            switch (type) {
                case Types.DATE: return LocalDate.ofEpochDay((int) raw);
                case Types.TIMESTAMP_WITH_TIMEZONE: return Instant.ofEpochMilli((long) raw).atOffset(ZoneOffset.UTC);
                case Types.DOUBLE: return Double.longBitsToDouble((long) raw);
                case Types.BOOLEAN: return (byte) raw != 0;
                case Types.DECIMAL: return new BigDecimal((String) raw);
                default: return raw;
            }
        } catch (NumberFormatException | DateTimeException invalid) { throw Xwp.invalid(); }
    }

    void close() throws SQLException {
        if (closed) return;
        closed = true;
        pending.clear();
        notices.clear();
        row = null;
        owner.connection.discard(this);
    }

    private boolean advance() throws SQLException {
        row = null;
        do {
            if (pending.isEmpty()) owner.connection.fetch(this);
            warnings = notices.remove(received - pending.size());
            row = pending.poll();
        } while (row != null && filter != null && !filter.test(row));
        if (row != null) {
            ++position;
            return true;
        }
        if (failure != null) {
            SQLException error = failure;
            failure = null;
            throw error;
        }
        return false;
    }

    @Override Object call(String method, Object[] args) throws SQLException {
        synchronized (owner.connection) {
            if (method.equals("isClosed")) return closed || owner.connection.isClosed();
            if (method.equals("close")) { close(); return null; }
            if (closed || owner.connection.isClosed()) throw new SQLException("Result closed", "24000");
            switch (method) {
                case "next": return advance();
                case "wasNull": return wasNull;
                case "getStatement": return owner.proxy;
                case "getMetaData": return columns.as(ResultSetMetaData.class);
                case "getType": return ResultSet.TYPE_FORWARD_ONLY;
                case "getConcurrency": return ResultSet.CONCUR_READ_ONLY;
                case "getHoldability": return owner.connection.getHoldability();
                case "getFetchSize": return fetch;
                case "setFetchSize": fetch = nonnegative((int) args[0]); return null;
                case "getFetchDirection": return ResultSet.FETCH_FORWARD;
                case "getWarnings": return warnings;
                case "clearWarnings": warnings = null; return null;
                case "getRow": return row == null ? 0 : position;
                case "findColumn": return columns.index(args[0])+1;
                default:
                    if (!method.startsWith("get") || args.length == 0) throw unsupported();
                    if (row == null) throw new SQLException("No current row", "24000");
                    Object v = row[columns.index(args[0])];
                    wasNull = v == null;
                    return Values.get(method, args, v);
            }
        }
    }
}
