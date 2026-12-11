# Restore only the latest installation performed by Install-F7Research.ps1.
param([string]$GameRoot=$PSScriptRoot)
$ErrorActionPreference='Stop'
$game=(Resolve-Path -LiteralPath $GameRoot).Path
if(Get-Process -Name left4dead2 -ErrorAction SilentlyContinue) {
  throw 'Close the game before restoring.'
}
$backups=Join-Path $game 'LDGF-F7-Research-Backup'
if(-not (Test-Path -LiteralPath $backups)) { throw 'No research backup directory found.' }
$last=Get-ChildItem -LiteralPath $backups -Directory |
 Sort-Object Name -Descending |
 Where-Object {Test-Path -LiteralPath (Join-Path $_.FullName 'manifest.json')} |
 Select-Object -First 1
if(-not $last) { throw 'No valid research backup manifest found.' }
$manifest=Get-Content -LiteralPath (Join-Path $last.FullName 'manifest.json') -Raw | ConvertFrom-Json
if($manifest.version -ne 1) { throw 'Unsupported research backup manifest.' }
foreach($entry in $manifest.entries) {
  $p=[string]$entry.relative
  if($p -notin @(
    'bin\neko\plugins\L4D2DangoMusic.dll',
    'bin\.l4d2bridge\HostPlugins\LDBHostExtension.dll',
    'bin\.l4d2bridge\HostPlugins\hostplugin.ini'
  )) { throw "Unexpected path in manifest: $p" }
  $dest=Join-Path $game $p
  if([bool]$entry.existed) {
    $old=Join-Path $last.FullName $p
    if(-not (Test-Path -LiteralPath $old)) { throw "Backup file missing: $p" }
    New-Item -ItemType Directory -Force -Path (Split-Path $dest -Parent) | Out-Null
    Copy-Item -LiteralPath $old -Destination $dest -Force
  } else {
    if(Test-Path -LiteralPath $dest){ Remove-Item -LiteralPath $dest -Force }
  }
}
Rename-Item -LiteralPath (Join-Path $last.FullName 'manifest.json') -NewName 'restored.json'
Write-Host "Restored original files from $($last.FullName)"
