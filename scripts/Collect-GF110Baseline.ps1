# Read-only Windows inventory, while the original driver remains installed.
# Does not bind, stage, alter clocks, write registers or change trust.
[CmdletBinding()]
param([string]$OutputPath = (Join-Path (Get-Location) 'ferrox-baseline.json'))
$ErrorActionPreference='Stop'
function Read-Property([string]$Id,[string]$Key) {
    try { (Get-PnpDeviceProperty -InstanceId $Id -KeyName $Key -ErrorAction Stop).Data }
    catch { $null }
}
$devices=@(Get-PnpDevice -PresentOnly -Class Display | Where-Object InstanceId -Match '^PCI\\VEN_10DE&DEV_(1081|1086)&')
$rows=@(foreach($device in $devices) {
    $id=$device.InstanceId
    $row=[ordered]@{Name=$device.FriendlyName;Status=[string]$device.Status}
    foreach($key in @('HardwareIds','DriverProvider','DriverVersion','DriverInfPath','ProblemCode','LocationInfo')) {
        $row[$key]=Read-Property $id "DEVPKEY_Device_$key"
    }
    foreach($key in @('CurrentLinkSpeed','CurrentLinkWidth','MaxLinkSpeed','MaxLinkWidth')) {
        $row[$key]=Read-Property $id "DEVPKEY_PciDevice_$key"
    }
    [pscustomobject]$row
})
$report=[ordered]@{Schema=1;CapturedUtc=[DateTime]::UtcNow.ToString('o');Source='Windows PnP properties, original-driver baseline; missing fields are null';TargetCount=$rows.Count;Devices=$rows}
$report | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $OutputPath -Encoding UTF8
Write-Host "Baseline report: $OutputPath"
if($rows.Count -ne 1){Write-Warning 'Expected one present GTX 570 candidate; report is not a qualified baseline.'}
$rows | Format-List
