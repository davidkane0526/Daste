# stable: publish the packages only; ui/daste-release.txt is promoted separately.
# beta: publish the packages, then advance ui/daste-beta.txt. Never touches stable.
param([Parameter(Mandatory=$true)][string]$VerifiedDirectory,[ValidateSet('stable','beta')][string]$Channel='stable')
$ErrorActionPreference='Stop'
if($env:GITHUB_ACTIONS -ne 'true' -or $env:GITHUB_REPOSITORY -ne 'davidkane0526/Daste' -or $env:GITHUB_REF -ne 'refs/heads/main'){throw 'Only fixed main CI may publish'}
$tag='v0.1.0-alpha.235'
$version=[int]($tag -split '\.')[-1]
$expected=$env:GITHUB_SHA
$main=(& gh api "repos/$env:GITHUB_REPOSITORY/branches/main" --jq .commit.sha).Trim()
if($LASTEXITCODE -or $main -ne $expected -or (& git rev-parse HEAD).Trim() -ne $expected){throw 'main advanced, rerun from verified current source'}
# Both channels share one increasing version sequence. Neither pointer may move
# while these assets are being published.
function Read-Pointer([string]$Path,[string]$Prefix){
 $file=(& gh api "repos/$env:GITHUB_REPOSITORY/contents/$($Path)?ref=main" | ConvertFrom-Json)
 if($LASTEXITCODE){throw "Cannot read update channel: $Path"}
 $text=[Text.Encoding]::ASCII.GetString([Convert]::FromBase64String($file.content)).Trim()
 if($text -cnotmatch ('\A'+[regex]::Escape($Prefix)+' (0|[1-9][0-9]{0,3})\z')){throw "Malformed update channel: $Path"}
 return [pscustomobject]@{version=[int]$Matches[1];sha=$file.sha}
}
function Read-Channels {
 return [pscustomobject]@{stable=(Read-Pointer 'ui/daste-release.txt' 'DASTE-STANDALONE 1');beta=(Read-Pointer 'ui/daste-beta.txt' 'DASTE-BETA 1')}
}
$before=Read-Channels
if($before.stable.version -lt 1 -or $version -le $before.stable.version -or $version -le $before.beta.version){throw "Alpha $version must be newer than stable $($before.stable.version) and beta $($before.beta.version)"}
function Assert-PreviousChannel {
 $now=Read-Channels
 if($now.stable.sha -cne $before.stable.sha -or $now.beta.sha -cne $before.beta.sha){throw 'An update channel changed during publication'}
}
$refs=(& gh api "repos/$env:GITHUB_REPOSITORY/git/matching-refs/tags/$tag" | ConvertFrom-Json)
if($LASTEXITCODE -or @($refs | Where-Object { $_.ref -eq "refs/tags/$tag" }).Count){throw 'Cannot verify absence of release tag; never overwrite'}
$out=New-Item -ItemType Directory -Path build/native-release
foreach($name in @('Daste-alpha235-win-x64.zip','Daste-alpha235-setup-x64.exe')){
 $files=@(Get-ChildItem -LiteralPath $VerifiedDirectory -Recurse -File -Filter $name)
 $sums=@(Get-ChildItem -LiteralPath $VerifiedDirectory -Recurse -File -Filter "$name.sha256")
 if($files.Count -ne 1 -or $sums.Count -ne 1){throw 'Missing or ambiguous verified files'}
 $hash=(Get-FileHash $files[0].FullName -Algorithm SHA256).Hash.ToLowerInvariant()
 if((Get-Content $sums[0].FullName -Raw).Trim() -ne "$hash  $name"){throw 'Checksum mismatch'}
 Copy-Item $files[0].FullName,$sums[0].FullName $out.FullName
}
# Tie the archive to this run's executable and real live/disabled MCP probes.
$replay='build/replay'
$package=(Get-Content -LiteralPath "$replay/candidate-package.json" -Raw | ConvertFrom-Json)
$archive=Join-Path $out.FullName 'Daste-alpha235-win-x64.zip'
if($package.sha -ne $expected -or $package.zip_sha256 -ne (Get-FileHash -LiteralPath $archive).Hash){throw 'Replay is not for this exact portable package'}
foreach($mode in @('live','disabled')){
 $proof=(Get-Content -LiteralPath "$replay/candidate-mcp-$mode.json" -Raw | ConvertFrom-Json)
 if($proof.sha -ne $expected -or $proof.mode -ne $mode -or $proof.passed -isnot [bool] -or -not $proof.passed){throw "Missing verified MCP $mode replay"}
}
$settings=(Get-Content -LiteralPath "$replay/candidate-mcp-settings.json" -Raw | ConvertFrom-Json)
if($settings.sha -cne $expected){throw 'MCP settings evidence is from a different commit'}
foreach($field in @('tray','category','default_no','live','same_client_revoked','ordinary_restart_off')){
 if($settings.$field -isnot [bool] -or -not $settings.$field){throw "Missing verified MCP setting: $field"}
}
function Assert-McpEvidence([string]$Name,[string[]]$Fields){
 $receipt=Get-Content -LiteralPath "$replay/candidate-mcp-$Name.json" -Raw | ConvertFrom-Json
 if($receipt.sha -cne $expected){throw "MCP evidence from a different source: $Name"}
 foreach($field in $Fields){
  if($receipt.$field -isnot [bool] -or -not $receipt.$field){throw "Unverified MCP evidence: $Name/$field"}
 }
 return $receipt
}
$onboarding=Assert-McpEvidence 'onboarding' @('default_local','http_default_no','stdio_path','stdio_arguments','copy_requires_click','secret_confirmed','history_unchanged','sync_veto','secret_cleared','http_session','http_live','also_stdio_live','activity_label','stop_revoked')
if($onboarding.privacy_markers -ne 4){throw 'Protected copy evidence missing'}
$card=@('native_card','stdio_client','http_client','default_no','decline_sanitized')
$null=Assert-McpEvidence 'selected-text' ($card+@('one_text_exact'))
$null=Assert-McpEvidence 'selected-image' ($card+@('real_png_preview','metadata_stripped','transparent_rgb_discarded'))
$http=Assert-McpEvidence 'http-cards' @('http_text_approved','http_text_denied','http_image_approved','http_image_denied','http_prompt_origin','parallel_stdio','stopped_port_refused','stdio_reenabled')
if($http.protocol -cne '2025-11-25' -or $http.deleted_session -ne 404 -or $http.rotated_credential -ne 401){throw 'HTTP client revocation evidence missing'}
$payload=[IO.Compression.ZipFile]::OpenRead($archive)
try{
 foreach($part in @('Daste-version.txt','source-commit.txt','Daste.exe')){
  $entries=@($payload.Entries | Where-Object {$_.FullName -eq $part})
  if($entries.Count -ne 1){throw "Missing or duplicate release component: $part"}
  $stream=$entries[0].Open()
  try{
   if($part -eq 'Daste.exe'){
    if($package.exe_sha256 -ne (Get-FileHash -InputStream $stream -Algorithm SHA256).Hash){throw 'Replay binary differs from release'}
   }else{
    if($entries[0].Length -gt 64){throw 'Invalid version or source marker'}
    $reader=[IO.StreamReader]::new($stream)
    try{$value=$reader.ReadToEnd().Trim()}finally{$reader.Dispose()}
    $required=if($part -eq 'Daste-version.txt'){'DASTE-STANDALONE 235'}else{$expected}
    if($value -cne $required){throw 'Archive does not match the tested release source/version'}
   }
  }finally{$stream.Dispose()}
 }
}finally{$payload.Dispose()}
& gh release view $tag --repo $env:GITHUB_REPOSITORY *> $null
if($LASTEXITCODE -eq 0){throw 'Release already exists; never overwrite'}
$assets=@(Get-ChildItem $out.FullName -File | ForEach-Object FullName)
if($assets.Count -ne 4){throw 'Only two packages and their two checksum files may be published'}
$verified=@{}
foreach($asset in $assets){
 $verified[$asset]=(Get-FileHash -LiteralPath $asset -Algorithm SHA256).Hash.ToLowerInvariant()
 Write-Host "Staging $(Split-Path $asset -Leaf) SHA256 $($verified[$asset])"
}
Assert-PreviousChannel
# refresh_release_index.py reads the Beta title and drops it on promotion.
$title=if($Channel -eq 'beta'){'Daste Alpha 235 Beta (Windows x64)'}else{'Daste Alpha 235 (Windows x64)'}
& gh release create $tag @assets --repo $env:GITHUB_REPOSITORY --target $expected --prerelease --latest=false --title $title --notes-file docs/RELEASE_ALPHA235.md
if($LASTEXITCODE){throw 'Independent release publication failed'}
# Verify the new prerelease against the exact tested commit and four files.
$actual=(& gh api "repos/$env:GITHUB_REPOSITORY/releases/tags/$tag" | ConvertFrom-Json)
if($LASTEXITCODE -or $actual.draft -or -not $actual.prerelease -or -not $actual.published_at -or $actual.tag_name -ne $tag -or $actual.assets.Count -ne 4){throw 'Release not published'}
foreach($asset in $assets){$name=Split-Path $asset -Leaf;$digest='sha256:'+$verified[$asset];$found=@($actual.assets | Where-Object {$_.name -eq $name -and $_.state -eq 'uploaded' -and $_.digest -eq $digest -and $_.size -eq (Get-Item $asset).Length});if($found.Count -ne 1){throw "Published asset verification failed: $name"}}
$tagSha=(& gh api "repos/$env:GITHUB_REPOSITORY/git/ref/tags/$tag" --jq .object.sha)
if($LASTEXITCODE -or $tagSha -ne $expected){throw 'Published tag does not match the tested commit'}
Assert-PreviousChannel
if($Channel -eq 'stable'){
 Write-Host "Verified $tag at $expected. Alpha $($before.stable.version) to $version live-updater validation is required before channel promotion."
 return
}
# The previous blob SHA makes this a compare-and-swap; a concurrent change fails.
$body=@{message="Advertise Alpha $version on the beta update channel";content=[Convert]::ToBase64String([Text.Encoding]::ASCII.GetBytes("DASTE-BETA 1 $version"+[char]10));sha=$before.beta.sha;branch='main'} | ConvertTo-Json -Compress
$body | & gh api --method PUT "repos/$env:GITHUB_REPOSITORY/contents/ui/daste-beta.txt" --input - | Out-Null
if($LASTEXITCODE){throw 'Release published, but the beta channel was not advanced'}
if((Read-Pointer 'ui/daste-beta.txt' 'DASTE-BETA 1').version -ne $version){throw 'Beta channel verification failed'}
& python scripts/refresh_release_index.py --published-tag $tag
if($LASTEXITCODE){throw 'Beta published and advertised; rerun Refresh release index'}
Write-Host "Alpha $version is live on the beta channel; stable remains Alpha $($before.stable.version)."
