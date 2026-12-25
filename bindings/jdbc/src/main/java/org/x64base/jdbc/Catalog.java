// Copyright (c) 2026 Derald Grimwood
// Licensed under the GNU GPL v3; see LICENSING.md
package org.x64base.jdbc;

import java.sql.*;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.Comparator;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import static java.sql.DatabaseMetaData.*;
import static java.sql.Types.*;

/** Read-only JDBC metadata. XWP 7.7 uses the same cursor as SELECT. */
final class Catalog extends JdbcObject {
    private final XwpConnection connection;
    private final String user, product, version;
    private final int major, minor;

    Catalog(XwpConnection connection, String user, String product, String version) {
        this.connection = connection;
        this.user = user;
        this.product = product;
        this.version = version;
        // WELCOME uses a release label followed by the numeric version in parentheses.
        Matcher m = Pattern.compile("(\\d{1,9})\\.(\\d{1,9})").matcher(version);
        boolean found = m.find();
        major = found ? Integer.parseInt(m.group(1)) : 0;
        minor = found ? Integer.parseInt(m.group(2)) : 0;
    }

    private Rows local(String labels, int... types) {
        Rows rows = new Rows(new Query(connection, null), 0);
        rows.columns = new Columns(labels, types);
        return rows;
    }

    private boolean matchesScope(String catalog, String schema) throws SQLException {
        return (catalog == null || catalog.equalsIgnoreCase(connection.getCatalog()))
                && (schema == null || schema.isEmpty());
    }

    private ResultSet meta(int kind, Object[] args) throws SQLException {
        String catalog = (String) args[0], schema = (String) args[1], table = (String) args[2];
        String column = kind == 2 ? (String) args[3] : null;
        boolean exact = kind >= 3;
        if (exact && table == null) throw new SQLException("Missing table name", "HY009");
        boolean matches = matchesScope(catalog, !exact && schema != null && schema.matches("%+") ? null : schema)
                && !"".equals(table) && !"".equals(column);
        if (kind == 1 && args[3] != null)
            matches &= Arrays.stream((String[]) args[3]).anyMatch("TABLE"::equalsIgnoreCase);
        // Ask for the correct descriptor even on a miss. Empty wire patterns mean all.
        Rows rows = connection.request(new Query(connection, null), 'M', (byte) kind,
                !matches ? "/" : table == null ? "" : table, column == null ? "" : column);
        if (!matches) rows.filter = row -> false;
        else if (exact) {
            // The server treats '_' and '%' as wildcards even for JDBC exact-name calls.
            int name = rows.columns.index(kind == 7 ? "FKTABLE_NAME" : "TABLE_NAME");
            int nonUnique = kind == 4 && (boolean) args[3] ? rows.columns.index("NON_UNIQUE") : -1;
            rows.filter = row -> table.equalsIgnoreCase((String) row[name])
                    && (nonUnique < 0 || Boolean.FALSE.equals(row[nonUnique]));
        }
        return rows.as(ResultSet.class);
    }

    private ResultSet exportedKeys(Object[] args) throws SQLException {
        String parent = (String) args[2];
        boolean cross = args.length == 6;
        String child = cross ? (String) args[5] : null;
        if (parent == null || cross && child == null) throw new SQLException("Missing table name", "HY009");
        boolean matches = matchesScope((String) args[0], (String) args[1])
                && (!cross || matchesScope((String) args[3], (String) args[4]));

        // Kind 7 patterns apply to the child. Read all relations and retain only exact matches.
        Rows source = connection.request(new Query(connection, null), 'M', (byte) 7, "", "");
        Rows result = new Rows(new Query(connection, null), 0);
        result.columns = source.columns;
        ArrayList<Object[]> keys = new ArrayList<>();
        try (ResultSet r = source.as(ResultSet.class)) {
            while (matches && r.next()) {
                if (!parent.equalsIgnoreCase(r.getString("PKTABLE_NAME"))
                        || cross && !child.equalsIgnoreCase(r.getString("FKTABLE_NAME"))) continue;
                Object[] key = new Object[result.columns.count];
                for (int i = 0; i < key.length; i++) key[i] = r.getObject(i + 1);
                keys.add(key);
            }
        }
        Columns columns = result.columns;
        int cat = columns.index("FKTABLE_CAT"), schema = columns.index("FKTABLE_SCHEM");
        int name = columns.index("FKTABLE_NAME"), seq = columns.index("KEY_SEQ");
        Comparator<String> order = Comparator.nullsFirst(Comparator.naturalOrder());
        keys.sort(Comparator.comparing((Object[] k) -> (String) k[cat], order)
                .thenComparing(k -> (String) k[schema], order)
                .thenComparing(k -> (String) k[name], order)
                .thenComparingInt(k -> ((Number) k[seq]).intValue()));
        keys.forEach(result::add);
        return result.as(ResultSet.class);
    }

    // XWP 10.1 names and codes, ODBC SQLGetTypeInfoW limits. Kind 5 is reserved.
    private ResultSet types() {
        Rows r = local("TYPE_NAME DATA_TYPE PRECISION LITERAL_PREFIX LITERAL_SUFFIX CREATE_PARAMS "
                + "NULLABLE CASE_SENSITIVE SEARCHABLE UNSIGNED_ATTRIBUTE FIXED_PREC_SCALE AUTO_INCREMENT "
                + "LOCAL_TYPE_NAME MINIMUM_SCALE MAXIMUM_SCALE SQL_DATA_TYPE SQL_DATETIME_SUB NUM_PREC_RADIX",
                VARCHAR, INTEGER, INTEGER, VARCHAR, VARCHAR, VARCHAR, SMALLINT, BOOLEAN, SMALLINT,
                BOOLEAN, BOOLEAN, BOOLEAN, VARCHAR, SMALLINT, SMALLINT, INTEGER, INTEGER, INTEGER);
        type(r, BIGINT, 18, null, 0, 0);
        type(r, LONGVARBINARY, Integer.MAX_VALUE, "BLOB", -1, -1);
        type(r, LONGVARBINARY, Integer.MAX_VALUE, "GENERAL", -1, -1);
        type(r, LONGVARCHAR, Integer.MAX_VALUE, "MEMO", -1, -1);
        type(r, CHAR, 254, null, -1, -1);
        type(r, DECIMAL, 20, null, 0, 18);
        type(r, DECIMAL, 19, "CURRENCY", 4, 4);
        type(r, INTEGER, 10, null, 0, 0);
        type(r, DOUBLE, 15, null, -1, -1);
        type(r, VARCHAR, 254, null, -1, -1);
        type(r, BOOLEAN, 1, "LOGICAL", -1, -1);
        type(r, DATE, 10, null, -1, -1);
        type(r, TIMESTAMP_WITH_TIMEZONE, 23, "TIMESTAMP", 3, 3);
        return r.as(ResultSet.class);
    }

    private static void type(Rows rows, int code, int precision, String local, int min, int max) {
        String name = JDBCType.valueOf(code).getName().replace('_', ' ');
        boolean numeric = code == BIGINT || code == INTEGER || code == DOUBLE || code == DECIMAL;
        boolean fixed = "CURRENCY".equals(local);
        // DBeaver caches by TYPE_NAME. Native variants must not shadow the base type.
        if (fixed || "GENERAL".equals(local)) name = local;
        boolean chars = code == CHAR || code == VARCHAR;
        String quote = chars || code == LONGVARCHAR ? "'" : null;
        int search = chars ? typeSearchable : code == LONGVARBINARY || code == LONGVARCHAR
                ? typePredNone : typePredBasic;
        rows.add(name, code, precision, quote, quote, chars ? "length" :
                        code == DECIMAL && !fixed ? "precision,scale" : null,
                (short) typeNullable, quote != null, (short) search, numeric ? false : null, fixed, false,
                local == null ? name : local, min < 0 ? null : (short) min, max < 0 ? null : (short) max,
                null, null, numeric ? 10 : null);
    }

    @Override Object call(String method, Object[] args) throws SQLException {
        // Neither driver version accessor declares SQLException.
        if (method.equals("getDriverMajorVersion")) return 0;
        if (method.equals("getDriverMinorVersion")) return 1;
        connection.checkOpen();
        switch (method) {
            case "getConnection": return connection;
            case "getURL": return connection.url();
            case "getUserName": return user;
            case "getDatabaseProductName": return product;
            case "getDatabaseProductVersion": return version;
            case "getDatabaseMajorVersion": return major;
            case "getDatabaseMinorVersion": return minor;
            case "getDriverName": return "x64base-jdbc";
            case "getDriverVersion": return "0.1.0";
            case "getJDBCMajorVersion": return 4;
            case "getJDBCMinorVersion": return 2;
            case "getSQLStateType": return sqlStateSQL;
            case "getIdentifierQuoteString": return " ";
            case "getSearchStringEscape": case "getExtraNameCharacters": case "getSQLKeywords":
            case "getCatalogSeparator": case "getCatalogTerm": case "getProcedureTerm": case "getSchemaTerm":
            case "getNumericFunctions": case "getStringFunctions": case "getSystemFunctions":
            case "getTimeDateFunctions": return "";
            case "getTables": return meta(1, args);
            case "getColumns": return meta(2, args);
            case "getPrimaryKeys": return meta(3, args);
            case "getIndexInfo": return meta(4, args);
            case "getImportedKeys": return meta(7, args);
            case "getExportedKeys": case "getCrossReference": return exportedKeys(args);
            case "getProcedures":
                return local("PROCEDURE_CAT PROCEDURE_SCHEM PROCEDURE_NAME RESERVED1 RESERVED2 RESERVED3 "
                        + "REMARKS PROCEDURE_TYPE SPECIFIC_NAME",
                        VARCHAR, VARCHAR, VARCHAR, VARCHAR, VARCHAR, VARCHAR, VARCHAR, SMALLINT, VARCHAR)
                        .as(ResultSet.class);
            case "getProcedureColumns":
                return local("PROCEDURE_CAT PROCEDURE_SCHEM PROCEDURE_NAME COLUMN_NAME COLUMN_TYPE DATA_TYPE "
                        + "TYPE_NAME PRECISION LENGTH SCALE RADIX NULLABLE REMARKS COLUMN_DEF SQL_DATA_TYPE "
                        + "SQL_DATETIME_SUB CHAR_OCTET_LENGTH ORDINAL_POSITION IS_NULLABLE SPECIFIC_NAME",
                        VARCHAR, VARCHAR, VARCHAR, VARCHAR, SMALLINT, INTEGER, VARCHAR, INTEGER, INTEGER,
                        SMALLINT, SMALLINT, SMALLINT, VARCHAR, VARCHAR, INTEGER, INTEGER, INTEGER, INTEGER,
                        VARCHAR, VARCHAR).as(ResultSet.class);
            case "getFunctions":
                return local("FUNCTION_CAT FUNCTION_SCHEM FUNCTION_NAME REMARKS FUNCTION_TYPE SPECIFIC_NAME",
                        VARCHAR, VARCHAR, VARCHAR, VARCHAR, SMALLINT, VARCHAR).as(ResultSet.class);
            case "getFunctionColumns":
                return local("FUNCTION_CAT FUNCTION_SCHEM FUNCTION_NAME COLUMN_NAME COLUMN_TYPE DATA_TYPE "
                        + "TYPE_NAME PRECISION LENGTH SCALE RADIX NULLABLE REMARKS CHAR_OCTET_LENGTH "
                        + "ORDINAL_POSITION IS_NULLABLE SPECIFIC_NAME",
                        VARCHAR, VARCHAR, VARCHAR, VARCHAR, SMALLINT, INTEGER, VARCHAR, INTEGER, INTEGER,
                        SMALLINT, SMALLINT, SMALLINT, VARCHAR, INTEGER, INTEGER, VARCHAR, VARCHAR).as(ResultSet.class);
            case "getClientInfoProperties":
                return local("NAME MAX_LEN DEFAULT_VALUE DESCRIPTION", VARCHAR, INTEGER, VARCHAR, VARCHAR)
                        .as(ResultSet.class);
            case "getTypeInfo": return types();
            case "getCatalogs":
                Rows catalogs = local("TABLE_CAT", VARCHAR);
                catalogs.add(connection.getCatalog());
                return catalogs.as(ResultSet.class);
            case "getSchemas": return local("TABLE_SCHEM TABLE_CATALOG", VARCHAR, VARCHAR).as(ResultSet.class);
            case "getTableTypes":
                Rows tables = local("TABLE_TYPE", VARCHAR);
                tables.add("TABLE");
                return tables.as(ResultSet.class);
            case "getDefaultTransactionIsolation": return connection.getTransactionIsolation();
            case "getResultSetHoldability": return connection.getHoldability();
            case "supportsResultSetType": return (int) args[0] == ResultSet.TYPE_FORWARD_ONLY;
            case "supportsResultSetConcurrency":
                return (int) args[0] == ResultSet.TYPE_FORWARD_ONLY && (int) args[1] == ResultSet.CONCUR_READ_ONLY;
            case "supportsResultSetHoldability": return (int) args[0] == connection.getHoldability();
            case "getRowIdLifetime": return RowIdLifetime.ROWID_UNSUPPORTED;
            case "getMaxLogicalLobSize": return 0L;
            case "getMaxTableNameLength": case "getMaxColumnNameLength": return 128;
            case "isReadOnly": return connection.isReadOnly();
            case "supportsTransactions": case "supportsDataManipulationTransactionsOnly":
            case "supportsOpenCursorsAcrossCommit": return connection.supportsTransactions();
            case "supportsTransactionIsolationLevel":
                return connection.supportsTransactions() && (int) args[0] == Connection.TRANSACTION_READ_COMMITTED;
            case "supportsGetGeneratedKeys": return connection.supportsKeys();
            case "allTablesAreSelectable": case "storesMixedCaseIdentifiers":
            case "supportsColumnAliasing": case "supportsTableCorrelationNames": case "supportsGroupBy":
            case "supportsGroupByBeyondSelect": case "nullsAreSortedLow":
            case "supportsOuterJoins": case "supportsFullOuterJoins": case "supportsLimitedOuterJoins":
            case "supportsSubqueriesInExists":
            case "supportsSubqueriesInComparisons": case "supportsCorrelatedSubqueries":
            case "supportsOrderByUnrelated": case "supportsSubqueriesInIns": case "supportsLikeEscapeClause":
            case "nullPlusNonNullIsNull": case "doesMaxRowSizeIncludeBlobs": return true;
            case "allProceduresAreCallable": case "isCatalogAtStart": case "usesLocalFiles":
            case "usesLocalFilePerTable": case "storesUpperCaseIdentifiers": case "storesLowerCaseIdentifiers":
            case "storesUpperCaseQuotedIdentifiers": case "storesLowerCaseQuotedIdentifiers":
            case "storesMixedCaseQuotedIdentifiers": case "generatedKeyAlwaysReturned":
            case "dataDefinitionCausesTransactionCommit": case "dataDefinitionIgnoredInTransactions":
            case "autoCommitFailureClosesAllResultSets": case "locatorsUpdateCopy": return false;
            default:
                if (method.startsWith("supports") || method.endsWith("AreVisible")
                        || method.endsWith("AreDetected") || method.startsWith("nullsAreSorted")) return false;
                if (method.startsWith("getMax")) return 0;
                throw unsupported();
        }
    }
}
