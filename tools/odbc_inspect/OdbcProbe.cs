// @dottalk.file v1
// subsystem: bindings
// layer: test
// owns: ODBC inspection harness raw Driver Manager client
// project: project.x64base.odbc
// lane: AIF-177
// owner: member.derald
// status: experimental
//
// Raw ODBC 3 client over odbc32.dll (the Windows Driver Manager; on Linux unixODBC's libodbc.so.2, AIF-203 L4). It calls the
// API directly so a probe observes the driver, not a client library's
// workarounds. Every call records its return code and every diagnostic record.
// Compiled at run time by OdbcProbeRunner.ps1 (Add-Type); no build step.
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;

public sealed class ProbeDiag { public string Phase; public string State; public string Message; }

public sealed class ProbeResult {
    public string Rc = "";
    public List<string> Calls = new List<string>();
    public List<ProbeDiag> Diags = new List<ProbeDiag>();
    public List<string> Columns = new List<string>();
    public List<List<string>> Rows = new List<List<string>>();
    public int RowCount = -1;
    public List<int> ExecutionRowCounts = new List<int>();
    public string Note = "";
    public string FetchRc = "";
    // dml kind (WM-7): rows the CheckSql read back on a fresh connection, and
    // whether the scratch table's files changed ("changed" / "unchanged").
    public int CheckRowCount = -1;
    public string TableBytes = "";
    // WM-8b: a dml probe's IndexCheck results, read from the CNX after the write.
    public string IndexOrder = "";
    // WM-9: a crash probe's child exit code (86 = died at the crash point).
    public int ChildExit = -1;
    // WM-10: a dml probe's memo-object census (dtx_objects.py compare of the
    // first table's .dtx before and after): "PASS", "FAIL", or "" (not asked).
    public string Cow = "";
}

public static class OdbcProbe {
    const string DM = "odbc32.dll";
    // AIF-203 L4: on Linux and macOS the same [DllImport(DM)] declarations bind
    // to unixODBC's libodbc.so.2 (iODBC's libiodbc.2.dylib on macOS, L6). Its
    // SQLWCHAR is 2 bytes like Windows', so CharSet.Unicode marshalling is the
    // same UTF-16 on every platform.
    static OdbcProbe() {
        if (OperatingSystem.IsWindows()) return;
        System.Runtime.InteropServices.NativeLibrary.SetDllImportResolver(typeof(OdbcProbe).Assembly, (name, asm, path) => {
            if (name != DM) return IntPtr.Zero;
            string[] candidates = OperatingSystem.IsMacOS()
                ? new[] { "libiodbc.2.dylib", "libodbc.2.dylib" }
                : new[] { "libodbc.so.2", "libodbc.so" };
            foreach (var c in candidates)
                if (System.Runtime.InteropServices.NativeLibrary.TryLoad(c, asm, path, out var h)) return h;
            return IntPtr.Zero;
        });
    }
    [DllImport(DM)] static extern short SQLAllocHandle(short t, IntPtr inH, out IntPtr outH);
    [DllImport(DM)] static extern short SQLFreeHandle(short t, IntPtr h);
    [DllImport(DM)] static extern short SQLSetEnvAttr(IntPtr env, int attr, IntPtr val, int len);
    [DllImport(DM, CharSet = CharSet.Unicode)] static extern short SQLDriverConnectW(IntPtr dbc, IntPtr win, string inStr, short inLen, StringBuilder outStr, short cap, out short outLen, ushort completion);
    [DllImport(DM)] static extern short SQLDisconnect(IntPtr dbc);
    [DllImport(DM, CharSet = CharSet.Unicode)] static extern short SQLExecDirectW(IntPtr st, string sql, int len);
    [DllImport(DM, CharSet = CharSet.Unicode)] static extern short SQLPrepareW(IntPtr st, string sql, int len);
    [DllImport(DM)] static extern short SQLExecute(IntPtr st);
    [DllImport(DM)] static extern short SQLParamData(IntPtr st, out IntPtr token);
    [DllImport(DM)] static extern short SQLPutData(IntPtr st, IntPtr data, long len);
    // WM-10b: data-at-execution values by the token bound as the parameter's
    // value pointer: the bytes, and the piece size SQLPutData sends them in.
    static readonly Dictionary<long, Tuple<byte[], int>> Dae = new Dictionary<long, Tuple<byte[], int>>();
    [DllImport(DM)] static extern short SQLNumResultCols(IntPtr st, out short n);
    [DllImport(DM, CharSet = CharSet.Unicode)] static extern short SQLDescribeColW(IntPtr st, ushort col, StringBuilder name, short cap, out short nameLen, out short type, out ulong size, out short scale, out short nullable);
    [DllImport(DM)] static extern short SQLFetch(IntPtr st);
    [DllImport(DM)] static extern short SQLGetData(IntPtr st, ushort col, short ctype, byte[] buf, long cap, out long ind);
    [DllImport(DM)] static extern short SQLCloseCursor(IntPtr st);
    [DllImport(DM)] static extern short SQLSetConnectAttrW(IntPtr dbc, int attr, IntPtr val, int len);
    [DllImport(DM)] static extern short SQLGetConnectAttrW(IntPtr dbc, int attr, out long val, int cap, out int len);
    [DllImport(DM)] static extern short SQLGetFunctions(IntPtr dbc, ushort fn, out ushort supported);
    [DllImport(DM, CharSet = CharSet.Unicode)] static extern short SQLGetInfoW(IntPtr dbc, ushort info, StringBuilder buf, short cap, out short len);
    [DllImport(DM, CharSet = CharSet.Unicode)] static extern short SQLTablesW(IntPtr st, string c, short cl, string s, short sl, string t, short tl, string ty, short tyl);
    [DllImport(DM, CharSet = CharSet.Unicode)] static extern short SQLColumnsW(IntPtr st, string c, short cl, string s, short sl, string t, short tl, string col, short coll);
    [DllImport(DM, CharSet = CharSet.Unicode)] static extern short SQLColAttributeW(IntPtr st, ushort col, ushort field, IntPtr text, short cap, out short len, out long num);
    [DllImport(DM)] static extern short SQLBindParameter(IntPtr st, ushort num, short io, short ctype, short sqltype, ulong size, short digits, IntPtr value, long buflen, IntPtr ind);
    [DllImport(DM)] static extern short SQLNumParams(IntPtr st, out short n);
    [DllImport(DM)] static extern short SQLRowCount(IntPtr st, out long n);
    [DllImport(DM)] static extern short SQLEndTran(short type, IntPtr h, short completion);
    [DllImport(DM, EntryPoint = "SQLGetInfoW")] static extern short SQLGetInfoRaw(IntPtr dbc, ushort info, byte[] buf, short cap, out short len);
    [DllImport(DM, CharSet = CharSet.Unicode)] static extern short SQLPrimaryKeysW(IntPtr st, string c, short cl, string s, short sl, string t, short tl);
    // WM-11: what Access asks before it lets a linked table be edited.
    [DllImport(DM, CharSet = CharSet.Unicode)] static extern short SQLSpecialColumnsW(IntPtr st, ushort kind, string c, short cl, string s, short sl, string t, short tl, ushort scope, ushort nullable);
    [DllImport(DM, CharSet = CharSet.Unicode)] static extern short SQLStatisticsW(IntPtr st, string c, short cl, string s, short sl, string t, short tl, ushort unique, ushort reserved);
    [DllImport(DM)] static extern short SQLGetTypeInfoW(IntPtr st, short type);
    [DllImport(DM)] static extern short SQLFetchScroll(IntPtr st, short orientation, long offset);
    [DllImport(DM, CharSet = CharSet.Unicode)] static extern short SQLForeignKeysW(IntPtr st, string pc, short pcl, string ps, short psl, string pt, short ptl, string fc, short fcl, string fs, short fsl, string ft, short ftl);
    [DllImport(DM, CharSet = CharSet.Unicode)] static extern short SQLProceduresW(IntPtr st, string c, short cl, string s, short sl, string p, short pl);
    [DllImport(DM, CharSet = CharSet.Unicode)] static extern short SQLProcedureColumnsW(IntPtr st, string c, short cl, string s, short sl, string p, short pl, string col, short coll);
    [DllImport(DM)] static extern short SQLSetStmtAttrW(IntPtr st, int attr, IntPtr val, int len);
    [DllImport(DM)] static extern short SQLGetStmtAttrW(IntPtr st, int attr, out long val, int cap, out int len);
    [DllImport(DM, CharSet = CharSet.Unicode)] static extern short SQLGetDiagRecW(short t, IntPtr h, short rec, StringBuilder state, out int native, StringBuilder msg, short cap, out short len);

    const short ENV = 1, DBC = 2, STMT = 3;
    public static int MaxKeptRows = 20;   // the JDBC comparison keeps every row (OdbcProbeRunner.ps1 -KeepRows)
    static IntPtr env = IntPtr.Zero, dbc = IntPtr.Zero;

    public static string RcName(short rc) {
        switch (rc) {
            case 0: return "SQL_SUCCESS"; case 1: return "SQL_SUCCESS_WITH_INFO"; case -1: return "SQL_ERROR";
            case 100: return "SQL_NO_DATA"; case 99: return "SQL_NEED_DATA"; case -2: return "SQL_INVALID_HANDLE"; case 2: return "SQL_STILL_EXECUTING";
            default: return "rc=" + rc;
        }
    }
    static string TypeName(short t) {
        switch (t) {
            case 1: return "CHAR"; case 12: return "VARCHAR"; case -9: return "WVARCHAR"; case -8: return "WCHAR";
            case -1: return "LONGVARCHAR"; case -10: return "WLONGVARCHAR"; case 3: return "DECIMAL"; case 2: return "NUMERIC";
            case 4: return "INTEGER"; case 5: return "SMALLINT"; case -5: return "BIGINT"; case 6: return "FLOAT";
            case 7: return "REAL"; case 8: return "DOUBLE"; case 91: return "DATE"; case 92: return "TIME";
            case 93: return "TIMESTAMP"; case -7: return "BIT"; case -2: return "BINARY"; case -4: return "LONGVARBINARY";
            default: return "sqltype" + t;
        }
    }
    static short Note(ProbeResult r, string phase, short rc, short htype, IntPtr h) {
        r.Calls.Add(phase + " -> " + RcName(rc));
        if (rc == 0 || rc == 100 || h == IntPtr.Zero) return rc;
        for (short rec = 1; rec <= 20; rec++) {
            var st = new StringBuilder(6); var msg = new StringBuilder(1024); int nat; short len;
            short d = SQLGetDiagRecW(htype, h, rec, st, out nat, msg, 1024, out len);
            if (d != 0 && d != 1) break;
            r.Diags.Add(new ProbeDiag { Phase = phase, State = st.ToString(), Message = msg.ToString().Trim() });
        }
        return rc;
    }

    // ---- connection -------------------------------------------------------
    public static ProbeResult Connect(string cs) {
        var r = new ProbeResult();
        Disconnect();
        Note(r, "SQLAllocHandle(ENV)", SQLAllocHandle(ENV, IntPtr.Zero, out env), ENV, IntPtr.Zero);
        Note(r, "SQLSetEnvAttr(ODBC3)", SQLSetEnvAttr(env, 200, new IntPtr(3), 0), ENV, env);
        Note(r, "SQLAllocHandle(DBC)", SQLAllocHandle(DBC, env, out dbc), ENV, env);
        var o = new StringBuilder(2048); short ol;
        short rc = Note(r, "SQLDriverConnectW", SQLDriverConnectW(dbc, IntPtr.Zero, cs, -3, o, 2048, out ol, 0), DBC, dbc); r.Rc = RcName(rc);
        if (rc == 0 || rc == 1) r.Rows.Add(new List<string> { o.ToString() });
        else { SQLFreeHandle(DBC, dbc); dbc = IntPtr.Zero; SQLFreeHandle(ENV, env); env = IntPtr.Zero; }
        r.RowCount = r.Rows.Count;
        return r;
    }
    public static bool Connected { get { return dbc != IntPtr.Zero; } }
    public static void Disconnect() {
        if (dbc != IntPtr.Zero) {
            // A probe may leave a transaction open on purpose (25000): roll it back.
            if (SQLDisconnect(dbc) == -1) { SQLEndTran(DBC, dbc, 1 /*ROLLBACK*/); SQLDisconnect(dbc); }
            SQLFreeHandle(DBC, dbc); dbc = IntPtr.Zero;
        }
        if (env != IntPtr.Zero) { SQLFreeHandle(ENV, env); env = IntPtr.Zero; }
    }

    // ---- metadata about the driver ---------------------------------------
    public static ProbeResult Info(ushort[] ids, string[] names) {
        var r = new ProbeResult(); r.Columns.Add("info"); r.Columns.Add("value");
        for (int i = 0; i < ids.Length; i++) {
            var b = new StringBuilder(512); short l;
            short rc = Note(r, "SQLGetInfoW(" + names[i] + ")", SQLGetInfoW(dbc, ids[i], b, 1024, out l), DBC, dbc); r.Rc = RcName(rc);   // last id is the one the probe judges
            r.Rows.Add(new List<string> { names[i], (rc == 0 || rc == 1) ? b.ToString() : RcName(rc) });
        }
        r.RowCount = r.Rows.Count;
        return r;
    }
    // ODBC-013: ask for every info id in the list with a generous byte buffer
    // (large enough for any string answer and for SQLUSMALLINT / SQLUINTEGER).
    // Rc is the worst return code seen; a row per id records what came back.
    public static ProbeResult InfoSweep(ushort[] ids) {
        var r = new ProbeResult(); r.Columns.Add("info"); r.Columns.Add("rc");
        short worst = 0;
        foreach (var id in ids) {
            var b = new StringBuilder(512); short l;
            short rc = Note(r, "SQLGetInfoW(" + id + ")", SQLGetInfoW(dbc, id, b, 1024, out l), DBC, dbc);
            if (rc < 0 || (worst >= 0 && rc > worst)) worst = rc;
            r.Rows.Add(new List<string> { id.ToString(), RcName(rc) });
        }
        r.Rc = RcName(worst); r.RowCount = r.Rows.Count;
        return r;
    }
    public static ProbeResult TypeInfo(short type) {
        var r = new ProbeResult();
        IntPtr st; SQLAllocHandle(STMT, dbc, out st);
        try {
            short rc = Note(r, "SQLGetTypeInfoW(" + type + ")", SQLGetTypeInfoW(st, type), STMT, st); r.Rc = RcName(rc);
            if (rc == 0 || rc == 1) r.RowCount = Fetch(r, st, "wchar", true);
        } finally { SQLFreeHandle(STMT, st); }
        return r;
    }
    // Set one statement attribute, read it back, then (if sql is given) execute
    // on the same statement and count the rows, so MAX_ROWS is seen to bite.
    public static ProbeResult StmtAttr(int attr, long value, string sql) {
        var r = new ProbeResult(); r.Columns.Add("readback");
        IntPtr st; SQLAllocHandle(STMT, dbc, out st);
        try {
            short rc = Note(r, "SQLSetStmtAttrW(" + attr + "," + value + ")", SQLSetStmtAttrW(st, attr, new IntPtr(value), 0), STMT, st);
            r.Rc = RcName(rc);
            long back; int bl;
            short g = Note(r, "SQLGetStmtAttrW(" + attr + ")", SQLGetStmtAttrW(st, attr, out back, 8, out bl), STMT, st);
            r.Rows.Add(new List<string> { (g == 0 || g == 1) ? back.ToString() : RcName(g) });
            if (!string.IsNullOrEmpty(sql) && rc >= 0) {
                short e = Note(r, "SQLExecDirectW", SQLExecDirectW(st, sql, -3), STMT, st);
                if (e == 0 || e == 1) { r.Rows.Clear(); r.RowCount = Fetch(r, st, "wchar", true); return r; }
                r.Rc = RcName(e);
            }
        } finally { SQLFreeHandle(STMT, st); }
        r.RowCount = r.Rows.Count;
        return r;
    }
    public static ProbeResult Functions(ushort[] ids, string[] names) {
        var r = new ProbeResult(); r.Columns.Add("function"); r.Columns.Add("supported");
        for (int i = 0; i < ids.Length; i++) {
            ushort s;
            short rc = Note(r, "SQLGetFunctions(" + names[i] + ")", SQLGetFunctions(dbc, ids[i], out s), DBC, dbc); if (i == 0 || rc < 0) r.Rc = RcName(rc);
            r.Rows.Add(new List<string> { names[i], (rc == 0 || rc == 1) ? (s != 0 ? "TRUE" : "FALSE") : RcName(rc) });
        }
        r.RowCount = r.Rows.Count;
        return r;
    }
    public static ProbeResult SetAttr(int attr, long value) {
        var r = new ProbeResult(); r.Columns.Add("readback");
        r.Rc = RcName(Note(r, "SQLSetConnectAttrW(" + attr + "," + value + ")", SQLSetConnectAttrW(dbc, attr, new IntPtr(value), 0), DBC, dbc));
        long v; int len;
        short g = Note(r, "SQLGetConnectAttrW(" + attr + ")", SQLGetConnectAttrW(dbc, attr, out v, 8, out len), DBC, dbc);
        r.Rows.Add(new List<string> { (g == 0 || g == 1) ? ((uint)v).ToString() : RcName(g) });
        r.RowCount = 1;
        return r;
    }

    // ---- statements --------------------------------------------------------
    // getAs: wchar (default) | date | bit | sbigint | double
    public static ProbeResult Exec(string sql, string getAs) { return Run(sql, false, 1, getAs); }
    public static ProbeResult Prepared(string sql, int repeat, string getAs) { return Run(sql, true, repeat, getAs); }

    static ProbeResult Run(string sql, bool prepare, int repeat, string getAs) {
        var r = new ProbeResult();
        IntPtr st; SQLAllocHandle(STMT, dbc, out st);
        try {
            if (prepare) {
                short p = Note(r, "SQLPrepareW", SQLPrepareW(st, sql, -3), STMT, st);
                r.Rc = RcName(p); if (p != 0 && p != 1) return r;
            }
            for (int i = 1; i <= repeat; i++) {
                short rc = prepare ? Note(r, "SQLExecute#" + i, SQLExecute(st), STMT, st)
                                   : Note(r, "SQLExecDirectW", SQLExecDirectW(st, sql, -3), STMT, st);
                if (i == 1 || rc < 0) r.Rc = RcName(rc);
                if (rc != 0 && rc != 1) return r;
                bool keep = (i == 1);
                int n = Fetch(r, st, getAs, keep);
                r.ExecutionRowCounts.Add(n);
                if (keep) r.RowCount = n;
                SQLCloseCursor(st);
            }
        } finally { SQLFreeHandle(STMT, st); }
        return r;
    }
    public static ProbeResult Tables(string pattern) {
        var r = new ProbeResult();
        IntPtr st; SQLAllocHandle(STMT, dbc, out st);
        try {
            short rc = Note(r, "SQLTablesW(" + pattern + ")", SQLTablesW(st, null, 0, null, 0, pattern, -3, "TABLE", -3), STMT, st); r.Rc = RcName(rc);
            if (rc == 0 || rc == 1) r.RowCount = Fetch(r, st, "wchar", true);
        } finally { SQLFreeHandle(STMT, st); }
        return r;
    }
    public static ProbeResult ColumnsOf(string table) {
        var r = new ProbeResult();
        IntPtr st; SQLAllocHandle(STMT, dbc, out st);
        try {
            short rc = Note(r, "SQLColumnsW", SQLColumnsW(st, null, 0, null, 0, table, -3, "%", -3), STMT, st); r.Rc = RcName(rc);
            if (rc == 0 || rc == 1) r.RowCount = Fetch(r, st, "wchar", true);
        } finally { SQLFreeHandle(STMT, st); }
        return r;
    }

    // Prepare, bind every "kind:value" spec as an input parameter, execute once.
    // Kinds: char wchar int bigint decimal double date bit null charint
    // (charint = text bound to an INTEGER parameter, a deliberate mismatch).
    public static ProbeResult Params(string sql, string[] specs, string getAs) {
        var r = new ProbeResult();
        var owned = new List<IntPtr>();
        IntPtr st; SQLAllocHandle(STMT, dbc, out st);
        try {
            short p = Note(r, "SQLPrepareW", SQLPrepareW(st, sql, -3), STMT, st);
            r.Rc = RcName(p); if (p != 0 && p != 1) return r;
            if (!BindAll(r, st, specs, owned)) return r;
            short rc = Note(r, "SQLExecute", SQLExecute(st), STMT, st); r.Rc = RcName(rc);
            if (rc == 0 || rc == 1) { r.RowCount = Fetch(r, st, getAs, true); SQLCloseCursor(st); }
        } finally {
            SQLFreeHandle(STMT, st);
            foreach (var m in owned) Marshal.FreeHGlobal(m);
        }
        return r;
    }

    // Bind every "kind:value" spec as an input parameter of a prepared statement.
    // False (with r.Rc set) when a bind fails.
    static bool BindAll(ProbeResult r, IntPtr st, string[] specs, List<IntPtr> owned) {
            Dae.Clear();
            short count; short c = SQLNumParams(st, out count);
            r.Calls.Add("SQLNumParams -> " + RcName(c) + (c == 0 ? " (" + count + ")" : ""));
            for (int i = 0; i < specs.Length; i++) {
                string spec = specs[i]; int colon = spec.IndexOf(':');
                string kind = colon < 0 ? spec : spec.Substring(0, colon), text = colon < 0 ? "" : spec.Substring(colon + 1);
                short ctype, sqltype; byte[] bytes; long ind;
                switch (kind) {
                    case "char": ctype = 1; sqltype = 12; bytes = Encoding.ASCII.GetBytes(text + "\0"); ind = -3; break;
                    case "charint": ctype = 1; sqltype = 4; bytes = Encoding.ASCII.GetBytes(text + "\0"); ind = -3; break;
                    case "decimal": ctype = 1; sqltype = 3; bytes = Encoding.ASCII.GetBytes(text + "\0"); ind = -3; break;
                    case "wchar": ctype = -8; sqltype = -9; bytes = Encoding.Unicode.GetBytes(text); ind = bytes.Length; break;
                    // WM-10: "wlong:<n>" -- n characters (a repeating 0-9 run ending "END") bound
                    // as SQL_WLONGVARCHAR in one buffer: a long memo value from a client.
                    case "wlong": { int n = int.Parse(text); var sb = new StringBuilder(n); for (int k = 0; k < n - 3; k++) sb.Append((char)('0' + k % 10)); sb.Append("END");
                        ctype = -8; sqltype = -10; bytes = Encoding.Unicode.GetBytes(sb.ToString()); ind = bytes.Length; break; }
                    case "int": ctype = -16; sqltype = 4; bytes = BitConverter.GetBytes(int.Parse(text)); ind = 4; break;
                    case "bigint": ctype = -25; sqltype = -5; bytes = BitConverter.GetBytes(long.Parse(text)); ind = 8; break;
                    case "double": ctype = 8; sqltype = 8; bytes = BitConverter.GetBytes(double.Parse(text, System.Globalization.CultureInfo.InvariantCulture)); ind = 8; break;
                    case "bit": ctype = -7; sqltype = -7; bytes = new byte[] { byte.Parse(text) }; ind = 1; break;
                    case "date": {
                        var d = DateTime.ParseExact(text, "yyyy-MM-dd", System.Globalization.CultureInfo.InvariantCulture);
                        bytes = new byte[6]; BitConverter.GetBytes((short)d.Year).CopyTo(bytes, 0);
                        BitConverter.GetBytes((ushort)d.Month).CopyTo(bytes, 2); BitConverter.GetBytes((ushort)d.Day).CopyTo(bytes, 4);
                        ctype = 91; sqltype = 91; ind = 6; break;
                    }
                    // WM-11: "timestamp:yyyy-MM-dd HH:mm:ss[.fffffff]" as SQL_C_TYPE_TIMESTAMP
                    // to SQL_TYPE_TIMESTAMP, what .NET binds for a DateTime.
                    case "timestamp": {
                        var d = DateTime.Parse(text, System.Globalization.CultureInfo.InvariantCulture);
                        bytes = new byte[16]; BitConverter.GetBytes((short)d.Year).CopyTo(bytes, 0);
                        BitConverter.GetBytes((ushort)d.Month).CopyTo(bytes, 2); BitConverter.GetBytes((ushort)d.Day).CopyTo(bytes, 4);
                        BitConverter.GetBytes((ushort)d.Hour).CopyTo(bytes, 6); BitConverter.GetBytes((ushort)d.Minute).CopyTo(bytes, 8);
                        BitConverter.GetBytes((ushort)d.Second).CopyTo(bytes, 10);
                        BitConverter.GetBytes((uint)((d.Ticks % TimeSpan.TicksPerSecond) * 100)).CopyTo(bytes, 12);
                        ctype = 93; sqltype = 93; ind = 16; break;
                    }
                    case "null": ctype = 1; sqltype = 12; bytes = new byte[1]; ind = -1; break;
                    // WM-10b: "binary:<hex>" bytes, "binlong:<n>" n bytes (byte k = k % 256,
                    // so NULs included), both SQL_C_BINARY to SQL_LONGVARBINARY in one buffer.
                    case "binary": bytes = FromHex(text); ctype = -2; sqltype = -4; ind = bytes.Length; break;
                    case "binlong": bytes = Pattern(int.Parse(text)); ctype = -2; sqltype = -4; ind = bytes.Length; break;
                    // WM-10b: "dae-wchar:<n>" n characters (the wlong pattern) and
                    // "dae-binary:<n>" n bytes, bound SQL_LEN_DATA_AT_EXEC and sent
                    // with SQLPutData in pieces (1000 characters / 4096 bytes).
                    case "dae-wchar": case "dae-binary": {
                        int n = int.Parse(text);
                        byte[] payload;
                        if (kind == "dae-wchar") {
                            var sb = new StringBuilder(n); for (int k = 0; k < n - 3; k++) sb.Append((char)('0' + k % 10)); sb.Append("END");
                            payload = Encoding.Unicode.GetBytes(sb.ToString()); ctype = -8; sqltype = -10;
                        } else { payload = Pattern(n); ctype = -2; sqltype = -4; }
                        long token = 1000 + i;
                        Dae[token] = Tuple.Create(payload, kind == "dae-wchar" ? 2000 : 4096);
                        IntPtr daeInd = Marshal.AllocHGlobal(8); owned.Add(daeInd); Marshal.WriteInt64(daeInd, -100 - payload.Length);
                        short db = Note(r, "SQLBindParameter(" + (i + 1) + "," + kind + ")",
                            SQLBindParameter(st, (ushort)(i + 1), 1, ctype, sqltype, (ulong)Math.Max(n, 1), 0, new IntPtr(token), 0, daeInd), STMT, st);
                        if (db != 0 && db != 1) { r.Rc = RcName(db); return false; }
                        continue;
                    }
                    default: throw new ArgumentException("unknown parameter kind " + kind);
                }
                IntPtr value = Marshal.AllocHGlobal(Math.Max(bytes.Length, 1)); owned.Add(value);
                Marshal.Copy(bytes, 0, value, bytes.Length);
                IntPtr indPtr = Marshal.AllocHGlobal(8); owned.Add(indPtr); Marshal.WriteInt64(indPtr, ind);
                short b = Note(r, "SQLBindParameter(" + (i + 1) + "," + kind + ")",
                    SQLBindParameter(st, (ushort)(i + 1), 1 /*INPUT*/, ctype, sqltype, (ulong)Math.Max(text.Length, 1), 0, value, bytes.Length, indPtr), STMT, st);
                if (b != 0 && b != 1) { r.Rc = RcName(b); return false; }
            }
            return true;
    }

    static byte[] FromHex(string h) {
        var b = new byte[h.Length / 2];
        for (int k = 0; k < b.Length; k++) b[k] = Convert.ToByte(h.Substring(2 * k, 2), 16);
        return b;
    }
    static byte[] Pattern(int n) { var b = new byte[n]; for (int k = 0; k < n; k++) b[k] = (byte)(k % 256); return b; }

    // WM-10b: answer SQL_NEED_DATA. Each SQLParamData names a bound token; its
    // bytes go out in pieces. Returns the last SQLParamData's code.
    static short SendDae(ProbeResult r, IntPtr st, short rc) {
        int pieces = 0;
        while (rc == 99) {
            IntPtr tok;
            rc = SQLParamData(st, out tok);
            if (rc != 99) { rc = Note(r, "SQLParamData (runs the statement)", rc, STMT, st); break; }
            Tuple<byte[], int> d;
            if (!Dae.TryGetValue(tok.ToInt64(), out d)) { r.Calls.Add("SQLParamData named an unknown token " + tok); return -1; }
            r.Calls.Add("SQLParamData -> SQL_NEED_DATA (token " + tok + ")");
            for (int off = 0; off < d.Item1.Length; off += d.Item2) {
                int len = Math.Min(d.Item2, d.Item1.Length - off);
                IntPtr buf = Marshal.AllocHGlobal(len);
                try {
                    Marshal.Copy(d.Item1, off, buf, len);
                    short p = SQLPutData(st, buf, len); pieces++;
                    if (p != 0 && p != 1) return Note(r, "SQLPutData", p, STMT, st);
                } finally { Marshal.FreeHGlobal(buf); }
            }
        }
        r.Calls.Add("SQLPutData pieces: " + pieces);
        return rc;
    }

    // ---- writes (WM-7, AIF-177) --------------------------------------------
    // Run steps in order on the current connection. A step is SQL (executed
    // directly, or prepared with specs bound when it is the judged step and
    // specs are given), "ATTR:<attr>=<value>" (SQLSetConnectAttr),
    // "INFO:<id>" / "INFO16:<id>" / "INFO32:<id>" (SQLGetInfo as text or a
    // number, the answer kept as a row), "ENDTRAN:COMMIT|ROLLBACK" (SQLEndTran
    // on the connection), "DISCONNECT" (SQLDisconnect; a success reconnects
    // nothing, so it should be last), "PEEK:<sql>" (a SELECT on a second,
    // read-only connection) or "OTHER:<sql>" (a statement on a second,
    // read-write connection). "TRY:" before a step lets it fail without ending
    // the probe. After each SQL step SQLRowCount is recorded in
    // ExecutionRowCounts; a SELECT records the rows it fetched. Rc and RowCount
    // come from the judged step (1-based); any other step that fails ends the
    // probe with that step's Rc. With checkSql, a FRESH read-only connection
    // reads the result back into Rows (CheckRowCount = its row count).
    public static ProbeResult Dml(string[] steps, int judged, string[] specs, string checkCs, string checkSql) {
        var r = new ProbeResult();
        for (int i = 1; i <= steps.Length; i++) {
            string step = steps[i - 1];
            bool isJudged = i == judged;
            bool mayFail = step.StartsWith("TRY:");
            if (mayFail) step = step.Substring(4);
            short rc;
            if (step.StartsWith("ENDTRAN:")) {
                rc = Note(r, "SQLEndTran(" + step.Substring(8) + ")#" + i,
                          SQLEndTran(DBC, dbc, (short)(step.Substring(8) == "COMMIT" ? 0 : 1)), DBC, dbc);
            } else if (step == "DISCONNECT") {
                rc = Note(r, "SQLDisconnect#" + i, SQLDisconnect(dbc), DBC, dbc);
            } else if (step.StartsWith("PEEK:") || step.StartsWith("OTHER:")) {
                bool other = step.StartsWith("OTHER:");
                string sql = step.Substring(other ? 6 : 5);
                int rows = Side(r, other ? checkCs + "ACCESS=READWRITE;" : checkCs, sql, isJudged, "#" + i, out rc);
                r.ExecutionRowCounts.Add(rows);
                if (isJudged) r.RowCount = rows;
            } else if (step.StartsWith("INFO16:") || step.StartsWith("INFO32:")) {
                var buf = new byte[8]; short l; ushort id = ushort.Parse(step.Substring(7));
                rc = Note(r, "SQLGetInfoW(" + id + ")#" + i, SQLGetInfoRaw(dbc, id, buf, 8, out l), DBC, dbc);
                string v = step.StartsWith("INFO16:") ? BitConverter.ToUInt16(buf, 0).ToString() : BitConverter.ToUInt32(buf, 0).ToString();
                if (isJudged) { r.Columns.Clear(); r.Columns.Add("value"); r.Rows.Add(new List<string> { (rc == 0 || rc == 1) ? v : RcName(rc) }); }
            } else if (step.StartsWith("ATTR:")) {
                var kv = step.Substring(5).Split('=');
                rc = Note(r, "SQLSetConnectAttrW(" + kv[0] + "," + kv[1] + ")",
                          SQLSetConnectAttrW(dbc, int.Parse(kv[0]), new IntPtr(long.Parse(kv[1])), 0), DBC, dbc);
            } else if (step.StartsWith("INFO:")) {
                var b = new StringBuilder(512); short l;
                rc = Note(r, "SQLGetInfoW(" + step.Substring(5) + ")", SQLGetInfoW(dbc, ushort.Parse(step.Substring(5)), b, 1024, out l), DBC, dbc);
                if (isJudged) { r.Columns.Clear(); r.Columns.Add("value"); r.Rows.Add(new List<string> { (rc == 0 || rc == 1) ? b.ToString() : RcName(rc) }); }
            } else {
                var owned = new List<IntPtr>();
                IntPtr st; SQLAllocHandle(STMT, dbc, out st);
                try {
                    if (isJudged && specs != null && specs.Length > 0) {
                        rc = Note(r, "SQLPrepareW#" + i, SQLPrepareW(st, step, -3), STMT, st);
                        if ((rc == 0 || rc == 1) && !BindAll(r, st, specs, owned)) return r;
                        if (rc == 0 || rc == 1) rc = Note(r, "SQLExecute#" + i, SQLExecute(st), STMT, st);
                        if (rc == 99) rc = SendDae(r, st, rc);
                    } else rc = Note(r, "SQLExecDirectW#" + i, SQLExecDirectW(st, step, -3), STMT, st);
                    if (rc == 0 || rc == 1) {
                        long n; short c = SQLRowCount(st, out n);
                        r.Calls.Add("SQLRowCount#" + i + " -> " + RcName(c) + " (" + n + ")");
                        short cols; SQLNumResultCols(st, out cols);
                        if (cols > 0) { n = Fetch(r, st, "wchar", isJudged); SQLCloseCursor(st); }
                        r.ExecutionRowCounts.Add((int)n);
                        if (isJudged) r.RowCount = (int)n;
                    }
                } finally {
                    SQLFreeHandle(STMT, st);
                    foreach (var m in owned) Marshal.FreeHGlobal(m);
                }
            }
            if (isJudged) r.Rc = RcName(rc);
            else if (rc != 0 && rc != 1 && !mayFail) { r.Rc = RcName(rc); r.Note = "step " + i + " failed"; return r; }
        }
        if (!string.IsNullOrEmpty(checkSql)) Check(r, checkCs, checkSql);
        return r;
    }

    // A second connection with its own handles: what another client sees now.
    static void Check(ProbeResult r, string cs, string sql) {
        short rc;
        r.CheckRowCount = Side(r, cs, sql, true, " (check)", out rc);
    }
    // One statement on a fresh connection. Returns the rows fetched, or for a
    // statement without a result, its SQLRowCount (-1 on failure).
    static int Side(ProbeResult r, string cs, string sql, bool keep, string tag, out short rc) {
        IntPtr e, d = IntPtr.Zero, st = IntPtr.Zero;
        int rows = -1;
        SQLAllocHandle(ENV, IntPtr.Zero, out e);
        try {
            SQLSetEnvAttr(e, 200, new IntPtr(3), 0);
            SQLAllocHandle(DBC, e, out d);
            var o = new StringBuilder(2048); short ol;
            rc = Note(r, "side SQLDriverConnectW" + tag, SQLDriverConnectW(d, IntPtr.Zero, cs, -3, o, 2048, out ol, 0), DBC, d);
            if (rc != 0 && rc != 1) return rows;
            SQLAllocHandle(STMT, d, out st);
            rc = Note(r, "side SQLExecDirectW" + tag, SQLExecDirectW(st, sql, -3), STMT, st);
            if (rc == 0 || rc == 1) {
                short cols; SQLNumResultCols(st, out cols);
                if (cols > 0) { if (keep) r.Rows.Clear(); rows = Fetch(r, st, "wchar", keep); }
                else { long n; SQLRowCount(st, out n); rows = (int)n; }
            }
            return rows;
        } finally {
            if (st != IntPtr.Zero) SQLFreeHandle(STMT, st);
            if (d != IntPtr.Zero) { SQLDisconnect(d); SQLFreeHandle(DBC, d); }
            SQLFreeHandle(ENV, e);
        }
    }

    public static ProbeResult PrimaryKeysOf(string table) {
        var r = new ProbeResult();
        IntPtr st; SQLAllocHandle(STMT, dbc, out st);
        try {
            short rc = Note(r, "SQLPrimaryKeysW", SQLPrimaryKeysW(st, null, 0, null, 0, table, -3), STMT, st); r.Rc = RcName(rc);
            if (rc == 0 || rc == 1) r.RowCount = Fetch(r, st, "wchar", true);
        } finally { SQLFreeHandle(STMT, st); }
        return r;
    }

    // 0.3.3 (SQL Server 7356): one row per column of `table`:
    // NAME, SQLColumns NULLABLE, SQLDescribeCol nullable, SQLColAttribute
    // SQL_DESC_NULLABLE, SQLColumns IS_NULLABLE. Note names any column whose
    // three numbers disagree, or whose IS_NULLABLE does not follow NULLABLE.
    public static ProbeResult NullabilityOf(string table) {
        var r = new ProbeResult();
        var catalog = new ProbeResult();
        IntPtr st; SQLAllocHandle(STMT, dbc, out st);
        try {
            short rc = Note(r, "SQLColumnsW", SQLColumnsW(st, null, 0, null, 0, table, -3, "%", -3), STMT, st); r.Rc = RcName(rc);
            if (rc != 0 && rc != 1) return r;
            Fetch(catalog, st, "wchar", true);
            SQLCloseCursor(st);
            rc = Note(r, "SQLPrepareW", SQLPrepareW(st, "SELECT * FROM " + table, -3), STMT, st);
            if (rc != 0 && rc != 1) { r.Rc = RcName(rc); return r; }
            short n; SQLNumResultCols(st, out n);
            var bad = new List<string>();
            for (ushort c = 1; c <= n; c++) {
                var nm = new StringBuilder(256); short nl, ty, sc, nu; ulong sz;
                SQLDescribeColW(st, c, nm, 256, out nl, out ty, out sz, out sc, out nu);
                short al; long attr;
                SQLColAttributeW(st, c, 1008, IntPtr.Zero, 0, out al, out attr);   // SQL_DESC_NULLABLE
                string name = nm.ToString(), cols = "<none>", isn = "<none>";
                foreach (var row in catalog.Rows)
                    if (row.Count > 17 && string.Equals(row[3].Trim(), name, StringComparison.OrdinalIgnoreCase)) { cols = row[10].Trim(); isn = row[17].Trim(); }
                r.Rows.Add(new List<string> { name, cols, nu.ToString(), attr.ToString(), isn });
                string wantIs = cols == "1" ? "YES" : cols == "0" ? "NO" : "";
                if (cols != nu.ToString() || cols != attr.ToString() || isn != wantIs) bad.Add(name);
            }
            r.RowCount = r.Rows.Count;
            if (bad.Count > 0) r.Note = "nullability disagrees for: " + string.Join(", ", bad);
        } finally { SQLFreeHandle(STMT, st); }
        return r;
    }

    // WM-11: kind 1 = SQL_BEST_ROWID, 2 = SQL_ROWVER; scope 1 = transaction, nullable 1.
    public static ProbeResult SpecialColumnsOf(string table, ushort kind) {
        var r = new ProbeResult();
        IntPtr st; SQLAllocHandle(STMT, dbc, out st);
        try {
            short rc = Note(r, "SQLSpecialColumnsW", SQLSpecialColumnsW(st, kind, null, 0, null, 0, table, -3, 1, 1), STMT, st); r.Rc = RcName(rc);
            if (rc == 0 || rc == 1) r.RowCount = Fetch(r, st, "wchar", true);
        } finally { SQLFreeHandle(STMT, st); }
        return r;
    }

    // 0.3.4 candidate (003e02ed5, DBeaver): read a result with SQLFetchScroll
    // only, never SQLFetch, the way DBeaver's JDBC-ODBC bridge does. With
    // SQL_ATTR_ROWS_FETCHED_PTR (26) bound, every successful NEXT must report
    // exactly one row; Note names the first fetch that does not. Any other
    // orientation is judged by its Rc and SQLSTATE (the driver says HY106).
    public static ProbeResult ExecScroll(string sql, short orientation) {
        var r = new ProbeResult();
        IntPtr st; SQLAllocHandle(STMT, dbc, out st);
        IntPtr fetched = Marshal.AllocHGlobal(8);
        try {
            Marshal.WriteInt64(fetched, -1);
            Note(r, "SQLSetStmtAttrW(ROWS_FETCHED_PTR)", SQLSetStmtAttrW(st, 26, fetched, 0), STMT, st);
            short rc = Note(r, "SQLExecDirectW", SQLExecDirectW(st, sql, -3), STMT, st); r.Rc = RcName(rc);
            if (rc != 0 && rc != 1) return r;
            short n; SQLNumResultCols(st, out n);
            for (ushort c = 1; c <= n; c++) {
                var nm = new StringBuilder(256); short nl, ty, sc, nu; ulong sz;
                SQLDescribeColW(st, c, nm, 256, out nl, out ty, out sz, out sc, out nu);
                r.Columns.Add(nm + " " + TypeName(ty) + "(" + sz + (sc > 0 ? "," + sc : "") + ")" + (nu == 1 ? " NULL" : ""));
            }
            int rows = 0;
            while (true) {
                Marshal.WriteInt64(fetched, -1);
                short f = SQLFetchScroll(st, orientation, 0);
                if (f == 100) break;
                Note(r, "SQLFetchScroll(" + orientation + ")#" + (rows + 1), f, STMT, st);
                if (f != 0 && f != 1) { r.Rc = RcName(f); if (rows > 0) r.FetchRc = RcName(f); break; }
                rows++;
                long got = Marshal.ReadInt64(fetched);
                if (got != 1 && r.Note.Length == 0) r.Note = "ROWS_FETCHED_PTR read " + got + " after fetch " + rows + ", wanted 1";
                var vals = new List<string>();
                for (ushort c = 1; c <= n; c++) vals.Add(GetValue(r, st, c, "wchar"));
                if (r.Rows.Count < MaxKeptRows) r.Rows.Add(vals);
            }
            r.RowCount = rows;
        } finally { SQLFreeHandle(STMT, st); Marshal.FreeHGlobal(fetched); }
        return r;
    }

    // 0.3.4 candidate: the catalog functions DBeaver calls on every table.
    // which = foreignkeys (table = the primary-key table) | procedures | procedurecolumns.
    public static ProbeResult CatalogEmpty(string which, string table) {
        var r = new ProbeResult();
        IntPtr st; SQLAllocHandle(STMT, dbc, out st);
        try {
            short rc;
            switch (which) {
                case "foreignkeys": rc = Note(r, "SQLForeignKeysW", SQLForeignKeysW(st, null, 0, null, 0, table, -3, null, 0, null, 0, null, 0), STMT, st); break;
                case "foreignkeys-fk": rc = Note(r, "SQLForeignKeysW(FK side)", SQLForeignKeysW(st, null, 0, null, 0, null, 0, null, 0, null, 0, table, -3), STMT, st); break;
                case "procedures": rc = Note(r, "SQLProceduresW", SQLProceduresW(st, null, 0, null, 0, "%", -3), STMT, st); break;
                case "procedurecolumns": rc = Note(r, "SQLProcedureColumnsW", SQLProcedureColumnsW(st, null, 0, null, 0, "%", -3, "%", -3), STMT, st); break;
                default: throw new ArgumentException("unknown catalog call " + which);
            }
            r.Rc = RcName(rc);
            if (rc == 0 || rc == 1) r.RowCount = Fetch(r, st, "wchar", true);
        } finally { SQLFreeHandle(STMT, st); }
        return r;
    }

    // WM-11: SQL_INDEX_ALL (1), SQL_QUICK (0), as Access asks.
    public static ProbeResult StatisticsOf(string table) {
        var r = new ProbeResult();
        IntPtr st; SQLAllocHandle(STMT, dbc, out st);
        try {
            short rc = Note(r, "SQLStatisticsW", SQLStatisticsW(st, null, 0, null, 0, table, -3, 1, 0), STMT, st); r.Rc = RcName(rc);
            if (rc == 0 || rc == 1) r.RowCount = Fetch(r, st, "wchar", true);
        } finally { SQLFreeHandle(STMT, st); }
        return r;
    }

    static int Fetch(ProbeResult r, IntPtr st, string getAs, bool keep) {
        short n; SQLNumResultCols(st, out n);
        if (keep) {
            r.Columns.Clear();
            for (ushort c = 1; c <= n; c++) {
                var nm = new StringBuilder(256); short nl, ty, sc, nu; ulong sz;
                SQLDescribeColW(st, c, nm, 256, out nl, out ty, out sz, out sc, out nu);
                r.Columns.Add(nm + " " + TypeName(ty) + "(" + sz + (sc > 0 ? "," + sc : "") + ")" + (nu == 1 ? " NULL" : ""));
            }
        }
        int rows = 0;
        while (true) {
            short rc = SQLFetch(st);
            if (rc == 100) break;
            Note(r, "SQLFetch#" + (rows + 1), rc, STMT, st);
            if (rc != 0 && rc != 1) { r.FetchRc = RcName(rc); break; }
            rows++;
            var vals = new List<string>();
            for (ushort c = 1; c <= n; c++) vals.Add(GetValue(r, st, c, getAs));
            if (keep && r.Rows.Count < MaxKeptRows) r.Rows.Add(vals);
        }
        return rows;
    }
    static string GetValue(ProbeResult r, IntPtr st, ushort c, string getAs) {
        if(getAs == "memo-chunks") {
            var chunks = new byte[130];
            var joined = new StringBuilder();
            long previous = -1;
            bool partial = false;
            for(int attempt=0; attempt<1000; ++attempt) {
                long remaining;
                int diagStart=r.Diags.Count;
                short rc=Note(r,"SQLGetData memo chunk",SQLGetData(st,c,-8,chunks,chunks.Length,out remaining),STMT,st);
                if((rc!=0 && rc!=1) || remaining<0 || remaining%2!=0 ||
                   (previous>=0 && remaining!=previous-128)) return "<SQL_MEMO_CHUNK_ERROR>";
                int bytes=(int)Math.Min(remaining,128);
                if(rc!=(remaining>128 ? 1 : 0) || chunks[bytes]!=0 || chunks[bytes+1]!=0)
                    return "<SQL_MEMO_CHUNK_ERROR>";
                if(rc==1 && r.Diags.FindLastIndex(d=>d.State=="01004")<diagStart) return "<SQL_MEMO_STATE_ERROR>";
                joined.Append(Encoding.Unicode.GetString(chunks,0,bytes));
                if(rc==0) {
                    short end=Note(r,"SQLGetData memo exhausted",SQLGetData(st,c,-8,chunks,chunks.Length,out remaining),STMT,st);
                    if(!partial || end!=100 || joined.ToString()!=new string('x',10000)+"memo end") return "<SQL_MEMO_VALUE_ERROR>";
                    return "memo chunks verified: " + joined.Length;
                }
                partial=true; previous=remaining;
            }
            return "<SQL_MEMO_UNBOUNDED>";
        }
        // D7 (ODBC-018): SQL_C_BINARY (-2) in 100-byte chunks. No terminator;
        // the indicator is the bytes remaining; 01004 on each partial chunk,
        // SUCCESS on the last, then NO_DATA. Payload: byte i is i % 256.
        if(getAs == "blob-chunks") {
            var chunk = new byte[100];
            var joined = new List<byte>();
            long previous = -1;
            bool partial = false;
            for(int attempt=0; attempt<1000; ++attempt) {
                long remaining;
                int diagStart=r.Diags.Count;
                short rc=Note(r,"SQLGetData blob chunk",SQLGetData(st,c,-2,chunk,chunk.Length,out remaining),STMT,st);
                if((rc!=0 && rc!=1) || remaining<0 || (previous>=0 && remaining!=previous-100)) return "<SQL_BLOB_CHUNK_ERROR>";
                int bytes=(int)Math.Min(remaining,100);
                if(rc!=(remaining>100 ? 1 : 0)) return "<SQL_BLOB_CHUNK_ERROR>";
                if(rc==1 && r.Diags.FindLastIndex(d=>d.State=="01004")<diagStart) return "<SQL_BLOB_STATE_ERROR>";
                for(int i=0;i<bytes;++i) joined.Add(chunk[i]);
                if(rc==0) {
                    short end=Note(r,"SQLGetData blob exhausted",SQLGetData(st,c,-2,chunk,chunk.Length,out remaining),STMT,st);
                    if(!partial || end!=100) return "<SQL_BLOB_END_ERROR>";
                    for(int i=0;i<joined.Count;++i) if(joined[i]!=(byte)(i%256)) return "<SQL_BLOB_VALUE_ERROR>";
                    return "blob chunks verified: " + joined.Count;
                }
                partial=true; previous=remaining;
            }
            return "<SQL_BLOB_UNBOUNDED>";
        }
        var buf = new byte[8192]; long ind; short g;
        switch (getAs) {
            case "date":
                g = SQLGetData(st, c, 91 /*SQL_C_TYPE_DATE*/, buf, buf.Length, out ind);
                if (g != 0 && g != 1) { Note(r, "SQLGetData(col" + c + ",DATE)", g, STMT, st); return "<" + RcName(g) + ">"; }
                if (ind == -1) return "NULL";
                return string.Format("{0:D4}-{1:D2}-{2:D2}", BitConverter.ToInt16(buf, 0), BitConverter.ToUInt16(buf, 2), BitConverter.ToUInt16(buf, 4));
            case "timestamp":   // DQ-0250: the fraction as nanoseconds, all nine digits
                g = SQLGetData(st, c, 93 /*SQL_C_TYPE_TIMESTAMP*/, buf, buf.Length, out ind);
                if (g != 0 && g != 1) { Note(r, "SQLGetData(col" + c + ",TIMESTAMP)", g, STMT, st); return "<" + RcName(g) + ">"; }
                if (ind == -1) return "NULL";
                return string.Format("{0:D4}-{1:D2}-{2:D2} {3:D2}:{4:D2}:{5:D2}.{6:D9}", BitConverter.ToInt16(buf, 0), BitConverter.ToUInt16(buf, 2), BitConverter.ToUInt16(buf, 4),
                    BitConverter.ToUInt16(buf, 6), BitConverter.ToUInt16(buf, 8), BitConverter.ToUInt16(buf, 10), BitConverter.ToUInt32(buf, 12));
            case "bit":
                g = SQLGetData(st, c, -7 /*SQL_C_BIT*/, buf, buf.Length, out ind);
                if (g != 0 && g != 1) { Note(r, "SQLGetData(col" + c + ",BIT)", g, STMT, st); return "<" + RcName(g) + ">"; }
                return ind == -1 ? "NULL" : buf[0].ToString();
            case "sbigint":
                g = SQLGetData(st, c, -25 /*SQL_C_SBIGINT*/, buf, buf.Length, out ind);
                if (g != 0 && g != 1) { Note(r, "SQLGetData(col" + c + ",SBIGINT)", g, STMT, st); return "<" + RcName(g) + ">"; }
                return ind == -1 ? "NULL" : BitConverter.ToInt64(buf, 0).ToString();
            case "double":
                g = SQLGetData(st, c, 8 /*SQL_C_DOUBLE*/, buf, buf.Length, out ind);
                if (g != 0 && g != 1) { Note(r, "SQLGetData(col" + c + ",DOUBLE)", g, STMT, st); return "<" + RcName(g) + ">"; }
                return ind == -1 ? "NULL" : BitConverter.ToDouble(buf, 0).ToString("R", System.Globalization.CultureInfo.InvariantCulture);
            default:
                g = SQLGetData(st, c, -8 /*SQL_C_WCHAR*/, buf, buf.Length, out ind);
                if (g != 0 && g != 1) { Note(r, "SQLGetData(col" + c + ",WCHAR)", g, STMT, st); return "<" + RcName(g) + ">"; }
                if (g == 1) Note(r, "SQLGetData(col" + c + ",WCHAR)", g, STMT, st);
                if (ind == -1) return "NULL";
                return Encoding.Unicode.GetString(buf, 0, (int)Math.Min(ind, buf.Length - 2)).TrimEnd();
        }
    }
}
