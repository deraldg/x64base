// Copyright (c) 2026 Derald Grimwood
// Licensed under the GNU GPL v3; see LICENSING.md
package org.x64base.jdbc;

import java.math.*;
import java.nio.charset.StandardCharsets;
import java.sql.*;
import java.time.*;
import java.time.format.DateTimeFormatter;
import java.time.format.DateTimeFormatterBuilder;
import java.time.temporal.ChronoField;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/** XWP has no parameter message. Mirror ODBC-012's literal grammar. */
final class Parameters {
    private final List<String> parts = new ArrayList<>();
    private final String[] values;
    private final boolean dml;

    static boolean isDml(String sql) {
        return sql.matches("(?is)\\s*(INSERT|UPDATE|DELETE)\\b.*");
    }

    Parameters(String sql) {
        dml = isDml(sql);
        int start = 0;
        char quote = 0;
        for (int i = 0; i < sql.length(); i++) {
            char c = sql.charAt(i);
            if (quote != 0) {
                if (c == quote) quote = 0;
            } else if (c == '\'' || c == '"') quote = c;
            else if (c == '?') {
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
        boolean typed = method.equals("setObject") && args.length == 3;
        if (!typed && args.length != 2) throw JdbcObject.unsupported();
        switch (method) {
            case "setNull": case "setObject": case "setString": case "setNString":
            case "setBoolean": case "setByte": case "setShort": case "setInt": case "setLong":
            case "setFloat": case "setDouble": case "setBigDecimal": case "setDate":
            case "setTimestamp": case "setBytes": break;
            default: throw JdbcObject.unsupported();
        }
        int index = (int) args[0];
        if (index < 1 || index > values.length) throw new SQLException("Invalid parameter index", "07009");
        Object v = method.equals("setNull") ? null : args[1];
        if (v instanceof Date) v = ((Date) v).toLocalDate();
        if (v instanceof Timestamp) v = ((Timestamp) v).toInstant();
        if (v instanceof OffsetDateTime) v = ((OffsetDateTime) v).toInstant();
        if (v instanceof Instant) v = LocalDateTime.ofInstant((Instant) v, ZoneOffset.UTC);
        if (dml && v instanceof byte[]) {
            if (typed && !binaryType(args[2])) throw incompatible();
            // XWP has no bound binary message. SQLSEL accepts native BLOB hex literals.
            byte[] bytes = (byte[]) v;
            StringBuilder hex = new StringBuilder("X'");
            for (byte b : bytes) {
                hex.append(Character.forDigit((b & 255) >>> 4, 16));
                hex.append(Character.forDigit(b & 15, 16));
            }
            values[index-1] = hex.append("'").toString();
        } else values[index-1] = typed ? convert(v, args[2]) : literal(v);
    }

    private static boolean binaryType(Object type) {
        if (type instanceof JDBCType) type = ((JDBCType) type).getVendorTypeNumber();
        return type instanceof Integer && ((int) type == Types.BINARY ||
                (int) type == Types.VARBINARY || (int) type == Types.LONGVARBINARY);
    }

    private static final DateTimeFormatter TIMESTAMP = new DateTimeFormatterBuilder()
            .appendPattern("uuuu-MM-dd HH:mm:ss")
            .appendFraction(ChronoField.NANO_OF_SECOND, 0, 9, true)
            .toFormatter(java.util.Locale.ROOT);

    private static String timestamp(LocalDateTime t) throws SQLException {
        checkDate(t.toLocalDate());
        return t.toLocalTime().equals(LocalTime.MIDNIGHT) ? t.toLocalDate().toString() : TIMESTAMP.format(t);
    }

    private static void checkDate(LocalDate d) throws SQLException {
        if (d.getYear() < 1 || d.getYear() > 9999) throw new SQLException("Invalid calendar date", "22007");
    }

    private static boolean integral(Object v) {
        return v instanceof BigInteger || v instanceof Integer || v instanceof Long || v instanceof Short || v instanceof Byte;
    }

    private static String number(Object v) throws SQLException {
        if (v instanceof Boolean) return (boolean) v ? "1" : "0";
        if (v instanceof String) {
            String s = ((String) v).strip();
            if (!s.matches("[+-]?(?:[0-9]+(?:\\.[0-9]*)?|\\.[0-9]+)"))
                throw new SQLException("Value is not a number", "22018");
            return new BigDecimal(s).toPlainString();
        }
        if (!(integral(v) || v instanceof BigDecimal || v instanceof Float || v instanceof Double))
            throw incompatible();
        try {
            BigDecimal n = new BigDecimal(v.toString());
            if (Math.abs((long) n.scale()) > Xwp.MAX) throw new NumberFormatException();
            return n.toPlainString();
        } catch (NumberFormatException invalid) {
            throw new SQLException("Invalid numeric parameter", "22003");
        }
    }

    private static SQLException incompatible() {
        return new SQLException("Value incompatible with target SQL type", "07006");
    }

    // Three-argument setObject accepts both the legacy Types code and JDBC 4.2 SQLType.
    private static String convert(Object v, Object target) throws SQLException {
        if (v == null) return "NULL";
        if (target instanceof SQLType) target = ((SQLType) target).getVendorTypeNumber();
        if (!(target instanceof Integer)) throw incompatible();
        switch ((int) target) {
            case Types.BINARY: case Types.VARBINARY: case Types.LONGVARBINARY:
                if (!(v instanceof byte[])) throw incompatible();
                return bytes((byte[]) v);
            case Types.CHAR: case Types.VARCHAR: case Types.LONGVARCHAR:
            case Types.NCHAR: case Types.NVARCHAR: case Types.LONGNVARCHAR:
                if (v instanceof String) return text((String) v);
                if (v instanceof LocalDate) return text(timestamp(((LocalDate) v).atStartOfDay()));
                if (v instanceof LocalDateTime) return text(timestamp((LocalDateTime) v));
                return text(number(v));
            case Types.INTEGER: case Types.BIGINT: case Types.SMALLINT: case Types.TINYINT:
            case Types.FLOAT: case Types.REAL: case Types.DOUBLE: case Types.DECIMAL: case Types.NUMERIC:
                String n = number(v);
                return n.startsWith("-") ? "(" + n + ")" : n;
            case Types.DATE:
                if (v instanceof String) {
                    try { v = LocalDate.parse(((String) v).strip()); }
                    catch (DateTimeException bad) { throw new SQLException("Invalid calendar date", "22007"); }
                }
                if (v instanceof LocalDateTime) {
                    LocalDateTime t = (LocalDateTime) v;
                    if (!t.toLocalTime().equals(LocalTime.MIDNIGHT))
                        throw new SQLException("DATE cannot hold a time of day", "22008");
                    v = t.toLocalDate();
                }
                if (!(v instanceof LocalDate)) throw incompatible();
                return literal(v);
            case Types.TIMESTAMP: case Types.TIMESTAMP_WITH_TIMEZONE:
                if (v instanceof LocalDate) v = ((LocalDate) v).atStartOfDay();
                if (!(v instanceof LocalDateTime || v instanceof String)) throw incompatible();
                return literal(v);
            case Types.BOOLEAN: case Types.BIT:
                if (v instanceof Boolean) return literal(v);
                if (v instanceof byte[]) throw incompatible();
                if (integral(v) || v instanceof String) {
                    if ("1".equals(v.toString())) return ".T.";
                    if ("0".equals(v.toString())) return ".F.";
                }
                throw new SQLException("A bit parameter takes 0 or 1", "22018");
            default: throw new SQLFeatureNotSupportedException("Unsupported target SQL type", "HYC00");
        }
    }

    private static String literal(Object v) throws SQLException {
        if (v == null) return "NULL";
        if (v instanceof Boolean) return (boolean) v ? ".T." : ".F.";
        if (v instanceof LocalDate) {
            checkDate((LocalDate) v);
            return text(((LocalDate) v).format(DateTimeFormatter.BASIC_ISO_DATE));
        }
        if (v instanceof LocalDateTime) return text(timestamp((LocalDateTime) v));
        if (v instanceof String) return text((String) v);
        if (v instanceof byte[]) return bytes((byte[]) v);
        return "(" + number(v) + ")";
    }

    private static String text(String s) throws SQLException {
        if (s.indexOf('\0') >= 0 || !StandardCharsets.UTF_8.newEncoder().canEncode(s))
            throw new SQLException("Invalid text", "22021");
        // Keep even multiline memos in one literal, without a chain of CHR calls.
        return "('" + s.replace("\\", "\\\\").replace("'", "''") + "')";
    }

    private static String bytes(byte[] data) {
        // One char per unsigned byte. Binary values never undergo UTF-8 decoding.
        return binaryLiteral(new String(data, StandardCharsets.ISO_8859_1));
    }

    private static String binaryLiteral(String data) {
        if (data.isEmpty()) return "('')";
        StringBuilder out = new StringBuilder("(");
        boolean quoted = false;
        for (int i = 0; i < data.length();) {
            int c = data.codePointAt(i);
            i += Character.charCount(c);
            boolean printable = c >= 32 && c < 127;
            if (printable && c != '\'' && c != '"' && c != '\\') {
                if (!quoted) out.append(out.length() == 1 ? "'" : " + '");
                out.appendCodePoint(c);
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
