# Run with PowerShell 7 on the machine holding the maintainer's release key.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Setup,
    [Parameter(Mandatory)][ValidatePattern('^v\d+\.\d+\.\d+(-(rc|dev|beta|lab)(\.\d+)?)?$')][string]$Tag,
    [Parameter(Mandatory)][ValidatePattern('^\d+\.\d+\.\d+\.\d+$')][string]$Driver,
    [Parameter(Mandatory)][string]$Thumbprint,
    [ValidateSet('1081','1086')][string]$Device = '1081',
    [ValidatePattern('^[a-fA-F0-9]{8}$')][string]$Subsystem,
    [int]$MinBuild = 19041
)
$ErrorActionPreference = 'Stop'
$package = Get-Item -LiteralPath $Setup
if ($package.Name -cne 'FerroxSetup.exe') { throw 'Expected FerroxSetup.exe' }
$cert = Get-Item -LiteralPath "Cert:\CurrentUser\My\$Thumbprint"
$key = [Security.Cryptography.X509Certificates.RSACertificateExtensions]::GetRSAPrivateKey($cert)
if (!$key -or $key.KeySize -lt 2048) { throw 'An RSA signing key of at least 2048 bits is required.' }
try {
    $channel = switch -Regex ($Tag) {
        '-lab' { 'Laboratory' }
        '-beta' { 'Beta' }
        '-(dev|rc)' { 'Developer' }
        default { 'Stable' }
    }
    $manifest = [ordered]@{
        Tag = $Tag
        Channel = $channel
        Driver = $Driver
        Device = $Device
        Subsystem = $Subsystem
        MinBuild = $MinBuild
        Size = $package.Length
        Sha256 = (Get-FileHash -LiteralPath $package.FullName -Algorithm SHA256).Hash
    }
    $bytes = [Text.Encoding]::UTF8.GetBytes(($manifest | ConvertTo-Json -Compress))
    $signature = $key.SignData($bytes, [Security.Cryptography.HashAlgorithmName]::SHA256,
        [Security.Cryptography.RSASignaturePadding]::Pkcs1)
    [IO.File]::WriteAllBytes((Join-Path $package.DirectoryName 'ferrox.json'),$bytes)
    [IO.File]::WriteAllBytes((Join-Path $package.DirectoryName 'ferrox.sig'),$signature)
    [IO.File]::WriteAllBytes((Join-Path $package.DirectoryName 'release.cer'),$cert.RawData)
    Get-FileHash -LiteralPath (Join-Path $package.DirectoryName 'release.cer') -Algorithm SHA256
} finally { $key.Dispose() }
