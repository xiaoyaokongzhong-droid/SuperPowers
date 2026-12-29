$ErrorActionPreference='Stop'
$project=Split-Path $PSScriptRoot
Set-Location $project
$dir=Join-Path $project 'dist/SuperPowers-0.5.4-win64'
[IO.Directory]::CreateDirectory("$dir/plugins/SuperPowers")|Out-Null
Copy-Item -LiteralPath 'build/Release/SuperPowers.asi' -Destination "$dir/plugins/SuperPowers.asi" -Force
foreach($f in 'settings.ini','keybinds.ini','wheel.ini'){Copy-Item -LiteralPath "config/$f" -Destination "$dir/plugins/SuperPowers/$f" -Force}
foreach($f in 'install.ps1','install.cmd','disable.cmd','conflicts.txt'){Copy-Item -LiteralPath "tools/$f" -Destination "$dir/$f" -Force}
foreach($f in 'README.md','LICENSE','CHANGELOG.md','NOTICE.md'){Copy-Item -LiteralPath $f -Destination "$dir/$f" -Force}
foreach($f in 'vise','kerosene'){Copy-Item -LiteralPath "third_party/$f/LICENSE" -Destination "$dir/LICENSE-$f" -Force}
[IO.Directory]::CreateDirectory("$dir/docs")|Out-Null
foreach($f in 'wheel.png','menu.png','keys.png','blast.png','english.png','testing.md'){Copy-Item -LiteralPath "docs/$f" -Destination "$dir/docs/$f" -Force}
$sha=[Security.Cryptography.SHA256]::Create()
try{$sum=[BitConverter]::ToString($sha.ComputeHash([IO.File]::ReadAllBytes("$dir/plugins/SuperPowers.asi"))).Replace('-','').ToLowerInvariant()}
finally{$sha.Dispose()}
[IO.File]::WriteAllText("$dir/SHA256.txt",$sum)
Add-Type -AssemblyName System.IO.Compression.FileSystem
$tmp="$dir-$([guid]::NewGuid().ToString('N')).zip"
[IO.Compression.ZipFile]::CreateFromDirectory($dir,$tmp)
if([IO.File]::Exists("$dir.zip")){[IO.File]::Replace($tmp,"$dir.zip","$dir.prev")}else{[IO.File]::Move($tmp,"$dir.zip")}
Write-Host "$dir.zip  ASI SHA256 $sum"

# The public release merges directly into the runner's plugins directory.
$drop=Join-Path $project 'dist/SuperPowers-0.5.4-VODKA.zip'
$tmp="$drop-$([guid]::NewGuid().ToString('N')).zip"
Add-Type -AssemblyName System.IO.Compression
$zip=[IO.Compression.ZipFile]::Open($tmp,[IO.Compression.ZipArchiveMode]::Create)
try {
 [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,"$dir/plugins/SuperPowers.asi",'plugins/SuperPowers.asi')|Out-Null
 foreach($name in 'LICENSE','NOTICE.md','LICENSE-vise','LICENSE-kerosene','README.md','docs/testing.md','docs/wheel.png','docs/menu.png','docs/keys.png','docs/blast.png','docs/english.png'){
  [IO.Compression.ZipFileExtensions]::CreateEntryFromFile($zip,"$dir/$name","plugins/SuperPowers/$name")|Out-Null
 }
}finally{$zip.Dispose()}
if([IO.File]::Exists($drop)){[IO.File]::Replace($tmp,$drop,"$drop.prev")}else{[IO.File]::Move($tmp,$drop)}
Write-Host $drop
