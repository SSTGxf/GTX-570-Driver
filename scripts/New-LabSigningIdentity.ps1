# Run once on a dedicated maintainer signing workstation, not the GPU test PC.
# Does not change machine trust, boot policy, or driver installation.
[CmdletBinding(SupportsShouldProcess)]
param(
    [Parameter(Mandatory=$true)][string]$PublicCertificatePath
)
$ErrorActionPreference='Stop'
$repo='SSTGxf/GTX-570-Driver'
Get-Command gh -ErrorAction Stop | Out-Null
& gh auth status
if($LASTEXITCODE){throw 'Authenticate the GitHub CLI as the repository maintainer first.'}
$existing=@(& gh secret list --repo $repo --json name --jq '.[].name')
if($LASTEXITCODE){throw 'Unable to check repository secret names.'}
if($existing -contains 'FERROX_TEST_PFX_B64' -or $existing -contains 'FERROX_TEST_PFX_PASSWORD'){
    throw 'A signing secret already exists. Refusing to rotate or overwrite it automatically.'
}
$path=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($PublicCertificatePath)
if([IO.Path]::GetExtension($path) -ne '.cer' -or (Test-Path -LiteralPath $path)){
    throw 'Choose a new .cer output path.'
}
if(!$PSCmdlet.ShouldProcess($repo,'Create dedicated lab signing identity and upload two encrypted Actions secrets')){return}
$cert=$null
$bytes=$null
$random=[byte[]]::new(32)
$rng=[Security.Cryptography.RandomNumberGenerator]::Create()
try {
    $rng.GetBytes($random)
    $password=[Convert]::ToBase64String($random)
    $cert=New-SelfSignedCertificate -Type CodeSigningCert -Subject 'CN=Ferrox Development Lab' -CertStoreLocation Cert:\CurrentUser\My -KeyExportPolicy Exportable -KeyLength 3072 -HashAlgorithm SHA256 -NotAfter (Get-Date).AddYears(2)
    $bytes=$cert.Export([Security.Cryptography.X509Certificates.X509ContentType]::Pfx,$password)
    Export-Certificate -Cert $cert -FilePath $path | Out-Null
    # Pass secret values on stdin, never as process arguments or printed output.
    $password | & gh secret set FERROX_TEST_PFX_PASSWORD --repo $repo
    if($LASTEXITCODE){throw 'Password secret upload failed.'}
    [Convert]::ToBase64String($bytes) | & gh secret set FERROX_TEST_PFX_B64 --repo $repo
    if($LASTEXITCODE){throw 'PFX secret upload failed. Review the partially configured secret names before retrying.'}
    Write-Host "Public certificate: $path"
    Write-Host "Thumbprint: $($cert.Thumbprint)"
    Get-FileHash -LiteralPath $path -Algorithm SHA256
    Write-Host 'Dispatch WDK on main with persistent_lab_signing enabled. No local trust was established.'
} finally {
    if($bytes){[Array]::Clear($bytes,0,$bytes.Length)}
    [Array]::Clear($random,0,$random.Length)
    $rng.Dispose()
    if($cert){Remove-Item "Cert:\CurrentUser\My\$($cert.Thumbprint)" -DeleteKey; $cert.Dispose()}
    Remove-Variable password -ErrorAction SilentlyContinue
}
