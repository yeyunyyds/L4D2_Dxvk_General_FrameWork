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
 $rx=[regex]::Matches([string]$log,"LDGF_C18_RX launch=(\w+) epoch=$($proc.Id) serial=(\d+) uid=(\d+) stage_enabled=1 device_match=1 continuous=1")
 $tx=[regex]::Matches($output,"(?m)^RC4_PUBLISHED epoch=$($proc.Id) serial=(\d+)\r?$")
 $ok=$tx.Count -eq 3 -and $proc.ExitCode -eq 0 -and $output.Contains('RC4_IPC_DONE frames=3') -and $rx.Count -eq 3
 $prev=0
 for($i=0;$i -lt $rx.Count;$i++){
  $uid=[long]$rx[$i].Groups[3].Value
  if($i -ge $tx.Count -or [int]$tx[$i].Groups[1].Value -ne $i+1 -or $rx[$i].Groups[1].Value -ne $rx[0].Groups[1].Value -or [int]$rx[$i].Groups[2].Value -ne $i+1 -or $uid -le $prev){$ok=$false}
  $prev=$uid
 }
 Write-Host "RC4_CHANNEL mode=$mode exit=$($proc.ExitCode) published=$($tx.Count) received=$($rx.Count) verified=$ok synthetic_stage=1 sdk_dispatch=0"
 if($ok){$pass+=$mode}else{
  Get-ChildItem $dir -Recurse -Force -Filter '*.log' | ForEach-Object {
   Write-Host "RC4_DIAG log=$($_.Name) bytes=$($_.Length)"
   Get-Content $_.FullName | Select-String -Pattern 'error|failed|not supported|not available|unavailable|extension V1|unsupported|not found|requires|targetProcess|server.plugins|fallback|handshake|server started|mismatch|Direct3DCreate9|disabled|version numbers|proxy|passthrough' | Select-Object -Last 12 | ForEach-Object {Write-Host ($_.Line.Substring(0,[Math]::Min(155,$_.Line.Length)))}
  }
 }
 $proc.Dispose()
}
if(!$pass.Count){throw 'RC4 IPC has no verified end-to-end path'}
