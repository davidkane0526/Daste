param([switch]$SelfTest)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Get-ReleaseVersion([string]$Value) {
    if ($Value -notmatch '^v?(\d+\.\d+\.\d+)(?:-alpha\.\d+)?$') { return $null }
    [pscustomobject]@{
        Number = [version]$Matches[1]
        IsPreview = $Value.Contains('-alpha.')
    }
}

function Select-StandaloneAsset($Release, [string]$Current) {
    $candidate = Get-ReleaseVersion $Release.tag_name
    $installed = Get-ReleaseVersion $Current
    if (!$candidate -or !$installed -or $candidate.IsPreview -or $Release.draft -or $Release.prerelease) { return $null }
    if ($candidate.Number -lt $installed.Number -or
        ($candidate.Number -eq $installed.Number -and !$installed.IsPreview)) { return $null }
    $tag = "v$($candidate.Number)"
    if ($Release.tag_name -cne $tag) { return $null }
    $name = "Daste-$tag-standalone-setup-x64.exe"
    $url = "https://github.com/davidkane0526/Daste/releases/download/$tag/$name"
    $assets = @($Release.assets | Where-Object { $_.name -ceq $name })
    if ($assets.Count -ne 1) { return $null }
    $asset = $assets[0]
    if ($asset.browser_download_url -cne $url -or $asset.digest -notmatch '^sha256:[a-fA-F0-9]{64}$' -or
        [long]$asset.size -le 0 -or [long]$asset.size -gt 100MB) { return $null }
    return $asset
}

function Get-VerifiedSigner([string]$Path) {
    $signature = Get-AuthenticodeSignature -LiteralPath $Path
    if ($signature.Status -ne 'Valid' -or !$signature.SignerCertificate) { return $null }
    return $signature.SignerCertificate.Thumbprint
}

if ($SelfTest) {
    $release = [pscustomobject]@{
        tag_name = 'v1.0.0'; draft = $false; prerelease = $false
        assets = @([pscustomobject]@{
            name = 'Daste-v1.0.0-standalone-setup-x64.exe'
            browser_download_url = 'https://github.com/davidkane0526/Daste/releases/download/v1.0.0/Daste-v1.0.0-standalone-setup-x64.exe'
            digest = 'sha256:' + ('a' * 64); size = 100
        })
    }
    if (!(Select-StandaloneAsset $release '1.0.0-alpha.142')) { throw 'Stable upgrade rejected' }
    if (Select-StandaloneAsset $release '1.0.0') { throw 'Same-version install accepted' }
    if (Select-StandaloneAsset $release '1.0.1') { throw 'Downgrade accepted' }
    $release.prerelease = $true
    if (Select-StandaloneAsset $release '0.1.0-alpha.141') { throw 'Prerelease accepted' }
    $release.prerelease = $false
    $release.assets[0].browser_download_url = 'https://example.com/setup.exe'
    if (Select-StandaloneAsset $release '0.1.0-alpha.141') { throw 'Other repository accepted' }
    Write-Output 'PASS: standalone release update selection'
    return
}

Add-Type -AssemblyName System.Windows.Forms
function Show-Notice([string]$Text) {
    [void][Windows.Forms.MessageBox]::Show($Text, 'Daste Standalone', 'OK', 'Information')
}

$mutex = New-Object Threading.Mutex($false, 'Local\Daste.Standalone.Update')
$acquired = $false
$temporary = $null
try {
    $acquired = $mutex.WaitOne(0)
    if (!$acquired) { return }

    $program = Join-Path $PSScriptRoot 'DasteStandalone.exe'
    $versionFile = Join-Path $PSScriptRoot 'DasteStandalone-version.txt'
    $key = Get-Item -LiteralPath 'HKCU:\Software\Daste\Standalone' -ErrorAction SilentlyContinue
    $registration = if ($key) { $key.GetValue('InstallPath') }
    if (!$registration -or ![string]::Equals($registration.TrimEnd('\'), $PSScriptRoot.TrimEnd('\'), 'OrdinalIgnoreCase')) {
        Show-Notice 'Open the Daste Releases page to update this copy manually.'
        return
    }
    $publisher = Get-VerifiedSigner $program
    if (!$publisher) {
        Show-Notice 'This build has no verified publisher signature. Install a signed release before using in-app updates.'
        return
    }
    $current = (Get-Content -LiteralPath $versionFile -Raw).Trim()
    $headers = @{ 'User-Agent' = 'Daste-Standalone-Updater'; Accept = 'application/vnd.github+json' }
    $release = Invoke-RestMethod -Uri 'https://api.github.com/repos/davidkane0526/Daste/releases/latest' -Headers $headers -TimeoutSec 20
    $asset = Select-StandaloneAsset $release $current
    if (!$asset) { Show-Notice 'No newer stable standalone installation package is available.'; return }
    if ([Windows.Forms.MessageBox]::Show("Install Daste $($release.tag_name)?", 'Daste Standalone', 'YesNo', 'Question', 'Button2') -ne 'Yes') { return }

    $temporary = Join-Path ([IO.Path]::GetTempPath()) ('Daste-update-' + [Guid]::NewGuid().ToString('N') + '.exe')
    Invoke-WebRequest -Uri $asset.browser_download_url -OutFile $temporary -UseBasicParsing -TimeoutSec 120
    $hash = (Get-FileHash -LiteralPath $temporary -Algorithm SHA256).Hash
    if ((Get-Item -LiteralPath $temporary).Length -ne [long]$asset.size -or
        $asset.digest -ine "sha256:$hash" -or (Get-VerifiedSigner $temporary) -cne $publisher) {
        throw 'The update failed size, checksum, or publisher verification.'
    }
    $installer = Start-Process -FilePath $temporary -Wait -PassThru
    if ($installer.ExitCode) { Show-Notice "Setup returned exit code $($installer.ExitCode)." }
} catch {
    Show-Notice ("The update check could not complete. " + $_.Exception.GetBaseException().Message)
} finally {
    if ($temporary -and (Test-Path -LiteralPath $temporary)) { Remove-Item -LiteralPath $temporary -Force }
    if ($acquired) { $mutex.ReleaseMutex() }
    $mutex.Dispose()
}
