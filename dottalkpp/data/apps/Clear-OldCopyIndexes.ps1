# @dottalk.file v1
# subsystem: gui
# layer: launcher
# owns: freeing the space that an app's older set-aside copies take, without losing their tables
# project: project.x64base.gui
# lane: AIF-120
# owner: member.derald
# status: candidate
# entry: .\Clear-OldCopyIndexes.ps1 -AppDir <the app's folder>
# invoked_by: Start-HouseApp.ps1, after it set a copy aside
#
# A rebuild sets an app's old copy aside as data.old-<stamp>. Nearly all of its size is
# index folders (10.34 of 10.34 GB for Cascade V2 on 2026-12-31, when such copies filled
# D:). The newest old copy is kept whole. The older ones lose their index folders
# (<table>.cdx.d) and keep everything else, for work done in the app may be in the
# tables. BUILDLMDB makes such indexes again from a copy's tables, and the launcher does
# it for a copy that is put back as data\ while the table definitions are the same.
# The same rules are in clear_old_copy_indexes.sh.
#
# It never deletes a folder with what is in it: it removes the two files an index is made
# of, then the empty folder. An index folder that holds anything else, and anything that
# is a link, stays as it is. A file that is in use stays too, with a warning.
[CmdletBinding()]
param([Parameter(Mandatory)][string]$AppDir)
$ErrorActionPreference = 'Stop'

function Test-Link($Item) { return [bool]($Item.Attributes -band [IO.FileAttributes]::ReparsePoint) }

$older = Get-ChildItem -LiteralPath $AppDir -Directory -Force |
    Where-Object { $_.Name -cmatch '^data\.old-\d{8}-\d{6}$' } | Sort-Object Name -Descending | Select-Object -Skip 1
foreach ($copy in $older) {
    if (Test-Link $copy) { continue }
    $freed = [long]0
    foreach ($index in Get-ChildItem -LiteralPath $copy.FullName -Directory -Force | Where-Object { $_.Name -like '*.cdx.d' }) {
        if (Test-Link $index) { continue }
        $inside = @(Get-ChildItem -LiteralPath $index.FullName -Force)
        if ($inside | Where-Object { $_.PSIsContainer -or (Test-Link $_) -or $_.Name -cnotin 'data.mdb', 'lock.mdb' }) { continue }
        try {
            foreach ($file in $inside) {
                [IO.File]::Delete($file.FullName)
                $freed += $file.Length
            }
            [IO.Directory]::Delete($index.FullName)   # refuses a folder that is not empty
        } catch { Write-Warning "An old index could not be removed: $($index.FullName). $($_.Exception.Message)" }
    }
    if ($freed) { Write-Host ('Indexes of an older copy removed, {0:N1} MB; its tables are kept: {1}' -f ($freed / 1e6), $copy.FullName) }
}
