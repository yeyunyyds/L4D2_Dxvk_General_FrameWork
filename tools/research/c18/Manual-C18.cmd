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
::PS function Save-Fallback($path,$name,$limit) {
::PS  if (!(Test-Path -LiteralPath $path -PathType Leaf)) { $info.inputs[$name]='missing'; return }
::PS  try {
::PS   $share=[IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete
::PS   $from=[IO.File]::Open($path,[IO.FileMode]::Open,[IO.FileAccess]::Read,$share)
::PS   try{
::PS    $n=[int][Math]::Min($from.Length,$limit)
::PS    $tail=$from.Length -gt $limit
::PS    if($tail){$null=$from.Seek(-$n,[IO.SeekOrigin]::End)}
::PS    $bytes=New-Object byte[] $n
::PS    $used=0
::PS    while($used -lt $n){
::PS     $r=$from.Read($bytes,$used,$n-$used)
::PS     if($r -eq 0){break}
::PS     $used+=$r
::PS    }
::PS    $to=[IO.File]::Create((Join-Path $stage $name))
::PS    try{$to.Write($bytes,0,$used)}finally{$to.Dispose()}
::PS    $info.inputs[$name]=@{bytes=$used; tail_only=$tail; source_last_write_utc=(Get-Item -LiteralPath $path).LastWriteTimeUtc.ToString('o'); same_launch_not_assumed=$true}
::PS   }finally{$from.Dispose()}
::PS  }catch{$info.inputs[$name]='unreadable_or_changed'}
::PS }
::PS function Read-HostPage {
::PS  $exe=[IO.Path]::GetFullPath((Join-Path $bin '.l4d2bridge\L4D2Bridge64.exe'))
::PS  $all=@(Get-CimInstance Win32_Process -Filter "Name='L4D2Bridge64.exe'" -ErrorAction Stop | ForEach-Object {
::PS   [pscustomobject]@{Id=[int]$_.ProcessId;Path=[string]$_.ExecutablePath;Created=[string]([DateTimeOffset]$_.CreationDate).ToFileTime()}
::PS  })
::PS  $exact=@($all | Where-Object {$_.Path -and [IO.Path]::GetFullPath($_.Path) -ieq $exe})
::PS  $unpaired=$false
::PS  if($exact.Count -gt 1){$info.sample='host_ambiguous';$info.host_candidates=$exact.Count;return}
::PS  if($exact.Count -eq 1){$candidates=$exact}
::PS  elseif($all.Count -eq 0){$info.sample='host_not_found';$info.host_candidates=0;return}
::PS  else{$candidates=$all;$unpaired=$true;$info.host_path_matches=0;$info.host_candidates=$all.Count}
::PS  $pages=@()
::PS  foreach($candidate in $candidates){
::PS   $best=$null;$rows=0
::PS   for($i=0;$i -lt 12;$i++){
::PS    $map=$null
::PS    try{$map=[IO.MemoryMappedFiles.MemoryMappedFile]::OpenExisting(('Local\LDGF-C16-'+$candidate.Id),[IO.MemoryMappedFiles.MemoryMappedFileRights]::Read)}catch{}
::PS    if($map){
::PS     try{
::PS      $view=$map.CreateViewAccessor(0,1136,[IO.MemoryMappedFiles.MemoryMappedFileAccess]::Read)
::PS      try{
::PS       if(!$best){$info.sample='mailbox_present_no_rows'}
::PS       if($view.ReadInt32(0) -eq 1){
::PS        $buf=New-Object byte[] 1136
::PS        $null=$view.ReadArray(0,$buf,0,32)
::PS        $n=0
::PS        foreach($offset in 32,584){if($view.ReadInt32($offset) -eq 1){$null=$view.ReadArray($offset,$buf,$offset,552);$n++}}
::PS        if($n -gt $rows){$best=$buf;$rows=$n}
::PS       }
::PS      }finally{$view.Dispose()}
::PS     }finally{$map.Dispose()}
::PS    }
::PS    if($rows -eq 2){break}
::PS    Start-Sleep -Milliseconds 250
::PS   }
::PS   if($best){$pages+=,[pscustomobject]@{candidate=$candidate;bytes=$best;rows=$rows}}
::PS  }
::PS  if($pages.Count -eq 0){if($unpaired){$info.sample='host_path_mismatch_no_mailbox'}elseif($info.sample -eq 'not_attempted'){$info.sample='mailbox_not_available'};return}
::PS  if($pages.Count -ne 1){$info.sample='host_ambiguous_mailboxes';$info.host_candidates_with_mailbox=$pages.Count;return}
::PS  $item=$pages[0];$candidate=$item.candidate;$best=[byte[]]$item.bytes
::PS  $live=Get-CimInstance Win32_Process -Filter "ProcessId=$($candidate.Id)" -ErrorAction SilentlyContinue
::PS  if(!$live -or [string]$live.ExecutablePath -ne $candidate.Path -or [string]([DateTimeOffset]$live.CreationDate).ToFileTime() -ne $candidate.Created){
::PS   $info.sample='host_identity_changed';$info.rows=0;return
::PS  }
::PS  $info.host_pid=$candidate.Id
::PS  $info.host_created_ft=[string]$candidate.Created
::PS  $info.host_path_matches_expected=(!$unpaired)
::PS  $info.rows=$item.rows
::PS  $info.unpaired_capture=[bool]$unpaired
::PS  $rawName=if($unpaired){'C16-Unpaired-'+$candidate.Id+'.bin'}else{'C16-Manual.bin'}
::PS  $raw=Join-Path $stage $rawName
::PS  $hasher=[Security.Cryptography.SHA256]::Create()
::PS  try{$digest=[BitConverter]::ToString($hasher.ComputeHash($best)).Replace('-','').ToLowerInvariant()}finally{$hasher.Dispose()}
::PS  [IO.File]::WriteAllBytes($raw,$best)
::PS  $info.capture_sha256=$digest
::PS  if($unpaired){$info.sample=if($item.rows -eq 2){'unpaired_path_mismatch_two_rows'}else{'unpaired_path_mismatch_one_row'}}
::PS  else{$info.sample=if($item.rows -eq 2){'two_rows'}else{'one_row'}}
::PS }
::PS try {
::PS  try{Read-HostPage}catch{$info.sample='mailbox_read_error';$info.rows=0;$info.mailbox_error=$_.Exception.GetType().Name+': '+$_.Exception.Message;$info.mailbox_error_line=$_.InvocationInfo.ScriptLineNumber}
::PS  Save-Fallback (Join-Path $bin '.l4d2bridge\HostPlugins\LDGFHost.log') 'LDGFHost.log' 2097152
::PS  Save-Fallback (Join-Path $bin 'neko\plugins\LDGFF7Stage.log') 'LDGFF7Stage.log' 2097152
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
