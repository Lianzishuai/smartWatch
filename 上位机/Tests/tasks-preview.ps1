param([string]$UiTest="$PSScriptRoot\..\..\..\Test_Demo\UI_Test")
$ErrorActionPreference='Stop'
Set-Location -LiteralPath "$PSScriptRoot\.."
$ref = [Environment]::GetFolderPath('ProgramFilesX86') + '\Reference Assemblies\Microsoft\Framework\.NETFramework\v4.7.2'
$sdk=dotnet --version
$dir='Build\TasksTest'
New-Item -ItemType Directory -Force -Path $dir | Out-Null
Copy-Item -LiteralPath .\WatchLink-1.3\WatchLink.exe,..\smartWatch.hex,..\Build\host\monitorBase.task,..\Build\host\monitorLive.task,"$UiTest\Build\host\first.bin","$UiTest\Build\host\memory.bin","$UiTest\Build\host\cpu.bin" -Destination $dir
Copy-Item -Path "../Build/host/guard*.task" -Destination $dir
Copy-Item -Path "$UiTest\Build\host\*.task" -Destination $dir
dotnet "$env:ProgramFiles\dotnet\sdk\$sdk\Roslyn\bincore\csc.dll" /nologo /noconfig /nostdlib "/r:$ref\mscorlib.dll" "/r:$ref\System.dll" "/r:$ref\System.Core.dll" "/r:$ref\System.Xaml.dll" "/r:$ref\WindowsBase.dll" "/r:$ref\PresentationCore.dll" "/r:$ref\PresentationFramework.dll" "/r:$dir\WatchLink.exe" "/out:$dir\TasksPreview.exe" Tests/TasksPreview.cs
if($LASTEXITCODE){throw 'UI test build failed'}
Push-Location $dir
try {
  .\TasksPreview.exe | Tee-Object -FilePath ui.log
  if($LASTEXITCODE){throw 'UI test failed'}
}finally{Pop-Location}
