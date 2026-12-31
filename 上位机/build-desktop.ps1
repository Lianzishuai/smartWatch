$ErrorActionPreference='Stop'
Set-Location -LiteralPath $PSScriptRoot
$env:DOTNET_CLI_TELEMETRY_OPTOUT='1'
dotnet build Desktop/WatchLink.csproj -c Release --nologo -o WatchLink-1.3
if ($LASTEXITCODE) {throw 'WatchLink build failed'}
Get-Item .\WatchLink-1.3\WatchLink.exe | Select-Object Name,Length,LastWriteTime
