param([Parameter(Mandatory=$true)][string]$Target,[switch]$Disable)
$ErrorActionPreference='Stop'
$targetPath=(Resolve-Path -LiteralPath $Target).Path
if(!(Test-Path -LiteralPath "$targetPath/vise_core.dll")){throw 'Select the VISE runner directory.'}
if(Get-Process -Name vodka,vodka-continued,game_scarlett_master -ErrorAction SilentlyContinue){throw 'Exit the game first.'}
$folder=Join-Path $targetPath 'plugins'
$dst=Join-Path $folder 'SuperPowers.asi'
$cfg=Join-Path $folder 'SuperPowers'
if($Disable){
 if(Test-Path -LiteralPath $dst){
 $name='SuperPowers.asi.disabled-'+[guid]::NewGuid().ToString('N')
 Rename-Item -LiteralPath $dst -NewName $name
 }
 Write-Host 'Disabled. Settings retained.'
 exit 0
}
function Get-SuperPowersDigest([string]$Path){
 $hash=[Security.Cryptography.SHA256]::Create()
 $stream=[IO.File]::OpenRead($Path)
 try{return [BitConverter]::ToString($hash.ComputeHash($stream)).Replace('-','').ToLowerInvariant()}
 finally{$stream.Dispose();$hash.Dispose()}
}
$source=Join-Path $PSScriptRoot 'plugins/SuperPowers.asi'
$expected=[IO.File]::ReadAllText((Join-Path $PSScriptRoot 'SHA256.txt')).Trim()
if((Get-SuperPowersDigest $source) -ne $expected){throw 'Corrupt package'}
foreach($plugin in 'vise-menu.asi','Kerosene.asi'){
 $current=Join-Path $folder $plugin
 if((Test-Path -LiteralPath $current) -and ((Get-SuperPowersDigest $current) -in (Get-Content -LiteralPath "$PSScriptRoot/conflicts.txt"))){throw "Custom $plugin detected. Keep that installation separate."}
}
$k=Join-Path $folder 'Kerosene/settings.ini'
if((Test-Path -LiteralPath $k) -and (Select-String -LiteralPath $k -Pattern '^keybind\.\d+=.*\|LB\+(Up|Down|Left|Right)\|')){
 throw 'LB + D-pad bound in Kerosene. Resolve these four bindings first.'}
[IO.Directory]::CreateDirectory($cfg)|Out-Null
foreach($file in 'settings.ini','wheel.ini','keybinds.ini'){
 $dest=Join-Path $cfg $file
 if(!(Test-Path -LiteralPath $dest)){Copy-Item -LiteralPath "$PSScriptRoot/plugins/SuperPowers/$file" -Destination $dest}
}
if((Test-Path -LiteralPath $dst) -and ((Get-SuperPowersDigest $dst) -eq $expected)){
 Write-Host 'SuperPowers is current. Existing settings preserved.';exit 0
}
$tmp=Join-Path $folder ('SuperPowers.tmp-'+[guid]::NewGuid().ToString('N'))
Copy-Item -LiteralPath $source -Destination $tmp
if((Get-SuperPowersDigest $tmp) -ne $expected){throw 'Verification failed'}
if(Test-Path -LiteralPath $dst){
 $backup=Join-Path $cfg ('previous-'+[guid]::NewGuid().ToString('N')+'.bak')
 [IO.File]::Replace($tmp,$dst,$backup)
}else{[IO.File]::Move($tmp,$dst)}
Write-Host "Installed $dst"

