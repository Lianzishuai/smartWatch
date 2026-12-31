param([string]$UV = 'C:\Keil_v5\UV4\UV4.exe', [switch]$Quick)
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
New-Item -ItemType Directory -Force -Path Build | Out-Null
$action = if ($Quick) {'-b'} else {'-r'}
$log = 'Build\keil-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + '.txt'
$exe = Start-Process -FilePath $UV -WindowStyle Hidden -WorkingDirectory $PSScriptRoot -ArgumentList "$action Firmware\MDK-ARM\smartWatch.uvprojx -t smartWatch -j0 -o ..\..\$log" -Wait -PassThru
if (Test-Path -LiteralPath $log) {Get-Content -LiteralPath $log -Tail 14}
if ($exe.ExitCode -gt 1 -or !(Test-Path -LiteralPath $log) -or !(Select-String -Path $log -Pattern ' 0 Error\(s\)' -Quiet)) {
    throw "Keil failed, exit $($exe.ExitCode). Check $log."
}
Copy-Item -LiteralPath Firmware\MDK-ARM\smartWatch\smartWatch.hex -Destination WatchLink_U575.hex
Get-Item WatchLink_U575.hex | Select-Object Name,Length,LastWriteTime
