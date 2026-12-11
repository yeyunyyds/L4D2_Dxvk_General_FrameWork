# Install an integrated, offline-only LDGF F7 witness study package.
# Run through Install-F7Research.cmd after extracting the archive to game root.
param([string]$GameRoot=$PSScriptRoot)
$ErrorActionPreference='Stop'
$game=(Resolve-Path -LiteralPath $GameRoot).Path
if(-not (Test-Path -LiteralPath (Join-Path $game 'left4dead2.exe'))) {
  throw 'Extract this archive into the Left 4 Dead 2 game root (beside left4dead2.exe).'
}
if(Get-Process -Name left4dead2 -ErrorAction SilentlyContinue) {
  throw 'Close the game before installing this research package.'
}
$config=Join-Path $game 'bin\.l4d2bridge\bridge.conf'
if(-not (Test-Path -LiteralPath $config)) {
  throw 'Research LDB Bridge is missing: bin\.l4d2bridge\bridge.conf not found.'
}
$text=Get-Content -LiteralPath $config -Raw
if($text -notmatch '(?im)^\s*server\.plugins\s*=\s*true(?:\s*(?:#.*)?)?$') {
  throw 'Set server.plugins=True in the existing bridge.conf, then run the installer again.'
}
$srcRoot=Join-Path $PSScriptRoot 'payload'
$paths=@(
  'bin\neko\plugins\L4D2DangoMusic.dll',
  'bin\.l4d2bridge\HostPlugins\LDBHostExtension.dll',
  'bin\.l4d2bridge\HostPlugins\hostplugin.ini'
)
foreach($p in $paths) {
  if(-not (Test-Path -LiteralPath (Join-Path $srcRoot $p))) {
    throw "Research payload missing: $p"
  }
}
$backupRoot=Join-Path $game 'LDGF-F7-Research-Backup'
New-Item -ItemType Directory -Force -Path $backupRoot | Out-Null
$stamp=Get-Date -Format 'yyyyMMdd-HHmmss-fff'
$backup=Join-Path $backupRoot $stamp
New-Item -ItemType Directory -Force -Path $backup | Out-Null
$entries=@()
foreach($p in $paths) {
  $dest=Join-Path $game $p
  $present=Test-Path -LiteralPath $dest
  if($present) {
    $old=Join-Path $backup $p
    New-Item -ItemType Directory -Force -Path (Split-Path $old -Parent) | Out-Null
    Copy-Item -LiteralPath $dest -Destination $old -Force
  }
  $entries+=@{relative=$p;existed=[bool]$present}
}
@{version=1;entries=$entries} | ConvertTo-Json -Depth 5 |
 Set-Content -LiteralPath (Join-Path $backup 'manifest.json') -Encoding UTF8
foreach($p in $paths) {
  $dest=Join-Path $game $p
  New-Item -ItemType Directory -Force -Path (Split-Path $dest -Parent) | Out-Null
  Copy-Item -LiteralPath (Join-Path $srcRoot $p) -Destination $dest -Force
}
Write-Host 'LDGF F7 unified research package installed (offline/non-VAC only).'
Write-Host "Backup saved at: $backup"
Write-Host 'Use Restore-F7Research.cmd from the same folder to undo the installation.'
