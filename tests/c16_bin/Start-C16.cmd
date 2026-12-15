@echo off
setlocal
cd /d "%~dp0.."
if not exist "left4dead2.exe" (echo Merge bin into the game folder first. & pause & exit /b 1)
set "LDGF_F7_CONTINUOUS=1"
set "LDGF_F7_PREHUD=1"
set "VK_LOADER_LAYERS_DISABLE=~implicit~"
powershell.exe -NoProfile -Command "$exe=Join-Path (Get-Location) 'bin\.l4d2bridge\L4D2Bridge64.exe'; if(Get-Process left4dead2,L4D2Bridge64 -ErrorAction SilentlyContinue){throw 'Close the game and Bridge first'}; Start-Process '.\left4dead2.exe' -WorkingDirectory (Get-Location).Path; Write-Host 'Enter a local map. Waiting for C16...'; $end=(Get-Date).AddMinutes(10); $best=0; while((Get-Date) -lt $end){Start-Sleep -Milliseconds 500; $p=@(Get-Process L4D2Bridge64 -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $exe}); if($p.Count -ne 1){if($best){break};continue}; try{$m=[IO.MemoryMappedFiles.MemoryMappedFile]::OpenExisting(('Local\LDGF-C16-'+$p[0].Id),[IO.MemoryMappedFiles.MemoryMappedFileRights]::Read)}catch{continue}; try{$v=$m.CreateViewAccessor(0,1136,[IO.MemoryMappedFiles.MemoryMappedFileAccess]::Read); try{if(!$v.ReadInt32(0)){continue}; $buf=New-Object byte[] 1136; $null=$v.ReadArray(0,$buf,0,32); $n=0; foreach($o in 32,584){if($v.ReadInt32($o) -eq 1){$null=$v.ReadArray($o,$buf,$o,552); $n++}}; if($n -gt $best){if(!$best){$file=Join-Path (Get-Location) ('bin\C16-'+(Get-Date -Format yyyyMMdd-HHmmss)+'.bin')}; [IO.File]::WriteAllBytes($file,$buf); $best=$n; Write-Host 'Saved rows:' $n $file}; if($best -eq 2){break}}finally{$v.Dispose()}}finally{$m.Dispose()}}; if(!$best){Write-Host 'No C16 rows. Check LDGFHost.log.'}"
pause
