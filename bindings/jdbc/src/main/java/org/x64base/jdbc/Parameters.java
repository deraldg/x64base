// Copyright (c) 2026 Derald Grimwood
// Licensed under the GNU GPL v3; see LICENSING.md
package org.x64base.jdbc;

import java.math.*;
import java.nio.charset.StandardCharsets;
import java.sql.*;
import java.time.*;
import java.time.format.DateTimeFormatter;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/** XWP has no parameter message. Mirror ODBC-012's literal grammar. */
final class Parameters {
    private final List<String> parts = new ArrayList<>();
    private final String[] values;

    Parameters(String sql) {
        int start = 0;
        char quote = 0;
        for (int i = 0; i < sql.length(); i++) {
            char c = sql.charAt(i);
            if (quote != 0) {
                if (c == quote) quote = 0;
            } else if (c == '\'' || c == '"') quote = c;
            else if (sql.startsWith("--", i)) {
                while (i+1 < sql.length() && "\r\n".indexOf(sql.charAt(i+1)) < 0) i++;
            } else if (sql.startsWith("/*", i)) {
                int end = sql.indexOf("*/", i+2);
                if (end < 0) break;
                i = end+1;
            } else if (c == '?') {
                parts.add(sql.substring(start, i));
                start = i+1;
            }
        }
        values = new String[parts.size()];
        parts.add(sql.substring(start));
    }

    void clear() { Arrays.fill(values, null); }

    String render() throws SQLException {
        StringBuilder sql = new StringBuilder(parts.get(0));
        for (int i = 0; i < values.length; i++) {
            if (values[i] == null) throw new SQLException("Missing parameter " + (i+1), "07002");
            sql.append(values[i]).append(parts.get(i+1));
        }
        return sql.toString();
    }

    void bind(String method, Object[] args) throws SQLException {
        if (args.length != 2) throw JdbcObject.unsupported();
        switch (method) {
            case "setNull": case "setObject": case "setString": case "setNString":
            case "setBoolean": case "setByte": case "setShort": case "setInt": case "setLong":
            case "setFloat": case "setDouble": case "setBigDecimal": case "setDate":
            case "setTimestamp": case "setBytes": break;
            default: throw JdbcObject.unsupported();
        }
        int index = (int) args[0];
        if (index < 1 || index > values.length) throw new SQLException("Invalid parameter index", "07009");
        values[index-1] = literal(method.equals("setNull") ? null : args[1]);
    }

    private static String literal(Object v) throws SQLException {
        if (v == null) return "NULL";
        if (v instanceof Boolean) return (boolean) v ? ".T." : ".F.";
        if (v instanceof Date) v = ((Date) v).toLocalDate();
        if (v instanceof LocalDate) return text(((LocalDate) v).format(DateTimeFormatter.BASIC_ISO_DATE));
        if (v instanceof Timestamp) v = ((Timestamp) v).toInstant();
        if (v instanceof OffsetDateTime) v = ((OffsetDateTime) v).toInstant();
        if (v instanceof Instant) v = LocalDateTime.ofInstant((Instant) v, ZoneOffset.UTC);
        if (v instanceof LocalDateTime)
            return text(((LocalDateTime) v).format(DateTimeFormatter.ofPattern("uuuu-MM-dd HH:mm:ss.SSS")));
        if (v instanceof String) return text((String) v);
        if (v instanceof byte[]) return bytes((byte[]) v);
        if (v instanceof BigDecimal || v instanceof BigInteger || v instanceof Integer ||
                v instanceof Long || v instanceof Short || v instanceof Byte || v instanceof Float || v instanceof Double) {
            try {
                BigDecimal n = new BigDecimal(v.toString());
                if (Math.abs((long) n.scale()) > Xwp.MAX) throw new NumberFormatException();
                return "(" + n.toPlainString() + ")";
            } catch (NumberFormatException invalid) {
                throw new SQLException("Invalid numeric parameter", "22003");
            }
        }
        throw JdbcObject.unsupported();
    }

    private static String text(String s) throws SQLException {
        if (!StandardCharsets.UTF_8.newEncoder().canEncode(s)) throw new SQLException("Invalid text", "22021");
        return bytes(s.getBytes(StandardCharsets.UTF_8));
    }

    private static String bytes(byte[] data) {
        if (data.length == 0) return "('')";
        StringBuilder out = new StringBuilder("(");
        boolean quoted = false;
        for (byte b : data) {
            int c = b & 255;
            if (c >= 32 && c <= 126 && c != '\'' && c != '"' && c != '\\') {
                if (!quoted) out.append(out.length() == 1 ? "'" : " + '");
                out.append((char) c);
                quoted = true;
            } else {
                if (quoted) out.append('\'');
                if (out.length() > 1) out.append(" + ");
                out.append("CHR(").append(c).append(')');
                quoted = false;
            }
        }
        if (quoted) out.append('\'');
        return out.append(')').toString();
    }
}
