// Copyright (c) 2026 Derald Grimwood
// Licensed under the GNU GPL v3; see LICENSING.md
package org.x64base.jdbc;

import java.math.BigDecimal;
import java.sql.*;
import java.time.OffsetDateTime;
import java.util.List;

final class Columns extends JdbcObject {
    private final List<Object> fields;
    final int count;

    Columns(Xwp.Message description) throws SQLException {
        fields = description.fields;
        count = Short.toUnsignedInt((short) fields.get(1));
        if (count == 0) throw Xwp.invalid();
        for (int i = 0; i < count; ++i) javaType(type(i));
    }

    // Local catalogs share the ROW_DESC layout without encoding a wire message.
    Columns(String labels, int... types) {
        String[] names = labels.split(" ");
        count = names.length;
        if (count != types.length) throw new IllegalArgumentException(labels);
        fields = new java.util.ArrayList<>();
        fields.add(0);
        fields.add((short) count);
        for (int i = 0; i < count; i++)
            java.util.Collections.addAll(fields, names[i], "", (byte) 0, 0, (short) 0,
                    (byte) ResultSetMetaData.columnNullableUnknown, types[i], JDBCType.valueOf(types[i]).getName());
    }

    int type(int i) { return (int) fields.get(2 + 8*i + 6); }

    int index(Object key) throws SQLException {
        if (key instanceof String) {
            for (int i = 0; i < count; ++i)
                if (((String) fields.get(2 + 8*i)).equalsIgnoreCase((String) key)) return i;
            throw new SQLException("Unknown column label", "S0022");
        }
        if (!(key instanceof Integer) || (int) key < 1 || (int) key > count)
            throw new SQLException("Invalid column index", "07009");
        return (int) key - 1;
    }

    private static Class<?> javaType(int type) throws SQLException {
        switch (type) {
            case Types.CHAR: case Types.VARCHAR: case Types.LONGVARCHAR: return String.class;
            case Types.LONGVARBINARY: return byte[].class;
            case Types.DECIMAL: return BigDecimal.class;
            case Types.BIGINT: return Long.class;
            case Types.SMALLINT: return Short.class;
            case Types.INTEGER: return Integer.class;
            case Types.DOUBLE: return Double.class;
            case Types.BOOLEAN: return Boolean.class;
            case Types.DATE: return java.time.LocalDate.class;
            case Types.TIMESTAMP_WITH_TIMEZONE: return OffsetDateTime.class;
            default: throw Xwp.invalid();
        }
    }

    @Override Object call(String method, Object[] args) throws SQLException {
        if (method.equals("getColumnCount")) return count;
        int i = index(args[0]);
        int offset = 2 + 8*i;
        int type = type(i);
        int length = (int) fields.get(offset+3);
        switch (method) {
            case "getColumnName": case "getColumnLabel": return fields.get(offset);
            case "getTableName": return fields.get(offset+1);
            case "getCatalogName": case "getSchemaName": return "";
            case "getPrecision": case "getColumnDisplaySize":
                if ((byte) fields.get(offset+2) == 'Y') return 19;
                if (length > 0) return length;
                switch (type) {
                    case Types.INTEGER: return 10;
                    case Types.DOUBLE: return 15;
                    case Types.BOOLEAN: return 1;
                    case Types.DATE: return 10;
                    case Types.TIMESTAMP_WITH_TIMEZONE: return 24;
                    default: return 0;
                }
            case "getScale": return Short.toUnsignedInt((short) fields.get(offset+4));
            case "isNullable": return (int) (byte) fields.get(offset+5);
            case "getColumnType": return type;
            case "getColumnTypeName": return fields.get(offset+7);
            case "getColumnClassName": return javaType(type).getName();
            case "isReadOnly": return true;
            case "isCurrency": return (byte) fields.get(offset+2) == 'Y';
            case "isSigned": return Number.class.isAssignableFrom(javaType(type));
            case "isSearchable": return type != Types.LONGVARBINARY;
            case "isCaseSensitive": return javaType(type) == String.class;
            case "isAutoIncrement": case "isWritable": case "isDefinitelyWritable": return false;
            default: throw unsupported();
        }
    }
}
