# @dottalk.file v1
# subsystem: bindings
# layer: test
# owns: LibreOffice Base ODBC client checks
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
# entry: "C:/Program Files/LibreOffice/program/python.exe" tools/odbc_inspect/clients/Test-LibreOfficeOdbc.py X64BaseTest C:/Temp/x64base-lo
# invoked_by: manual
# WM-11 (AIF-177): LibreOffice Base's ODBC path (sdbc:odbc:<DSN>) against the
# x64base driver, headless, with a throwaway LibreOffice profile.
# Run with LibreOffice's own Python:
#   & 'C:\Program Files\LibreOffice\program\python.exe' Test-LibreOfficeOdbc.py <DSN> <work dir>
# The DSN must have ACCESS=READWRITE; the script updates t_text and inserts into t_primary.
import sys, time, subprocess, uno
from com.sun.star.beans import PropertyValue
DSN, W = sys.argv[1], sys.argv[2]
prof = 'file:///' + W.replace(chr(92),'/') + '/lo_profile'
p = subprocess.Popen([r'C:\Program Files\LibreOffice\program\soffice.exe', '--headless', '--norestore', '--nologo',
    '-env:UserInstallation=' + prof, '--accept=socket,host=127.0.0.1,port=2083;urp;'])
ctx = None
local = uno.getComponentContext()
res = local.ServiceManager.createInstanceWithContext('com.sun.star.bridge.UnoUrlResolver', local)
for i in range(60):
    try:
        ctx = res.resolve('uno:socket,host=127.0.0.1,port=2083;urp;StarOffice.ComponentContext'); break
    except Exception: time.sleep(1)
out = []
try:
    sm = ctx.ServiceManager
    dm = sm.createInstanceWithContext('com.sun.star.sdbc.DriverManager', ctx)
    try:
        con = dm.getConnectionWithInfo('sdbc:odbc:' + DSN, ())
        out.append('connected')
        md = con.getMetaData()
        out.append('driver: %s %s' % (md.getDriverName(), md.getDriverVersion()))
        rs = md.getTables(None, '%', '%', ('TABLE',))
        names = []
        while rs.next(): names.append(rs.getString(3))
        out.append('tables: %d (%s)' % (len(names), ', '.join(names[:6])))
        st = con.createStatement()
        rs = st.executeQuery('SELECT CODE, ID FROM t_primary ORDER BY ID')
        rows = []
        while rs.next(): rows.append('%s|%s' % (rs.getString(1), rs.getLong(2)))
        out.append('t_primary: ' + ' ; '.join(rows))
        rs = st.executeQuery('SELECT DAY FROM t_date')
        days = []
        while rs.next(): d = rs.getDate(1); days.append('%04d-%02d-%02d' % (d.Year, d.Month, d.Day))
        out.append('t_date: ' + ', '.join(days))
        n = st.executeUpdate("UPDATE t_text SET NAME = 'from lo' WHERE ID = 1")
        out.append('update rows: %d' % n)
        ps = con.prepareStatement('INSERT INTO t_primary (CODE) VALUES (?)')
        ps.setString(1, 'LO'); out.append('insert rows: %d' % ps.executeUpdate())
        rs = st.executeQuery("SELECT ID FROM t_primary WHERE CODE = 'LO'")
        while rs.next(): out.append('minted ID: %d' % rs.getLong(1))
        # updatable result set, as the Base table view edits
        st2 = con.createStatement()
        st2.ResultSetConcurrency = 1008  # UPDATABLE
        st2.ResultSetType = 1004
        rs = st2.executeQuery('SELECT * FROM t_primary')
        out.append('resultset concurrency asked 1008')
        con.close()
    except Exception as e:
        out.append('EXCEPTION %s: %s' % (type(e).__name__, getattr(e, 'Message', e)))
finally:
    try: ctx.ServiceManager.createInstanceWithContext('com.sun.star.frame.Desktop', ctx).terminate()
    except Exception: pass
    time.sleep(2); p.kill()
open(W + '/libreoffice.txt', 'w').write('\n'.join(out) + '\n')
print('\n'.join(out))
