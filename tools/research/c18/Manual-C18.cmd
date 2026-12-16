@echo off
setlocal
set "LDGF_MANUAL_SCRIPT=%~f0"
powershell.exe -NoProfile -NonInteractive -Command "$p=(Get-Content -LiteralPath $env:LDGF_MANUAL_SCRIPT | Where-Object {$_.StartsWith('::PS ')} | ForEach-Object {$_.Substring(5)}) -join [Environment]::NewLine; & ([ScriptBlock]::Create($p))"
set "LDGF_MANUAL_RC=%ERRORLEVEL%"
if not defined LDGF_MANUAL_NO_PAUSE pause
exit /b %LDGF_MANUAL_RC%
::PS $ErrorActionPreference='Stop'
::PS $bin=(Resolve-Path -LiteralPath (Split-Path -Parent $env:LDGF_MANUAL_SCRIPT)).Path
::PS $root=Split-Path -Parent $bin
::PS if (!(Test-Path -LiteralPath (Join-Path $root 'left4dead2.exe') -PathType Leaf)) { throw 'Put this CMD inside the game bin folder first.' }
::PS $id=[Guid]::NewGuid().ToString('N')
::PS $stage=Join-Path ([IO.Path]::GetTempPath()) ('LDGF-Manual-'+$id)
::PS $out=Join-Path $bin ('LDGF-Manual-'+(Get-Date -Format 'yyyyMMdd-HHmmss')+'-'+$id.Substring(0,8)+'.zip')
::PS $null=[IO.Directory]::CreateDirectory($stage)
::PS $info=[ordered]@{format='ldgf-manual-v1'; utc=[DateTime]::UtcNow.ToString('o'); sample='not_attempted'; rows=0; host_pid=$null; host_created_ft=$null; capture_sha256=$null; paired_launch_proven=$false; inputs=[ordered]@{}}
::PS function Read-LogSlice($from,$offset,$n) {
::PS  $null=$from.Seek($offset,[IO.SeekOrigin]::Begin)
::PS  $buf=New-Object byte[] $n
::PS  $used=0
::PS  while($used -lt $n){
::PS   $r=$from.Read($buf,$used,$n-$used)
::PS   if($r -eq 0){throw 'Log shrank during capture'}
::PS   $used+=$r
::PS  }
::PS  return ,$buf
::PS }
::PS function Save-Fallback($path,$name,$limit,$keepHead=$false) {
::PS  if (!(Test-Path -LiteralPath $path -PathType Leaf)) { $info.inputs[$name]='missing'; return }
::PS  try {
::PS   $share=[IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete
::PS   $from=[IO.File]::Open($path,[IO.FileMode]::Open,[IO.FileAccess]::Read,$share)
::PS   try{
::PS    $length=$from.Length
::PS    $tail=$length -gt $limit
::PS    $layout='full'
::PS    $prefix=$null
::PS    $prefixEnd=0
::PS    $start=0
::PS    $marker=[Text.Encoding]::ASCII.GetBytes("LDGF_MANUAL_MIDDLE_OMITTED`n")
::PS    $n=[int][Math]::Min($length,$limit)
::PS    if($tail -and $keepHead){
::PS     $layout='head_and_tail'
::PS     $head=[int][Math]::Floor(($limit-$marker.Length)/2)
::PS     [byte[]]$prefix=Read-LogSlice $from 0 $head
::PS     $prefixEnd=[Array]::LastIndexOf($prefix,[byte]10)+1
::PS     $n=$limit-$head-$marker.Length
::PS    }elseif($tail){$layout='tail'}
::PS    [byte[]]$bytes=Read-LogSlice $from ($length-$n) $n
::PS    $end=$bytes.Length
::PS    if($tail -and $keepHead){
::PS     $first=[Array]::IndexOf($bytes,[byte]10)
::PS     $start=if($first -ge 0){$first+1}else{$end}
::PS     $end=[Math]::Max($start,([Array]::LastIndexOf($bytes,[byte]10)+1))
::PS    }
::PS    if($from.Length -lt $length){throw 'Log shrank during capture'}
::PS    $to=[IO.File]::Create((Join-Path $stage $name))
::PS    $used=$end-$start
::PS    try{
::PS     if($layout -eq 'head_and_tail'){
::PS      if($prefixEnd){$to.Write($prefix,0,$prefixEnd)}
::PS      $to.Write($marker,0,$marker.Length)
::PS      $used+=$prefixEnd+$marker.Length
::PS     }
::PS     $to.Write($bytes,$start,($end-$start))
::PS    }finally{$to.Dispose()}
::PS    $info.inputs[$name]=@{bytes=$used; tail_only=($layout -eq 'tail'); layout=$layout; source_last_write_utc=(Get-Item -LiteralPath $path).LastWriteTimeUtc.ToString('o'); same_launch_not_assumed=$true}
::PS   }finally{$from.Dispose()}
::PS  }catch{$info.inputs[$name]='unreadable_or_changed'}
::PS }
::PS function Get-RouteFlags([string]$commandLine) {
::PS  if(-not ('LdgfC18RouteArgs' -as [type])){
::PS   Add-Type -TypeDefinition @'
::PS using System;
::PS using System.Runtime.InteropServices;
::PS public static class LdgfC18RouteArgs {
::PS   [DllImport("shell32.dll", CharSet=CharSet.Unicode, ExactSpelling=true, SetLastError=true)]
::PS   static extern IntPtr CommandLineToArgvW(string command, out int count);
::PS   [DllImport("kernel32.dll", ExactSpelling=true)]
::PS   static extern IntPtr LocalFree(IntPtr ptr);
::PS   public static bool[] Observe(string line) {
::PS     int count;
::PS     IntPtr argv=CommandLineToArgvW(line,out count);
::PS     if(argv==IntPtr.Zero) throw new InvalidOperationException("Argument split failed");
::PS     try {
::PS       string[] flags={"-vulkan","-insecure","-windowed"};
::PS       bool[] observed=new bool[flags.Length];
::PS       for(int i=1;i<count;i++) {
::PS         string arg=Marshal.PtrToStringUni(Marshal.ReadIntPtr(argv,i*IntPtr.Size));
::PS         for(int k=0;k<flags.Length;k++)
::PS           if(String.Equals(arg,flags[k],StringComparison.OrdinalIgnoreCase)) observed[k]=true;
::PS       }
::PS       return observed;
::PS     } finally { LocalFree(argv); }
::PS   }
::PS }
::PS '@
::PS  }
::PS  $flags=[LdgfC18RouteArgs]::Observe($commandLine)
::PS  return [ordered]@{vulkan=$flags[0];insecure=$flags[1];windowed=$flags[2]}
::PS }
::PS function Get-RouteLocation($path,$bin,$root,$win){
::PS  $full=[IO.Path]::GetFullPath($path)
::PS  $parent=[IO.Path]::GetDirectoryName($full)
::PS  if([string]::Equals($parent,$bin,[StringComparison]::OrdinalIgnoreCase)){return 'game_bin'}
::PS  if($full.StartsWith(($bin.TrimEnd('\')+'\'),[StringComparison]::OrdinalIgnoreCase)){return 'game_bin_subdir'}
::PS  if([string]::Equals($parent,$root,[StringComparison]::OrdinalIgnoreCase)){return 'game_root'}
::PS  if($win -and $full.StartsWith(($win.TrimEnd('\')+'\'),[StringComparison]::OrdinalIgnoreCase)){return 'windows_system'}
::PS  return 'outside_game'
::PS }
::PS function Collect-SteamRoute {
::PS  $route=[ordered]@{state='not_observed';game_pid=$null;game_created_ft=$null;flags_state='not_observed'; flags=$null; flags_evidence='windows_argv_tokens'; module_location_evidence='exact_parent_v2'; modules_state='not_observed';modules=@();disk_candidates=@(); actual_device_owner_proven=$false}
::PS  $info.steam_route=$route
::PS  $gameExe=Join-Path $root 'left4dead2.exe'
::PS  $knownPaths=@('d3d9.dll','dxvk_d3d9.dll','bin\d3d9.dll','bin\dxvk_d3d9.dll')
::PS  foreach($rel in $knownPaths){
::PS   $path=Join-Path $root $rel
::PS   if(Test-Path -LiteralPath $path -PathType Leaf){
::PS    $route.disk_candidates+=@{relative=$rel;on_disk_sha256=(Get-RouteDigest $path)}
::PS   }
::PS  }
::PS  try{
::PS   $games=@(Get-Process -Name left4dead2 -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $gameExe})
::PS   if($games.Count -eq 0){$route.state='game_not_found';return}
::PS   if($games.Count -ne 1){$route.state='ambiguous_game';return}
::PS   $game=$games[0]
::PS   $stamp=$game.StartTime.ToUniversalTime().ToFileTimeUtc()
::PS   $route.game_pid=$game.Id;$route.game_created_ft=[string]$stamp
::PS   try{
::PS    $row=Get-CimInstance -ClassName Win32_Process -Filter ('ProcessId='+$game.Id) -OperationTimeoutSec 5 -ErrorAction Stop
::PS    if($row -and $row.ExecutablePath -eq $gameExe -and $row.CommandLine){
::PS     $route.flags=Get-RouteFlags $row.CommandLine
::PS     $route.flags_state='observed'
::PS    }else{$route.flags_state='unavailable'}
::PS   }catch{$route.flags_state='query_error'}
::PS   try{
::PS    # Use a 32-bit observer for the 32-bit game. The x64 .NET module view
::PS    # can enumerate only WOW64 infrastructure and hide the game DLLs.
::PS    $ps32=Join-Path $env:windir 'SysWOW64\WindowsPowerShell\v1.0\powershell.exe'
::PS    if(!(Test-Path -LiteralPath $ps32 -PathType Leaf)){throw 'x86 module observer unavailable'}
::PS    $env:LDGF_OBS_PID=[string]$game.Id
::PS    $env:LDGF_OBS_CREATED=[string]$stamp
::PS    $moduleCommand='$p=Get-Process -Id ([int]$env:LDGF_OBS_PID) -ErrorAction Stop; if([string]$p.StartTime.ToUniversalTime().ToFileTimeUtc() -ne $env:LDGF_OBS_CREATED){exit 3}; $a=@($p.Modules | ForEach-Object {@{ModuleName=$_.ModuleName;FileName=$_.FileName}}); ConvertTo-Json -InputObject $a -Compress'
::PS    try {
::PS     $reply=(& $ps32 -NoProfile -NonInteractive -Command $moduleCommand) -join [Environment]::NewLine
::PS     if($LASTEXITCODE -ne 0 -or !$reply){throw 'x86 module query failed'}
::PS     $nativeMods=ConvertFrom-Json -InputObject $reply
::PS    }finally {
::PS     Remove-Item Env:LDGF_OBS_PID -ErrorAction SilentlyContinue
::PS     Remove-Item Env:LDGF_OBS_CREATED -ErrorAction SilentlyContinue
::PS    }
::PS    $mods=@()
::PS    foreach($mod in @($nativeMods)){
::PS     $name=$mod.ModuleName
::PS     if($name -notmatch '^(?i:(?:d3d9|dxvk_d3d9|d3d9vk_x86|d3d9vk_x64|reshade(?:32|64)?|left4neko|L4D2Bridge|LDBBridge)\.dll)$'){continue}
::PS     $path=$mod.FileName
::PS     $location=Get-RouteLocation $path $bin $root $env:windir
::PS     $digest=$null
::PS     if($location -in @('game_bin','game_bin_subdir','game_root')){$digest=Get-RouteDigest $path}
::PS     $mods+=@{name=$name;location=$location;backing_file_sha256=$digest}
::PS    }
::PS    $route.modules=$mods;$route.modules_state='observed'
::PS   }catch{$route.modules_state='query_error'}
::PS   $same=Get-Process -Id $game.Id -ErrorAction SilentlyContinue
::PS   if(!$same -or $same.Path -ne $gameExe -or $same.StartTime.ToUniversalTime().ToFileTimeUtc() -ne $stamp){throw 'game identity changed'}
::PS   $route.state='game_identity_verified'
::PS  }catch{
::PS   $route.state='identity_unverified';$route.flags=$null;$route.modules=@()
::PS   $route.flags_state='unverified';$route.modules_state='unverified'
::PS  }
::PS }
::PS function Get-RouteDigest($path){
::PS  try{
::PS   $share=[IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete
::PS   $file=[IO.File]::Open($path,[IO.FileMode]::Open,[IO.FileAccess]::Read,$share)
::PS   try{
::PS    if($file.Length -gt 33554432){return $null}
::PS    $hash=[Security.Cryptography.SHA256]::Create()
::PS    try{return [BitConverter]::ToString($hash.ComputeHash($file)).Replace('-','').ToLowerInvariant()}finally{$hash.Dispose()}
::PS   }finally{$file.Dispose()}
::PS  }catch{return $null}
::PS }
::PS function Read-HostPage {
::PS  $exe=Join-Path $bin '.l4d2bridge\L4D2Bridge64.exe'
::PS  $matches=@(Get-Process -Name L4D2Bridge64 -ErrorAction SilentlyContinue | Where-Object {$_.Path -eq $exe})
::PS  if($matches.Count -ne 1){$info.sample=if($matches.Count -eq 0){'host_not_found'}else{'host_ambiguous'};return}
::PS  $hostProcess=$matches[0]
::PS  $info.host_pid=$hostProcess.Id
::PS  $info.host_created_ft=[string]$hostProcess.StartTime.ToUniversalTime().ToFileTimeUtc()
::PS  $info.sample='mailbox_not_available'
::PS  $best=$null
::PS  for($i=0;$i -lt 12;$i++){
::PS   $map=$null
::PS   try{$map=[IO.MemoryMappedFiles.MemoryMappedFile]::OpenExisting(('Local\LDGF-C16-'+$hostProcess.Id),[IO.MemoryMappedFiles.MemoryMappedFileRights]::Read)}catch{}
::PS   if($map){
::PS    try{
::PS     $view=$map.CreateViewAccessor(0,1136,[IO.MemoryMappedFiles.MemoryMappedFileAccess]::Read)
::PS     try{
::PS      if(!$best){$info.sample='mailbox_present_no_rows'}
::PS      if($view.ReadInt32(0) -eq 1){
::PS       $buf=New-Object byte[] 1136
::PS       $null=$view.ReadArray(0,$buf,0,32)
::PS       $n=0
::PS       foreach($offset in 32,584){
::PS        if($view.ReadInt32($offset) -eq 1){$null=$view.ReadArray($offset,$buf,$offset,552);$n++}
::PS       }
::PS       if($n -gt $info.rows){$best=$buf;$info.rows=$n}
::PS      }
::PS     }finally{$view.Dispose()}
::PS    }finally{$map.Dispose()}
::PS   }
::PS   if($info.rows -eq 2){break}
::PS   Start-Sleep -Milliseconds 250
::PS  }
::PS  if(!$best){return}
::PS  $live=Get-Process -Id $hostProcess.Id -ErrorAction SilentlyContinue
::PS  if(!$live -or $live.Path -ne $exe -or [string]$live.StartTime.ToUniversalTime().ToFileTimeUtc() -ne $info.host_created_ft){
::PS   $info.sample='host_identity_changed';$info.rows=0;return
::PS  }
::PS  $raw=Join-Path $stage 'C16-Manual.bin'
::PS  $hasher=[Security.Cryptography.SHA256]::Create()
::PS  try{$digest=[BitConverter]::ToString($hasher.ComputeHash([byte[]]$best)).Replace('-','').ToLowerInvariant()}finally{$hasher.Dispose()}
::PS  [IO.File]::WriteAllBytes($raw,$best)
::PS  $info.capture_sha256=$digest
::PS  $info.sample=if($info.rows -eq 2){'two_rows'}else{'one_row'}
::PS }
::PS try {
::PS  Collect-SteamRoute
::PS  try{Read-HostPage}catch{$info.sample='mailbox_read_error';$info.rows=0;$info.mailbox_error=$_.Exception.GetType().Name+': '+$_.Exception.Message;$info.mailbox_error_line=$_.InvocationInfo.ScriptLineNumber}
::PS  Save-Fallback (Join-Path $bin '.l4d2bridge\HostPlugins\LDGFHost.log') 'LDGFHost.log' 2097152
::PS  Save-Fallback (Join-Path $bin 'neko\plugins\LDGFF7Stage.log') 'LDGFF7Stage.log' 2097152 $true
::PS  $newest=Get-ChildItem -LiteralPath $bin -Filter 'C18-*.json' -File | Sort-Object LastWriteTimeUtc -Descending | Select-Object -First 1
::PS  if($newest -and $newest.Name -match '^C18-[0-9a-f]{32}\.json$'){
::PS   Save-Fallback $newest.FullName $newest.Name 262144
::PS  }
::PS  ConvertTo-Json -InputObject $info -Depth 5 | Set-Content -LiteralPath (Join-Path $stage 'manual-status.json') -Encoding UTF8
::PS  Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $out
::PS  Write-Host ('Saved: '+$out)
::PS  Write-Host ('Mailbox: '+$info.sample)
::PS }finally{
::PS  if(Test-Path -LiteralPath $stage){Remove-Item -LiteralPath $stage -Recurse -Force}
::PS }
