# New-SnowflakeDsn.ps1 -- make the Windows user DSN x64base_snowflake for the Snowflake test kit.
#   pwsh -NoProfile -File D:\code\ccode\tools\odbc\snowflake\New-SnowflakeDsn.ps1 -Account MYORG-MYACCOUNT
# -Account is <organization>-<account>, the result of step 8 of snowflake_account_setup.sql.
# The DSN holds names only: no password and no token (those go in with ODBC CRED SET).
# Remove it with: Remove-OdbcDsn -Name x64base_snowflake -DsnType User -Platform 64-bit
# Run it again to point the DSN at another account. No administrator rights needed.
param(
    [Parameter(Mandatory)][ValidatePattern('^[A-Za-z0-9_]+-[A-Za-z0-9_-]+$')][string]$Account,
    [string]$User = 'X64BASE_SVC'
)
$ErrorActionPreference = 'Stop'
# The plain pwsh command may be a 32-bit PowerShell; the DSN is for the 64-bit driver.
if ([Environment]::Is64BitOperatingSystem -and -not [Environment]::Is64BitProcess) {
    $pwsh64 = Join-Path $env:ProgramW6432 'PowerShell\7\pwsh.exe'
    if (-not (Test-Path -LiteralPath $pwsh64)) { throw 'Run this in a 64-bit PowerShell.' }
    & $pwsh64 -NoProfile -File $PSCommandPath -Account $Account -User $User
    exit $LASTEXITCODE
}
$name = 'x64base_snowflake'
$driver = 'Snowflake ODBC'
if (-not (Get-OdbcDriver -Name $driver -Platform 64-bit -ErrorAction SilentlyContinue)) {
    throw "The 64-bit driver '$driver' is not installed on this computer."
}
# Snowflake host names take hyphens where the account name has underscores.
$hostPart = $Account.ToLowerInvariant().Replace('_', '-')
$values = @(
    "Server=$hostPart.snowflakecomputing.com",
    "UID=$User",
    'Database=SNOWFLAKE_SAMPLE_DATA',
    'Schema=TPCH_SF1',
    'Warehouse=X64BASE_WH',
    'Role=X64BASE_READER'
)
if (Get-OdbcDsn -Name $name -DsnType User -Platform 64-bit -ErrorAction SilentlyContinue) {
    Remove-OdbcDsn -Name $name -DsnType User -Platform 64-bit
}
Add-OdbcDsn -Name $name -DriverName $driver -DsnType User -Platform 64-bit -SetPropertyValue $values
Get-OdbcDsn -Name $name -DsnType User -Platform 64-bit | Format-List Name, DriverName, Platform, Attribute
Write-Host "DSN $name is ready. It holds no password."
