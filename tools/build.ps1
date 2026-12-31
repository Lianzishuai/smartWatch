param([string]$UV='C:\Keil_v5\UV4\UV4.exe',[switch]$Quick)
$ErrorActionPreference='Stop'
Set-Location (Split-Path $PSScriptRoot -Parent)
New-Item -ItemType Directory -Force -Path Build | Out-Null
$log="Build\keil-"+(Get-Date -Format "yyyyMMdd-HHmmss-fff")+".log"
$action=if($Quick){'-b'}else{'-r'}
$proc=Start-Process -WindowStyle Hidden -WorkingDirectory (Get-Location).Path -FilePath $UV -ArgumentList "$action MDK-ARM\smartWatch.uvprojx -t smartWatch -j0 -o ..\$log" -Wait -PassThru
if(Test-Path $log){Get-Content $log -Tail 7}
if($proc.ExitCode -ne 0 -or !(Select-String -Path $log -Pattern ' 0 Error\(s\), 0 Warning\(s\)' -Quiet)){throw "Build failed or warnings. See $log"}
Copy-Item -LiteralPath MDK-ARM\smartWatch\smartWatch.hex -Destination smartWatch.hex
Get-Item .\smartWatch.hex | Select-Object Name,Length,LastWriteTime
