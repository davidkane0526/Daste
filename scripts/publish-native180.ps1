param([Parameter(Mandatory=$true)][string]$VerifiedDirectory)
$ErrorActionPreference='Stop'
if($env:GITHUB_ACTIONS -ne 'true' -or $env:GITHUB_REPOSITORY -ne 'davidkane0526/Daste' -or $env:GITHUB_REF -ne 'refs/heads/main'){throw 'Only fixed main CI may publish'}
$tag='v0.1.0-alpha.180'
$expected=$env:GITHUB_SHA
$main=(& gh api "repos/$env:GITHUB_REPOSITORY/branches/main" --jq .commit.sha).Trim()
if($LASTEXITCODE -or $main -ne $expected -or (& git rev-parse HEAD).Trim() -ne $expected){throw 'main advanced, rerun from verified current source'}
$out=New-Item -ItemType Directory -Path build/native-release
foreach($name in @('DasteNative-alpha180-win-x64.zip','DasteNative-alpha180-setup-x64.exe')){
 $files=@(Get-ChildItem -LiteralPath $VerifiedDirectory -Recurse -File -Filter $name)
 $sums=@(Get-ChildItem -LiteralPath $VerifiedDirectory -Recurse -File -Filter "$name.sha256")
 if($files.Count -ne 1 -or $sums.Count -ne 1){throw 'Missing or ambiguous verified files'}
 $hash=(Get-FileHash $files[0].FullName -Algorithm SHA256).Hash.ToLowerInvariant()
 if((Get-Content $sums[0].FullName -Raw).Trim() -ne "$hash  $name"){throw 'Checksum mismatch'}
 Copy-Item $files[0].FullName,$sums[0].FullName $out.FullName
}
& gh release view $tag --repo $env:GITHUB_REPOSITORY *> $null
if($LASTEXITCODE -eq 0){throw 'Release already exists; never overwrite'}
$assets=@(Get-ChildItem $out.FullName -File | ForEach-Object FullName)
& gh release create $tag @assets --repo $env:GITHUB_REPOSITORY --target $expected --prerelease --latest=false --title 'Daste Native Alpha 180 (Windows x64, Desktop Acrylic)' --notes-file docs/RELEASE_ALPHA180_NATIVE.md
if($LASTEXITCODE){throw 'Independent release publication failed'}
# Advertise only an actually published verified release.
$actual=(& gh api "repos/$env:GITHUB_REPOSITORY/releases/tags/$tag" | ConvertFrom-Json)
if($LASTEXITCODE -or $actual.draft -or -not $actual.published_at){throw 'Release not published'}
foreach($asset in $assets){$name=Split-Path $asset -Leaf;$found=@($actual.assets | Where-Object {$_.name -eq $name -and $_.state -eq 'uploaded' -and $_.size -eq (Get-Item $asset).Length});if($found.Count -ne 1){throw "Published asset verification failed: $name"}}
$path='ui/standalone-release.txt'
$old=(& gh api "repos/$env:GITHUB_REPOSITORY/contents/$($path)?ref=main" | ConvertFrom-Json)
if($LASTEXITCODE){throw 'Release published; channel read failed'}
$prior=[Text.Encoding]::ASCII.GetString([Convert]::FromBase64String($old.content)).Trim()
if($prior -ne 'DASTE-STANDALONE 1 174'){throw 'Refusing to replace an existing standalone channel pointer'}
$body=@{message='Advertise verified standalone Alpha 180';content=[Convert]::ToBase64String([Text.Encoding]::ASCII.GetBytes("DASTE-STANDALONE 1 180"+[char]10));sha=$old.sha;branch='main'} | ConvertTo-Json -Compress
$body | gh api --method PUT "repos/$env:GITHUB_REPOSITORY/contents/$path" --input -
if($LASTEXITCODE){throw 'Release published; independent channel update failed'}
