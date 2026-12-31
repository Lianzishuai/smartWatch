param([string]$UiTest="$PSScriptRoot\..\..\Freertos\Demo\Test_Demo\UI_Test")
$ErrorActionPreference='Stop'
Set-Location -LiteralPath "$PSScriptRoot\.."
$ref = [Environment]::GetFolderPath('ProgramFilesX86') + '\Reference Assemblies\Microsoft\Framework\.NETFramework\v4.7.2'
$sdk=dotnet --version
$dir='Build\ResourcesTest'
New-Item -ItemType Directory -Force -Path $dir | Out-Null
Copy-Item -LiteralPath .\WatchLink-1.2\WatchLink.exe,.\WatchLink-1.2\UI_Test.hex,"$UiTest\Build\host\first.bin","$UiTest\Build\host\memory.bin","$UiTest\Build\host\cpu.bin" -Destination $dir
dotnet "$env:ProgramFiles\dotnet\sdk\$sdk\Roslyn\bincore\csc.dll" /nologo /noconfig /nostdlib "/r:$ref\mscorlib.dll" "/r:$ref\System.dll" "/r:$ref\System.Core.dll" "/r:$ref\System.Xaml.dll" "/r:$ref\WindowsBase.dll" "/r:$ref\PresentationCore.dll" "/r:$ref\PresentationFramework.dll" "/r:$dir\WatchLink.exe" "/out:$dir\ResourcesPreview.exe" Tests/ResourcesPreview.cs
if($LASTEXITCODE){throw 'UI test build failed'}
Push-Location $dir
try {
  .\ResourcesPreview.exe | Tee-Object -FilePath ui.log
  if($LASTEXITCODE){throw 'UI test failed'}
}finally{Pop-Location}
