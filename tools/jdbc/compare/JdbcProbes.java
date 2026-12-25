// @dottalk.file v1
// subsystem: bindings
// layer: test
// owns: runs a list of read-only SQL probes over the JDBC driver and writes the raw answers as JSON
// project: project.x64base.jdbc
// lane: AIF-196
// owner: member.derald
// status: experimental
// invoked_by: tools/jdbc/compare/jdbc_compare.py
//
// JdbcProbes <port> <token file> <member> <list.tsv> <out.json>
// One probe per line, tab separated: id, database, kind, getAs, repeat, params
// (kind:value, separated by U+001F), sql (U+001E is a line break). The JSON has the shape
// tools/odbc_inspect/OdbcProbeRunner.ps1 writes, so one comparer reads both.
// It judges nothing. Only java.sql is used; the driver is found by its URL.
import java.io.*;
import java.math.BigDecimal;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.sql.*;
import java.util.*;

public class JdbcProbes {
    static final class Result {
        String rc = "SQL_SUCCESS", fetchRc;
        int rowCount;
        final List<String> columns = new ArrayList<>(), rows = new ArrayList<>(), counts = new ArrayList<>(), diags = new ArrayList<>();
    }

    static String json(String s) {
        if (s == null) return "null";
        StringBuilder b = new StringBuilder("\"");
        for (char c : s.toCharArray()) {
            if (c == '"' || c == '\\') b.append('\\').append(c);
            else if (c < 32) b.append(String.format("\\u%04x", (int) c));
            else b.append(c);
        }
        return b.append('"').toString();
    }

    static void note(Result r, String phase, SQLException e) {
        for (; e != null; e = e.getNextException())
            r.diags.add("{\"Phase\":" + json(phase) + ",\"State\":" + json(e.getSQLState()) + ",\"Message\":" + json(e.getMessage()) + "}");
    }

    static String cell(ResultSet r, int c, String as) throws SQLException, IOException {
        Object v;
        switch (as) {
            case "sbigint": v = r.getLong(c); break;
            case "bit": v = r.getBoolean(c) ? "1" : "0"; break;
            case "double": v = r.getDouble(c); break;
            case "date": v = r.getDate(c); break;
            case "timestamp": v = r.getTimestamp(c); break;
            case "memo-chunks": {
                // The text in 64-character pieces, against the whole (as the ODBC probe does).
                Reader in = r.getCharacterStream(c);
                if (in == null) return "NULL";
                StringBuilder all = new StringBuilder();
                char[] piece = new char[64];
                for (int n; (n = in.read(piece)) >= 0; ) all.append(piece, 0, n);
                return all.toString().equals(r.getString(c)) ? "memo chunks verified: " + all.length() : "memo chunks DIFFER";
            }
            case "blob-chunks": {
                InputStream in = r.getBinaryStream(c);
                if (in == null) return "NULL";
                ByteArrayOutputStream all = new ByteArrayOutputStream();
                byte[] piece = new byte[100];
                for (int n; (n = in.read(piece)) >= 0; ) all.write(piece, 0, n);
                return Arrays.equals(all.toByteArray(), r.getBytes(c)) ? "blob chunks verified: " + all.size() : "blob chunks DIFFER";
            }
            default: v = r.getString(c);
        }
        return v == null || r.wasNull() ? "NULL" : v.toString();
    }

    static void bind(PreparedStatement p, int i, String spec) throws SQLException {
        int k = spec.indexOf(':');
        String v = spec.substring(k + 1);
        switch (spec.substring(0, k)) {
            case "int": p.setInt(i, Integer.parseInt(v)); break;
            case "bigint": p.setLong(i, Long.parseLong(v)); break;
            case "decimal": p.setBigDecimal(i, new BigDecimal(v)); break;
            case "double": p.setDouble(i, Double.parseDouble(v)); break;
            case "date": p.setDate(i, java.sql.Date.valueOf(v)); break;
            case "bit": p.setBoolean(i, v.equals("1")); break;
            case "null": p.setNull(i, Types.VARCHAR); break;
            case "charint": p.setObject(i, v, Types.INTEGER); break;
            case "char": case "wchar": p.setString(i, v); break;
            default: throw new IllegalArgumentException("parameter kind: " + spec);
        }
    }

    static void columns(Result out, ResultSet r) throws SQLException {
        ResultSetMetaData m = r.getMetaData();
        for (int i = 1; i <= m.getColumnCount(); i++)
            out.columns.add(json(m.getColumnLabel(i) + " " + m.getColumnTypeName(i) + "(" + m.getPrecision(i)
                    + (m.getScale(i) > 0 ? "," + m.getScale(i) : "") + ")"
                    + (m.isNullable(i) == ResultSetMetaData.columnNullable ? " NULL" : "")));
    }

    static Result run(Connection c, String[] f) throws IOException {
        Result out = new Result();
        boolean prepared = f[2].equals("prepare") || f[2].equals("params");
        try (Statement s = prepared ? c.prepareStatement(f[6]) : c.createStatement()) {
            if (!f[5].isEmpty()) {
                int i = 1;
                for (String spec : f[5].split("\u001f")) bind((PreparedStatement) s, i++, spec);
            }
            for (int k = 1; k <= Integer.parseInt(f[4]); k++) {
                int n = 0;
                try (ResultSet r = prepared ? ((PreparedStatement) s).executeQuery() : s.executeQuery(f[6])) {
                    int width = r.getMetaData().getColumnCount();
                    if (k == 1) columns(out, r);
                    try {
                        while (r.next()) {
                            n++;
                            List<String> row = new ArrayList<>();
                            for (int i = 1; i <= width; i++) {
                                try { row.add(json(cell(r, i, f[3]))); }
                                catch (SQLException e) { note(out, "get", e); row.add(json("<SQL_ERROR>")); }
                            }
                            if (k == 1) out.rows.add("[" + String.join(",", row) + "]");
                        }
                    } catch (SQLException e) { note(out, "next", e); out.fetchRc = "SQL_ERROR"; }
                    if (k == 1) note(out, "warning", s.getWarnings());
                }
                if (k == 1) out.rowCount = n;
                out.counts.add(Integer.toString(n));
            }
        } catch (SQLException e) { note(out, "execute", e); out.rc = "SQL_ERROR"; }
        return out;
    }

    public static void main(String[] a) throws Exception {
        String token = Files.readString(Path.of(a[1])).trim();
        Map<String, Connection> open = new HashMap<>();
        List<String> all = new ArrayList<>();
        for (String line : Files.readAllLines(Path.of(a[3]))) {
            String[] f = line.split("\t", -1);
            if (f.length != 7) throw new IllegalArgumentException("probe line: " + line);
            f[6] = f[6].replace('\u001e', '\n');
            Connection c = open.get(f[1]);
            if (c == null || c.isClosed()) {
                c = DriverManager.getConnection("jdbc:x64base://127.0.0.1:" + a[0] + "/" + f[1], a[2], token);
                open.put(f[1], c);
            }
            Result r = run(c, f);
            all.add("{\"Id\":" + json(f[0]) + ",\"Rc\":" + json(r.rc) + ",\"FetchRc\":" + json(r.fetchRc) + ",\"RowCount\":" + r.rowCount
                    + ",\"Columns\":[" + String.join(",", r.columns) + "],\"Rows\":[" + String.join(",", r.rows)
                    + "],\"ExecutionRowCounts\":[" + String.join(",", r.counts) + "],\"Diags\":[" + String.join(",", r.diags) + "]}");
        }
        for (Connection c : open.values()) c.close();
        Files.write(Path.of(a[4]), ("{\"Results\":[" + String.join(",\n", all) + "]}").getBytes(StandardCharsets.UTF_8));
    }
}
