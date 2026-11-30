# Explicit opt-in provisioning; no trust-root installation, network activity or key export.
[CmdletBinding(SupportsShouldProcess=$true)]
param([Parameter(Mandatory=$true)][ValidatePattern('^[A-Za-z0-9_-]{1,64}$')][string]$DeviceId)
$ErrorActionPreference = 'Stop'
$subject = "CN=Daste-$DeviceId"
$existing = Get-ChildItem Cert:\CurrentUser\My | Where-Object { $_.Subject -eq $subject }
if ($existing) { throw 'Identity already exists. Rotation must be explicit; no overwrite.' }
if ($PSCmdlet.ShouldProcess($subject,'Create non-exportable current-user test identity')) {
    $cert = New-SelfSignedCertificate -Type Custom -Subject $subject -CertStoreLocation 'Cert:\CurrentUser\My' -Provider 'Microsoft Software Key Storage Provider' -KeyAlgorithm RSA -KeyLength 2048 -KeyExportPolicy NonExportable -HashAlgorithm SHA256 -KeyUsage DigitalSignature,KeyEncipherment -TextExtension @('2.5.29.37={text}1.3.6.1.5.5.7.3.1,1.3.6.1.5.5.7.3.2') -NotAfter (Get-Date).AddYears(1)
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try { $pin = ([System.BitConverter]::ToString($sha.ComputeHash($cert.RawData))).Replace('-','').ToLowerInvariant() } finally { $sha.Dispose() }
    [PSCustomObject]@{DeviceId=$DeviceId;CertificatePin=$pin;StoreThumbprint=$cert.Thumbprint;Expires=$cert.NotAfter;Store='CurrentUser/My'}
}
