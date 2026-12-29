# Run from a clean build or CI workspace after build.cmd.
$ErrorActionPreference='Stop'
$project=Split-Path $PSScriptRoot
$dir=Join-Path $project ('build/package test '+[guid]::NewGuid().ToString('N'))
$runner=Join-Path $dir 'test runner'
[IO.Directory]::CreateDirectory($runner)|Out-Null
[IO.File]::WriteAllText("$runner/vise_core.dll",'test fixture')
Expand-Archive -LiteralPath "$project/dist/SuperPowers-0.5.4-win64.zip" -DestinationPath "$dir/package"
$installer=Join-Path $dir 'package/install.ps1'
$plugin=Join-Path $runner 'plugins/SuperPowers.asi'
$settings=Join-Path $runner 'plugins/SuperPowers/settings.ini'
function Invoke-SuperPowersTestInstall([switch]$Disable) {
    $options=@()
    if($Disable){$options+='-Disable'}
    & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $installer -Target $runner @options
    if($LASTEXITCODE){throw 'Installer failed'}
}
Invoke-SuperPowersTestInstall
$expected=(Get-FileHash -LiteralPath "$project/build/Release/SuperPowers.asi").Hash
if((Get-FileHash -LiteralPath $plugin).Hash -ne $expected){throw 'Installed plugin does not match build'}
[IO.File]::AppendAllText($settings,"; custom setting")
$custom=(Get-FileHash -LiteralPath $settings).Hash
Invoke-SuperPowersTestInstall
[IO.File]::WriteAllText($plugin,'old version fixture')
Invoke-SuperPowersTestInstall
$backups=@(Get-ChildItem -LiteralPath "$runner/plugins/SuperPowers" -Filter 'previous-*.bak')
if($backups.Count -ne 1 -or [IO.File]::ReadAllText($backups[0].FullName) -ne 'old version fixture'){throw 'Upgrade backup failed'}
if((Get-FileHash -LiteralPath $plugin).Hash -ne $expected){throw 'Upgrade failed'}
Invoke-SuperPowersTestInstall -Disable
if(Test-Path -LiteralPath $plugin){throw 'Disable failed'}
Invoke-SuperPowersTestInstall
if((Get-FileHash -LiteralPath $settings).Hash -ne $custom){throw 'Settings lost'}
if((Get-FileHash -LiteralPath $plugin).Hash -ne $expected){throw 'Reinstall failed'}
Write-Host 'PASS: package extraction, install, preserved settings, upgrade backup, disable and reinstall.'
# Exercise the actual public ZIP, including first launch and a second extraction.
$drop=Join-Path $project 'dist/SuperPowers-0.5.4-VODKA.zip'
$public=Join-Path $dir 'VODKA plugins'
Expand-Archive -LiteralPath $drop -DestinationPath $public
$homeDir=Join-Path $public 'plugins'
if(Get-ChildItem -LiteralPath $homeDir -Recurse -Filter '*.ini'){throw 'Public ZIP must not contain settings'}
if((Get-FileHash "$homeDir/SuperPowers.asi").Hash -ne $expected){throw 'Public ASI mismatch'}
Copy-Item "$project/build/Release/host_test.exe" -Destination $homeDir
Push-Location $homeDir
try {
 & "$homeDir/host_test.exe"
 if($LASTEXITCODE){throw 'First launch failed'}
 foreach($name in 'settings.ini','keybinds.ini','wheel.ini'){
  if(!(Test-Path "SuperPowers/$name")){throw "Missing $name"}
 }
 $file=Join-Path $homeDir 'SuperPowers/settings.ini'
 [IO.File]::AppendAllText($file,"; preserved")
 $before=(Get-FileHash $file).Hash
 Expand-Archive -LiteralPath $drop -DestinationPath $public -Force
 & "$homeDir/host_test.exe"
 if($LASTEXITCODE -or (Get-FileHash $file).Hash -ne $before){throw 'Upgrade failed'}
 Write-Host 'PASS: public VODKA ZIP, first boot defaults and upgrade.'
}finally{Pop-Location}
