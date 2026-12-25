// Copyright (c) 2026 Derald Grimwood
// Licensed under the GNU GPL v3; see LICENSING.md
package org.x64base.jdbc;

import java.io.*;
import java.math.*;
import java.nio.charset.StandardCharsets;
import java.sql.*;
import java.time.*;
import java.time.format.DateTimeFormatter;

final class Values {
    private Values() {}

    static Object get(String method, Object[] args, Object value) throws SQLException {
        if (method.equals("getObject")) {
            if (args.length == 1) {
                if (value instanceof byte[]) return ((byte[]) value).clone();
                return value;
            }
            if (!(args[1] instanceof Class<?>)) throw JdbcObject.unsupported();
            Class<?> target = (Class<?>) args[1];
            if (value == null) return null;
            if (target == byte[].class) return bytes(value);
            if (target == Object.class) return value instanceof byte[] ? ((byte[]) value).clone() : value;
            if (target.isInstance(value)) return value;
            if (target == Integer.class) method = "getInt";
            else if (target == String.class || target == Long.class || target == BigDecimal.class ||
                    target == Byte.class || target == Boolean.class || target == Double.class ||
                    target == Short.class || target == Float.class || target == Timestamp.class || target == Date.class)
                method = "get" + target.getSimpleName();
            else throw JdbcObject.unsupported();
        } else if (args.length != 1) throw JdbcObject.unsupported();

        if (value == null) {
            switch (method) {
                case "getInt": return 0;
                case "getShort": return (short) 0;
                case "getByte": return (byte) 0;
                case "getLong": return 0L;
                case "getFloat": return 0f;
                case "getDouble": return 0d;
                case "getBoolean": return false;
                case "getDate": case "getTimestamp": case "getString": case "getNString":
                case "getBigDecimal": case "getBytes": case "getBinaryStream": case "getCharacterStream":
                case "getNCharacterStream": return null;
                default: throw JdbcObject.unsupported();
            }
        }
        try {
            switch (method) {
                case "getString": case "getNString": return text(value);
                case "getBytes": return bytes(value);
                case "getBinaryStream": return new ByteArrayInputStream(bytes(value));
                case "getCharacterStream": case "getNCharacterStream": return new StringReader(text(value));
                case "getBoolean":
                    if (value instanceof Boolean) return value;
                    if ("true".equalsIgnoreCase(text(value))) return true;
                    if ("false".equalsIgnoreCase(text(value))) return false;
                    return number(value).signum() != 0;
                case "getBigDecimal": return number(value);
                case "getByte": return integer(value).byteValueExact();
                case "getShort": return integer(value).shortValueExact();
                case "getInt": return integer(value).intValueExact();
                case "getLong": return integer(value).longValueExact();
                case "getDouble": return value instanceof Double ? value : number(value).doubleValue();
                case "getFloat": return number(value).floatValue();
                case "getDate":
                    if (value instanceof OffsetDateTime) return Date.valueOf(((OffsetDateTime) value).toLocalDate());
                    return Date.valueOf(text(value));
                case "getTimestamp":
                    if (value instanceof OffsetDateTime) return Timestamp.from(((OffsetDateTime) value).toInstant());
                    if (value instanceof LocalDate) return Timestamp.valueOf(((LocalDate) value).atStartOfDay());
                    return Timestamp.valueOf(text(value));
                default: throw JdbcObject.unsupported();
            }
        } catch (ArithmeticException overflow) {
            throw new SQLDataException("Numeric value out of range", "22003");
        } catch (IllegalArgumentException bad) {
            throw new SQLDataException("Cannot convert column value", "22018");
        }
    }

    private static final String HEX = "0123456789ABCDEF";
    private static final DateTimeFormatter SECONDS = DateTimeFormatter.ofPattern("uuuu-MM-dd HH:mm:ss");
    private static final DateTimeFormatter MILLIS = DateTimeFormatter.ofPattern("uuuu-MM-dd HH:mm:ss.SSS");

    private static String text(Object v) {
        if (v instanceof byte[]) {
            StringBuilder hex = new StringBuilder();
            for (byte b : (byte[]) v) hex.append(HEX.charAt((b & 255) >>> 4)).append(HEX.charAt(b & 15));
            return hex.toString();
        }
        if (v instanceof OffsetDateTime) {
            OffsetDateTime t = (OffsetDateTime) v;
            return t.format(t.getNano() == 0 ? SECONDS : MILLIS);
        }
        return v.toString();
    }

    private static byte[] bytes(Object v) {
        return v instanceof byte[] ? ((byte[]) v).clone() : text(v).getBytes(StandardCharsets.UTF_8);
    }

    private static BigDecimal number(Object v) {
        if (v instanceof Boolean) return (boolean) v ? BigDecimal.ONE : BigDecimal.ZERO;
        return new BigDecimal(text(v).trim());
    }

    private static BigDecimal integer(Object v) { return number(v).setScale(0, RoundingMode.DOWN); }
}
