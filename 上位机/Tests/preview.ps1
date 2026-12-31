$ErrorActionPreference='Stop'
Set-Location -LiteralPath (Split-Path $PSScriptRoot -Parent)
$ref = [Environment]::GetFolderPath('ProgramFilesX86') + '\Reference Assemblies\Microsoft\Framework\.NETFramework\v4.7.2'
$sdk=dotnet --version
Copy-Item -LiteralPath .\WatchLink.exe,.\WatchLink_U575.hex -Destination Build
dotnet "$env:ProgramFiles\dotnet\sdk\$sdk\Roslyn\bincore\csc.dll" /nologo /noconfig /nostdlib "/r:$ref\mscorlib.dll" "/r:$ref\System.dll" "/r:$ref\System.Core.dll" "/r:$ref\System.Xaml.dll" "/r:$ref\WindowsBase.dll" "/r:$ref\PresentationCore.dll" "/r:$ref\PresentationFramework.dll" /r:WatchLink.exe /out:Build/UiTest.exe Tests/UiTest.cs
if($LASTEXITCODE){throw 'UI test build failed'}
Push-Location Build
try {.\UiTest.exe; if($LASTEXITCODE){throw 'UI test failed'}}finally{Pop-Location}
