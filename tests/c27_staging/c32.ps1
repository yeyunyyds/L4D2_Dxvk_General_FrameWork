# SPDX-License-Identifier: MIT
$ErrorActionPreference='Stop'
$chrome=Get-ChildItem "$env:ProgramFiles/Google/Chrome/Application/*/vk_swiftshader_icd.json" | Select-Object -First 1
$tasks=@{}
foreach($mode in 'paired','system'){
 $dir=(Resolve-Path "build/ipc/$mode").Path
 $start=[Diagnostics.ProcessStartInfo]::new("$dir/ipc.exe")
 $start.UseShellExecute=$false
 $start.WorkingDirectory=$dir
 $start.RedirectStandardOutput=$true
 if($mode -eq 'paired' -and $chrome){
  $start.Environment['DXVK_LOG_LEVEL']='debug'
  $start.Environment['VK_DRIVER_FILES']=$chrome.FullName
  $start.Environment['VK_ICD_FILENAMES']=$chrome.FullName
  Copy-Item (Join-Path $chrome.DirectoryName 'vulkan-1.dll') "$dir/bin/.l4d2bridge/"
 }
 $proc=[Diagnostics.Process]::Start($start)
 $tasks[$mode]=@($proc,$proc.StandardOutput.ReadToEndAsync())
}
$pass=@()
foreach($mode in 'paired','system'){
 $dir=(Resolve-Path "build/ipc/$mode").Path
 $proc,$read=$tasks[$mode]
 if(!$proc.WaitForExit(45000)){$proc.Kill($true);$proc.WaitForExit()}
 $output=if($read.Wait(3000)){$read.Result}else{''}
 $output -split '\r?\n' | Where-Object {$_ -match '^RC4_'} | ForEach-Object {Write-Host "RC4_TX $mode $_"}
 $path="$dir/bin/.l4d2bridge/HostPlugins/LDGFHost.log"
 $log=if(Test-Path $path){Get-Content $path -Raw}else{''}
 if($mode -eq 'paired'){
  Get-ChildItem $dir -Recurse -Force -Filter '*_d3d9.log' | ForEach-Object {
   Get-Content $_.FullName | Where-Object {$_ -notmatch '([a-zA-Z]:\\|/Users/|/home/)' } | Select-Object -Last 34 | ForEach-Object {Write-Host "RC4_DXVK $_"}
  }
  $dxdiag=(Get-ChildItem $dir -Recurse -Force -Filter '*_d3d9.log' | ForEach-Object {Get-Content $_.FullName -Raw}) -join "`n"
  $deviceUnavailable=$dxdiag.Contains('SwiftShader Device') -and $dxdiag.Contains('Required Vulkan extension VK_EXT_robustness2 not supported') -and $output.Contains('RC4_IPC_STOP stage=device hr=8876086a') -and $proc.ExitCode -eq 1
 }
 $rx=[regex]::Matches([string]$log,"LDGF_C18_RX launch=(\w+) epoch=$($proc.Id) serial=(\d+) uid=(\d+) stage_enabled=1 device_match=1 continuous=1")
 $tx=[regex]::Matches($output,"(?m)^RC4_PUBLISHED epoch=$($proc.Id) serial=(\d+)\r?$")
 $ok=$tx.Count -eq 5 -and $proc.ExitCode -eq 0 -and $output.Contains('RC4_IPC_DONE frames=5') -and $rx.Count -eq 5
 $pairs=[regex]::Matches([string]$log,"LDGF_C29_PAIR epoch=$($proc.Id) serial=(\d+) uid=(\d+) pending=(\d) matched=(\d) camera_certified=0")
 $states=@('11','00','10','00','11')
 $ok=$ok -and $pairs.Count -eq 5
 $prev=0
 for($i=0;$i -lt $rx.Count;$i++){
  $uid=[long]$rx[$i].Groups[3].Value
  if($i -ge $tx.Count -or [int]$tx[$i].Groups[1].Value -ne $i+1 -or $rx[$i].Groups[1].Value -ne $rx[0].Groups[1].Value -or [int]$rx[$i].Groups[2].Value -ne $i+1 -or $uid -le $prev){$ok=$false}
  if($i -ge $pairs.Count -or [long]$pairs[$i].Groups[2].Value -ne $uid -or [int]$pairs[$i].Groups[1].Value -ne $i+1 -or ($pairs[$i].Groups[3].Value+$pairs[$i].Groups[4].Value) -ne $states[$i]){$ok=$false}
  $prev=$uid
 }
 $tracks=[regex]::Matches([string]$log,'LDGF_C31_BONES view=(\d+) frame=(\d+) projected=1 moving=1 peak_px=20\.0000 mesh_coverage=0 depth_verified=0')
 $all=[regex]::Matches([string]$log,'LDGF_C31_BONES ').Count
 $views=($tracks | ForEach-Object {$_.Groups[1].Value}) -join ','
 $poses=[regex]::Matches([string]$log,'LDGF_POSE_EHANDLE .*?stored=(\d)')
 $stored=($poses | ForEach-Object {$_.Groups[1].Value}) -join ','
 $events=[regex]::Matches([string]$log,'LDGF_HOST event=present device=(\d+) generation=(\d+) uid=(\d+) hr=(\w+) view=(\d+) frames=(\d+) .*?orphan=(\d+) camera_since=1 pose_since=1')
 $visible=$events.Count -eq 5 -and $views -eq '2,5' -and $all -eq 2
 $occluded=$events.Count -eq 5 -and $all -eq 0 -and !$log.Contains('LDGF_POSE_PAIRS ')
 for($i=0;$i -lt $events.Count;$i++){
  $g=$events[$i].Groups
  if($g[1].Value -ne $events[0].Groups[1].Value -or $g[2].Value -ne '1' -or [int]$g[5].Value -ne $i+1 -or $g[7].Value -ne '0' -or $i -ge $rx.Count -or [long]$g[3].Value -le [long]$rx[$i].Groups[3].Value){$ok=$false}
  $visible=$visible -and $g[4].Value -eq '00000000' -and [int]$g[6].Value -eq $i+1
  $occluded=$occluded -and $g[4].Value -eq '08760878' -and $g[6].Value -eq '0'
 }
 $ok=$ok -and ($visible -or $occluded) -and $stored -eq '1,1,0,1,1'
 Write-Host "C32_PRESENT mode=$mode visible_history=$visible occluded_rejection=$occluded generated_present=0"
 Write-Host "C32_TRACKS mode=$mode views=$views stored=$stored transport_ok=$ok synthetic_pose=1"
 if(!$ok -and $mode -eq 'system'){($log -split "\n") | Where-Object {$_ -match '^LDGF_(HOST event=|POSE_PAIRS|C31_BONES|MOTION_ADMISSION)'} | Select-Object -First 18}
 Write-Host "C29_PAIR mode=$mode states=$(($pairs | ForEach-Object {$_.Groups[3].Value+$_.Groups[4].Value}) -join ',') verified=$ok synthetic_camera=1"
 Write-Host "RC4_CHANNEL mode=$mode exit=$($proc.ExitCode) published=$($tx.Count) received=$($rx.Count) verified=$ok synthetic_stage=1 sdk_dispatch=0"
 if($ok){$pass+=$mode}else{
  Get-ChildItem $dir -Recurse -Force -Filter '*.log' | ForEach-Object {
   Write-Host "RC4_DIAG log=$($_.Name) bytes=$($_.Length)"
   Get-Content $_.FullName | Select-String -Pattern 'error|failed|not supported|not available|unavailable|extension V1|unsupported|not found|requires|targetProcess|server.plugins|fallback|handshake|server started|mismatch|Direct3DCreate9|disabled|version numbers|proxy|passthrough' | Select-Object -Last 12 | ForEach-Object {Write-Host ($_.Line.Substring(0,[Math]::Min(155,$_.Line.Length)))}
  }
 }
 $proc.Dispose()
}
if($pass -notcontains 'system'){throw 'RC4 system D3D9 channel failed'}
if($pass -notcontains 'paired'){
 if(!$deviceUnavailable){throw 'Unexpected paired backend failure'}
 Write-Warning 'RC4 paired DXVK device unavailable. Only system D3D9 verified IPC. No paired release clearance.'
}
