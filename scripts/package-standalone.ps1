param(
    [Parameter(Mandatory)][string]$Executable,
    [Parameter(Mandatory)][ValidatePattern('^\d+\.\d+\.\d+(?:-alpha\.\d+)?$')][string]$Version,
    [Parameter(Mandatory)][ValidatePattern('^[a-fA-F0-9]{40}$')][string]$SourceCommit,
    [Parameter(Mandatory)][string]$Output,
    [Parameter(Mandatory)][string]$InnoCompiler
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

$root = Split-Path -Parent $PSScriptRoot
$exePath = (Resolve-Path -LiteralPath $Executable).Path
$compiler = (Resolve-Path -LiteralPath $InnoCompiler).Path
$outputDirectory = (New-Item -ItemType Directory -Path $Output -Force).FullName
$prefix = "Daste-v$Version-standalone"
$setup = Join-Path $outputDirectory "$prefix-setup-x64.exe"
$archive = Join-Path $outputDirectory "$prefix-x64.zip"
$sourceArchive = Join-Path $outputDirectory "$prefix-source.zip"
$checksums = Join-Path $outputDirectory "$prefix-SHA256SUMS.txt"
foreach ($asset in @($setup, $archive, $sourceArchive, $checksums)) {
    if (Test-Path -LiteralPath $asset) { throw "A package already exists at $asset" }
}
$payload = Join-Path $outputDirectory ('package-stage-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $payload | Out-Null
$managed = @('DasteStandalone.exe', 'DasteStandalone-version.txt', 'DasteStandaloneUpdate.ps1', 'LICENSE', 'SOURCE.txt')
try {
    Copy-Item -LiteralPath $exePath -Destination (Join-Path $payload $managed[0])
    Set-Content -LiteralPath (Join-Path $payload $managed[1]) -Value $Version -Encoding Ascii
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot $managed[2]) -Destination $payload
    Copy-Item -LiteralPath (Join-Path $root $managed[3]) -Destination $payload
    @("Source commit $SourceCommit", "https://github.com/davidkane0526/Daste/tree/$SourceCommit") |
        Set-Content -LiteralPath (Join-Path $payload $managed[4]) -Encoding Ascii
    git -C $root archive --format=zip --output=$sourceArchive --prefix=Daste/ $SourceCommit
    if ($LASTEXITCODE -ne 0) { throw 'Source archive failed' }
    & $compiler "/DAppVersion=$Version" "/DPayload=$payload" "/DOutput=$outputDirectory" (Join-Path $root 'installer/DasteStandalone.iss')
    if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $setup -PathType Leaf)) { throw 'Standalone setup compilation failed' }
    Compress-Archive -LiteralPath @($managed | ForEach-Object { Join-Path $payload $_ }) -DestinationPath $archive
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zip = [IO.Compression.ZipFile]::OpenRead($archive)
    try {
        if (@(Compare-Object ($managed | Sort-Object) ($zip.Entries.FullName | Sort-Object)).Count) {
            throw 'Standalone archive content differs from the expected payload'
        }
    } finally { $zip.Dispose() }
    @($setup, $archive, $sourceArchive) | ForEach-Object {
        '{0}  {1}' -f (Get-FileHash -LiteralPath $_ -Algorithm SHA256).Hash.ToLowerInvariant(), (Split-Path -Leaf $_)
    } | Set-Content -LiteralPath $checksums -Encoding Ascii
    Get-Item -LiteralPath $setup, $archive, $sourceArchive, $checksums
} finally {
    foreach ($name in $managed) { Remove-Item -LiteralPath (Join-Path $payload $name) -Force -ErrorAction SilentlyContinue }
    Remove-Item -LiteralPath $payload -Force -ErrorAction SilentlyContinue
}
