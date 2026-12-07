# Disposable test certificates only. No trust-root installation or production profile access.
param([Parameter(Mandatory=$true)][string]$Executable, [string]$MigrationDirectory = "")
$ErrorActionPreference = 'Stop'
$prefix = 'tls-fixture-' + [Guid]::NewGuid().ToString('N')
$ids = @("$prefix-a", "$prefix-b")
$subjects = @($ids | ForEach-Object { "CN=Daste-$_" })
 $fixtureDir = $null
try {
    $a = & "$PSScriptRoot/new-daste-certificate.ps1" -DeviceId $ids[0]
    $b = & "$PSScriptRoot/new-daste-certificate.ps1" -DeviceId $ids[1]
    if (!$a.CertificatePin -or !$b.CertificatePin) { throw 'Test certificate provisioning failed' }
    if ($MigrationDirectory) {
        $fixtureDir = Join-Path ([System.IO.Path]::GetTempPath()) $prefix
        New-Item -ItemType Directory -Path $fixtureDir -ErrorAction Stop | Out-Null
        & $Executable $a.CertificatePin $b.CertificatePin $MigrationDirectory $fixtureDir
    } else {
        & $Executable $a.CertificatePin $b.CertificatePin
    }
    if ($LASTEXITCODE -ne 0) { throw "TLS integration test failed ($LASTEXITCODE)" }
} finally {
    if ($fixtureDir -and (Test-Path -LiteralPath $fixtureDir)) { Remove-Item -LiteralPath $fixtureDir -Recurse -Force -ErrorAction Continue }
    # Remove only certificates with this run's random subject, including their private keys.
    Get-ChildItem Cert:\CurrentUser\My | Where-Object { $subjects -contains $_.Subject } | ForEach-Object {
        Remove-Item -LiteralPath $_.PSPath -DeleteKey -ErrorAction Stop
    }
}
