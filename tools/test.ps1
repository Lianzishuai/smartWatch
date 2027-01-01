param([string]$WatchLink = "$PSScriptRoot/../上位机")
$ErrorActionPreference='Stop'
Set-Location -LiteralPath "$PSScriptRoot/.."
python -X utf8 tools/verify_firmware.py
if($LASTEXITCODE){throw 'Firmware verification failed'}
gcc -std=c11 -Wall -Werror -ITests/guard Tests/guard/check.c -o Build/guard_check.exe
if($LASTEXITCODE){throw 'Guard test build failed'}
& ./Build/guard_check.exe
if($LASTEXITCODE){throw 'Guard checks failed'}
gcc -std=c11 -Wall -Werror -DUI_HOST_TEST -ITests -IApp/BSP -IApp/Services -IApp/Model -IApp/Sensors Tests/i2c/check.c -o Build/i2c_check.exe
if($LASTEXITCODE){throw 'I2C test build failed'}
& ./Build/i2c_check.exe
if($LASTEXITCODE){throw 'I2C checks failed'}
python -X utf8 tools/host_build.py
if($LASTEXITCODE){throw 'Host GCC build failed'}
$ref = [Environment]::GetFolderPath('ProgramFilesX86') + '\Reference Assemblies\Microsoft\Framework\.NETFramework\v4.7.2'
$sdk = dotnet --version
dotnet "$env:ProgramFiles\dotnet\sdk\$sdk\Roslyn\bincore\csc.dll" /nologo /noconfig /nostdlib "/r:$ref\mscorlib.dll" "/r:$ref\System.dll" "/r:$ref\System.Core.dll" /out:Build/host/Protocol.exe Tests/Protocol.cs "$WatchLink/Desktop/Mirror.cs" "$WatchLink/Desktop/Programmer.cs"
if($LASTEXITCODE){throw 'Desktop test build failed'}
Push-Location Build/host
try {
    .\Protocol.exe 2>&1 | Tee-Object -FilePath protocol.log
    if($LASTEXITCODE){throw 'Protocol test failed'}
} finally {Pop-Location}
