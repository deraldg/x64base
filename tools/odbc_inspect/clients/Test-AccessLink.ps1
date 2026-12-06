# @dottalk.file v1
# subsystem: bindings
# layer: test
# owns: Access DAO linked-table client checks
# project: project.x64base.odbc
# lane: AIF-177
# owner: member.derald
# status: experimental
# entry: pwsh -File tools/odbc_inspect/clients/Test-AccessLink.ps1 -Driver "x64base ODBC (experimental)" -Data C:/ProgramData/x64base/odbc/sample -Out access-client.log
# invoked_by: manual
param([Parameter(Mandatory)][string]$Driver, [Parameter(Mandatory)][string]$Data, [Parameter(Mandatory)][string]$Out)
# WM-11 (AIF-177): Access linked tables over the x64base driver, through DAO
# (the Access database engine, ACE), without opening the Access UI. A scratch
# .accdb links t_primary (keyed) and t_text (no key), reads, updates, inserts
# and deletes through the link, as an Access user editing a datasheet does.
$ErrorActionPreference = 'Stop'
$log = [System.Collections.Generic.List[string]]::new()
function Note([string]$s) { $log.Add($s); Write-Host $s }
function Case([string]$id, [scriptblock]$body) {
    Note "=== $id"
    try { & $body } catch {
        $m = $_.Exception.Message
        try { $errs = @($script:dbe.Errors | % { "[$($_.Number)] $($_.Description)" }); if ($errs) { $m += ' :: ' + ($errs -join ' | ') } } catch {}
        Note "  EXCEPTION $m"
    }
}
$dbe = New-Object -ComObject DAO.DBEngine.120
$script:dbe = $dbe
$acc = Join-Path (Split-Path $Out) ('wm11_link_' + [guid]::NewGuid().ToString('N').Substring(0, 8) + '.accdb')
$db = $dbe.CreateDatabase($acc, ';LANGID=0x0409;CP=1252;COUNTRY=0')
$cs = if ($Driver -like 'DSN=*') { "ODBC;$Driver;" } else { "ODBC;DRIVER={$Driver};DATABASE=$Data;ACCESS=READWRITE;" }
try {
    foreach ($t in 't_primary', 't_text', 't_date', 't_memo') {
        Case "access.link-$t" {
            $td = $db.CreateTableDef("lnk_$t"); $td.Connect = $cs; $td.SourceTableName = $t
            $db.TableDefs.Append($td)
            $td = $db.TableDefs("lnk_$t")
            $flds = @($td.Fields | % { "$($_.Name):$($_.Type):$($_.Size)" }) -join ', '
            $idx = @($td.Indexes | % { "$($_.Name) primary=$($_.Primary) unique=$($_.Unique)" }) -join '; '
            Note "  fields: $flds"; Note "  indexes: $(if ($idx) { $idx } else { '(none)' })"
            $rs = $db.OpenRecordset("lnk_$t", 2)   # dbOpenDynaset
            Note "  updatable: $($rs.Updatable)"
            $n = 0; while (-not $rs.EOF) { $n++; $rs.MoveNext() }; $rs.Close(); Note "  rows read: $n"
        }
    }
    Case 'access.edit-keyed' {
        $rs = $db.OpenRecordset('SELECT * FROM lnk_t_primary WHERE ID = 1', 2)
        $rs.Edit(); $rs.Fields('CODE').Value = 'AX'; $rs.Update(); $rs.Close()
        $rs = $db.OpenRecordset('SELECT CODE, ID FROM lnk_t_primary ORDER BY ID', 4)
        $rows = @(); while (-not $rs.EOF) { $rows += "$($rs.Fields(0).Value)|$($rs.Fields(1).Value)"; $rs.MoveNext() }; $rs.Close(); Note "  after edit: $($rows -join ' ; ')"
    }
    Case 'access.addnew-keyed' {
        $rs = $db.OpenRecordset('lnk_t_primary', 2)
        $rs.AddNew(); $rs.Fields('CODE').Value = 'NEW'; $rs.Update(); $rs.Close()
        $rs = $db.OpenRecordset('SELECT CODE, ID FROM lnk_t_primary ORDER BY ID', 4)
        $rows = @(); while (-not $rs.EOF) { $rows += "$($rs.Fields(0).Value)|$($rs.Fields(1).Value)"; $rs.MoveNext() }; $rs.Close(); Note "  after addnew: $($rows -join ' ; ')"
    }
    Case 'access.delete-keyed' {
        $rs = $db.OpenRecordset('SELECT * FROM lnk_t_primary WHERE CODE = ''NEW''', 2)
        if (-not $rs.EOF) { $rs.Delete() }; $rs.Close()
        $rs = $db.OpenRecordset('SELECT COUNT(*) FROM lnk_t_primary', 4); Note "  count after delete: $($rs.Fields(0).Value)"; $rs.Close()
    }
    Case 'access.pseudo-index' {
        foreach ($t in 'lnk_t_text','lnk_t_date','lnk_t_memo') { $db.Execute("CREATE UNIQUE INDEX pk ON $t (ID)") }
        Note '  pseudo-indexes created on ID'
    }
    Case 'access.edit-unkeyed' {
        $rs = $db.OpenRecordset('lnk_t_text', 2); Note "  updatable: $($rs.Updatable)"
        $rs.Edit(); $rs.Fields('NAME').Value = 'via access'; $rs.Update(); $rs.Close()
    }
    Case 'access.edit-date' {
        $rs = $db.OpenRecordset('lnk_t_date', 2)
        $rs.Edit(); $rs.Fields('DAY').Value = [datetime]'2025-06-30'; $rs.Update(); $rs.Close()
        $rs = $db.OpenRecordset('SELECT DAY FROM lnk_t_date', 4); Note "  read: $($rs.Fields(0).Value)"; $rs.Close()
    }
    Case 'access.edit-memo' {
        $rs = $db.OpenRecordset('lnk_t_memo', 2)
        $rs.Edit(); $rs.Fields('NOTES').Value = ('memo from access ' * 400); $rs.Update(); $rs.Close()
        $rs = $db.OpenRecordset('SELECT NOTES FROM lnk_t_memo', 4); Note "  read length: $($rs.Fields(0).Value.Length)"; $rs.Close()
    }
    Case 'access.passthrough-update' {
        $qd = $db.CreateQueryDef(''); $qd.Connect = $cs; $qd.ReturnsRecords = $false
        $qd.SQL = "UPDATE t_text SET NAME = 'passthru' WHERE ID = 2"; $qd.Execute(); Note "  RecordsAffected: $($qd.RecordsAffected)"; $rs = $db.OpenRecordset('SELECT NAME FROM lnk_t_text WHERE ID = 2', 4); Note "  NAME now: $($rs.Fields(0).Value)"; $rs.Close()
    }
    Case 'access.transaction-rollback' {
        $ws = $dbe.Workspaces(0); $ws.BeginTrans()
        $rs = $db.OpenRecordset('SELECT * FROM lnk_t_primary WHERE ID = 2', 2); $rs.Edit(); $rs.Fields('CODE').Value = 'TX'; $rs.Update(); $rs.Close()
        $ws.Rollback()
        $rs = $db.OpenRecordset('SELECT CODE FROM lnk_t_primary WHERE ID = 2', 4); Note "  after rollback: $($rs.Fields(0).Value)"; $rs.Close()
    }
} finally {
    $db.Close()
    $log | Set-Content $Out
    Remove-Item $acc -ErrorAction SilentlyContinue
}
