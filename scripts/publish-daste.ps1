param([Parameter(Mandatory=$true)][string]$VerifiedDirectory)
$ErrorActionPreference='Stop'
if($env:GITHUB_ACTIONS -ne 'true' -or $env:GITHUB_REPOSITORY -ne 'davidkane0526/Daste' -or $env:GITHUB_REF -ne 'refs/heads/main'){throw 'Only fixed main CI may publish'}
$tag='v0.1.0-alpha.191'
$expected=$env:GITHUB_SHA
$main=(& gh api "repos/$env:GITHUB_REPOSITORY/branches/main" --jq .commit.sha).Trim()
if($LASTEXITCODE -or $main -ne $expected -or (& git rev-parse HEAD).Trim() -ne $expected){throw 'main advanced, rerun from verified current source'}
# This is an opt-in manual trial. Never write the automatic-update channel.
function Assert-PreviousChannel {
 $path='ui/daste-release.txt'
 $old=(& gh api "repos/$env:GITHUB_REPOSITORY/contents/$($path)?ref=main" | ConvertFrom-Json)
 if($LASTEXITCODE -or [Text.Encoding]::ASCII.GetString([Convert]::FromBase64String($old.content)).Trim() -ne 'DASTE-STANDALONE 1 190'){throw 'Expected the unchanged Alpha 190 channel'}
}
Assert-PreviousChannel
$refs=(& gh api "repos/$env:GITHUB_REPOSITORY/git/matching-refs/tags/$tag" | ConvertFrom-Json)
if($LASTEXITCODE -or @($refs | Where-Object { $_.ref -eq "refs/tags/$tag" }).Count){throw 'Cannot verify absence of trial tag; never overwrite'}
$out=New-Item -ItemType Directory -Path build/native-release
foreach($name in @('Daste-alpha191-win-x64.zip','Daste-alpha191-setup-x64.exe')){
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
& gh release create $tag @assets --repo $env:GITHUB_REPOSITORY --target $expected --prerelease --latest=false --title 'Daste Alpha 191 (Windows x64, manual trial)' --notes-file docs/RELEASE_ALPHA191.md
if($LASTEXITCODE){throw 'Independent release publication failed'}
# Verify the new prerelease against the exact tested commit and four files.
$actual=(& gh api "repos/$env:GITHUB_REPOSITORY/releases/tags/$tag" | ConvertFrom-Json)
if($LASTEXITCODE -or $actual.draft -or -not $actual.prerelease -or -not $actual.published_at -or $actual.tag_name -ne $tag -or $actual.assets.Count -ne 4){throw 'Release not published'}
foreach($asset in $assets){$name=Split-Path $asset -Leaf;$digest='sha256:'+(Get-FileHash -LiteralPath $asset).Hash.ToLowerInvariant();$found=@($actual.assets | Where-Object {$_.name -eq $name -and $_.state -eq 'uploaded' -and $_.digest -eq $digest -and $_.size -eq (Get-Item $asset).Length});if($found.Count -ne 1){throw "Published asset verification failed: $name"}}
$tagSha=(& gh api "repos/$env:GITHUB_REPOSITORY/git/ref/tags/$tag" --jq .object.sha)
if($LASTEXITCODE -or $tagSha -ne $expected){throw 'Published tag does not match the tested commit'}
Assert-PreviousChannel
Write-Host "Verified manual trial $tag at $expected. Alpha 190 remains the update channel."
