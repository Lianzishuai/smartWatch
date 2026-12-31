$ErrorActionPreference='Stop'
Set-Location -LiteralPath $PSScriptRoot
New-Item -ItemType Directory -Force -Path Build | Out-Null
python Tests/build-mock.py
if($LASTEXITCODE){throw 'GCC build failed'}
$ref = [Environment]::GetFolderPath('ProgramFilesX86') + '\Reference Assemblies\Microsoft\Framework\.NETFramework\v4.7.2'
$sdk = (dotnet --version)
dotnet "$env:ProgramFiles\dotnet\sdk\$sdk\Roslyn\bincore\csc.dll" /nologo /noconfig /nostdlib "/r:$ref\mscorlib.dll" "/r:$ref\System.dll" "/r:$ref\System.Core.dll" /out:Build/Protocol.exe Tests/Protocol.cs Desktop/Mirror.cs Desktop/Programmer.cs
if($LASTEXITCODE){throw 'Test build failed'}
Push-Location Build
try {
  .\Protocol.exe 2>&1 | Tee-Object -FilePath protocol.log
  if($LASTEXITCODE){throw 'Protocol test failed'}
} finally {Pop-Location}
