# SPDX-License-Identifier: MIT
# Software WSI only. No Steam, SDK dispatch, game events or installation.
$ErrorActionPreference='Stop'
$dir=(Resolve-Path build/join).Path
$chrome=Get-ChildItem "$env:ProgramFiles/Google/Chrome/Application/*/vk_swiftshader_icd.json" | Select-Object -First 1
if(!$chrome){throw 'Missing software ICD'}
$loader=(Resolve-Path (Join-Path $chrome.DirectoryName 'vulkan-1.dll')).Path
Get-FileHash "$dir/*.dll","$dir/instance.exe","$PSScriptRoot/hostplugin.ini"
$jobs=@{}
foreach($mode in @('off','incomplete','request','auto','field','afterDevice','afterSwap','missing','conflict','manifest','gated')){
 $local=$mode -in @('auto','field','afterDevice','afterSwap','missing','conflict','manifest','gated')
 $work=New-Item -ItemType Directory -Path "$dir/$mode"
 Copy-Item "$dir/LDBHostExtension.dll" $work.FullName
 if($mode -ne 'off'){
  $cfg=Get-Content "$PSScriptRoot/hostplugin.ini"
  if($local){
   $cfg+='C27LayerAuto=1'
   if($mode -eq 'field'){$cfg=Get-Content "$PSScriptRoot/c50.ini"}
   $layerDir=New-Item -ItemType Directory -Path "$work/C27Layer"
   Copy-Item "$dir/c27.json" $layerDir.FullName
   if($mode -ne 'missing'){Copy-Item "$dir/AsteriaFrameGenerationLayer64.dll" $layerDir.FullName}
   if($mode -eq 'manifest'){Set-Content "$layerDir/c27.json" '{}' -Encoding ascii}
  }
  if($mode -in @('incomplete','gated')){$cfg=$cfg | Where-Object {$_ -ne 'F7AsteriaObserveTicket=1'}}
  $cfg | Set-Content "$work/hostplugin.ini" -Encoding ascii
 }
 # Do not let the test executable's directory supply the explicit control DLL.
 Copy-Item "$dir/instance.exe" $work.FullName
 $info=[Diagnostics.ProcessStartInfo]::new((Join-Path $work.FullName 'instance.exe'))
 $info.UseShellExecute=$false
 $info.Environment['VK_LOADER_DEBUG']='error,warn'
 $info.WorkingDirectory=$work.FullName
 $info.ArgumentList.Add($loader)
 $info.ArgumentList.Add($(if($mode -in @('auto','field','afterDevice','afterSwap')){$mode}elseif($local -or $mode -eq 'off'){'off'}else{'request'}))
 $info.ArgumentList.Add((Join-Path $work.FullName 'LDBHostExtension.dll'))
 $info.Environment['VK_LAYER_PATH']=$dir
 $info.Environment['VK_DRIVER_FILES']=$chrome.FullName
 $info.Environment['VK_ICD_FILENAMES']=$chrome.FullName
 $info.Environment['ASTERIA_FG_PROBE_OUTPUT']="$work/probe.json"
 $info.Environment['ASTERIA_FG_ENABLE']=if($mode -eq 'off'){'0'}else{'1'}
 $info.Environment['ASTERIA_FG_NATIVE_READY_WAITS']=if($mode -eq 'request'){'1'}else{'0'}
 if($local){
  foreach($key in @('VK_LAYER_PATH','VK_ADD_LAYER_PATH','VK_INSTANCE_LAYERS','ASTERIA_FG_ENABLE','ASTERIA_FG_NATIVE_READY_WAITS')){
   [void]$info.Environment.Remove($key)
  }
  if($mode -eq 'conflict'){$info.Environment['ASTERIA_FG_ENABLE']='0'}
 }
 $jobs[$mode]=[Diagnostics.Process]::Start($info)
}
$errorsSeen=@()
foreach($mode in $jobs.Keys){
 $proc=$jobs[$mode]
 if(!$proc.WaitForExit(90000)){$proc.Kill($true);throw "timeout $mode"}
 if($proc.ExitCode){$errorsSeen+="$mode exit=$($proc.ExitCode)";$proc.Dispose();continue}
 $proc.Dispose()
 $log=Get-Content "$dir/$mode/LDGFHost.log" -Raw
 if($mode -eq 'field'){
  if($log -notmatch 'LDGF_C36_START enabled=1 ' -or $log -notmatch 'LDGF_C36_DEVICE candidates=\d+ early_provider=1 claimed=0' -or $log -notmatch 'LDGF_C36_SURFACE roles=\d provider=1 requested=1'){
    ($log -split "\n") | Where-Object {$_ -match 'C36_|C27_BOOT'}
    throw 'C36 early Host provider missing'
  }
  if($log -notmatch 'LDGF_C41_CONFIG enabled=1 host_draw_replay=0 residual=1 limit=32 generated_present=0' -or
     $log -notmatch 'LDGF_C03_DISPLAY_RESIDUAL_CONFIG schema=1 enabled=1' -or $log -match 'LDGF_C03_SHADOW_HOOK '){throw 'C41 config mismatch'}
  if($log -notmatch 'LDGF_C42_CONFIG enabled=1 budget=12 layer_submit=0 generated_present=0'){throw 'C42 mode missing'}
  Write-Host 'C42_MODE_PASS'
  if($log -notmatch 'LDGF_C44_CONFIG enabled=1 clone_cap_sources=160 private_motion=1 generated_present=0'){throw 'C44 mode missing'}
  Write-Host 'C44_MODE_PASS'
  if($log -notmatch 'LDGF_C45_CONFIG enabled=1 taps=5 hud_burst=8 submit=0'){throw 'C45 mode missing'}
  Write-Host 'C45_MODE_PASS'
  if($log -notmatch 'LDGF_C46_CONFIG enabled=1 burst=3 color_abba=1 submit=0'){throw 'C46 mode missing'}
  Write-Host 'C46_MODE_PASS'
  if($log -notmatch 'LDGF_C47_CONFIG enabled=1 private_inputs=4 submit=0'){throw 'C47 mode missing'}
  Write-Host 'C47_MODE_PASS'
  if($log -notmatch 'LDGF_C48_CONFIG enabled=1 pixels=576 submit=0'){throw 'C48 mode missing'}
  Write-Host 'C48_MODE_PASS'
    if($log -notmatch 'LDGF_C49_CONFIG enabled=1 budget=8 submit=0'){throw 'C49 mode missing'}
    Write-Host 'C49_MODE_PASS'
    if($log -notmatch 'LDGF_C50_CONFIG enabled=1 budget=8 sdk=0 submit=0'){throw 'C50 missing'}
    Write-Host 'C50_MODE_PASS'
  Write-Host 'C41_MODE_PASS host_draw_replay=0 native_session=1 game_draws=0'
  Write-Host 'C36_FIELD_PASS host_registered=1 before_swapchain=1 harness_provider=0 generated_present=0'
 }elseif($log -match 'LDGF_C36_DEVICE'){throw 'C36 opt-in leak'}
 $expected=switch($mode){'field'{'requested'} 'auto'{'requested'} 'afterDevice'{'requested'} 'afterSwap'{'requested'} 'missing'{'missing'} 'conflict'{'conflict'} 'manifest'{'manifest'} 'gated'{'incomplete'} default{'off'}}
 if($log -notmatch "LDGF_C27_BOOT status=$expected "){throw "bootstrap mismatch $mode $($log -split '\n' | Where-Object {$_ -match 'C27_BOOT'})"}
 Write-Host "C27_BOOT mode=$mode status=$expected"
 $active=[int]($mode -notin @('off','incomplete','gated'))
 $colors=[int]($mode -ne 'off')
 foreach($field in @('HOST_EARLY_CLONE','NATIVE_V2_SINGLETON','GPU_ORDERED')){
  if($log -notmatch "LDGF_C03_${field}_CONFIG (schema=1 )?enabled=$active "){throw "config mismatch $mode $field"}
 }
 foreach($field in @('COLOR_TICKET','HOST_SHADOW_DRAW','SHADOW_ALPHA_JOIN')){
  $wanted=if($mode -eq 'field' -and $field -ne 'COLOR_TICKET'){0}else{$colors}
  if($log -notmatch "LDGF_C03_${field}_CONFIG schema=1 enabled=$wanted "){throw "config mismatch $mode $field"}
 }
 $probe="$dir/$mode/probe.json"
 if($mode -notin @('auto','field','afterDevice','afterSwap','request','incomplete')){
  if(Test-Path $probe){throw 'Layer active in control'}
 }else{
  $r=Get-Content $probe -Raw | ConvertFrom-Json
  if($r.calls.successful_acquires -ne 6 -or $r.calls.successful_present_calls -ne 6 -or $r.calls.destroy_swapchain -ne 2){throw "native fallback failed $mode"}
  $late=$mode -in @('afterDevice','afterSwap')
  $missing=[int]($mode -eq 'afterSwap')
  $seen=[int]$r.calls.c27_swap_with_provider
  $absent=[int]$r.calls.c27_swap_without_provider
  if($seen -ne (2-$missing) -or $absent -ne $missing){throw "swap timing mismatch $mode $seen $absent"}
  Write-Host "C27_TIMING mode=$mode swap_with=$seen swap_without=$absent"
  $devices=@($r.devices.PSObject.Properties.Value)
  if(!$devices.Count){throw 'no device'}
  foreach($dev in $devices){
   if($null -eq $dev.frame_input_provider_available -or ([bool]$dev.frame_input_provider_available -eq $late) -or !$dev.frame_generation_requested){throw "device timing mismatch $mode"}
   if($dev.c27_candidate_queues -lt 4 -and ($dev.frame_generation_device_status -ne 'insufficient_candidate_queues' -or $dev.frame_generation_queues_available)){throw 'queue guard bypass'}
   Write-Host "C27_DEVICE mode=$mode queues=$($dev.c27_candidate_queues) status=$($dev.frame_generation_device_status)"
  }
 }
 if($mode -ne 'field'){Write-Host "C27_PAIRED_PASS mode=$mode host_v2_config=$active color_config=$colors host_device_events=0 provider=harness sdk_dispatch=0 generated_present=0"}
}

if($errorsSeen.Count){throw "failed $errorsSeen"}
