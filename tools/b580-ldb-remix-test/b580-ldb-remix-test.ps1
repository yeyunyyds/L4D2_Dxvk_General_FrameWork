param(
    [ValidateSet('Run', 'Recover', 'Verify', 'Snapshot')][string]$Mode = 'Run',
    [string]$GameDir = ''
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'

$toolDir = Split-Path -Parent $PSCommandPath
$cacheDir = Join-Path $toolDir 'cache'
$resultsDir = Join-Path $toolDir 'results'
$stageDir = Join-Path $toolDir 'stage'
$activeFile = Join-Path $toolDir 'active-session.json'
$upstreamUrl = 'https://github.com/xoxor4d/l4d2-rtx/releases/download/v1.2.0-1/L4D2-Remix-CompatibilityMod-1.2.0.zip'
$upstreamHash = '4e7ed77a68f5af3ab8f7210b2be1e5cdfb4c0ecc247c333d802f7fd1dc48ffaa'
$baseCommit = '723bfb0f129a76c2a916444cf6e56dc3e082d288'
$baseUrl = "https://codeload.github.com/xoxor4d/l4d2-rtx-base-mod/zip/$baseCommit"
$baseHash = '7c3f74968afccdfcac8e180bac8b3f827f9db38d4d4fc8be3757f2135d3a43a5'
$ldbUrl = 'https://github.com/yeyunyyds/L4D2_Dxvk_32to64_Bridge/releases/download/v1.3.5/l4d2-bridge-v1.3.5.zip'
$ldbHash = 'c4a2b42c8d0eeb6d05fc5a559497bac8a7a870901802566438d65f5b2521e90b'
$specialPaths = @('bin\.trex', 'bin\.l4d2bridge', 'bin\dxvk_d3d9.dll', 'l4d2-rtx', 'left4dead2\addons\l4d2rtx', 'rtx-remix\mods', 'rtx-remix\logs', 'rtx_comp', 'd3d9.dll', 'dxgi.dll', 'winmm.dll', 'bin\dxgi.dll', 'user.conf')

function Write-JsonFile([object]$Value, [string]$Path) {
    $temp = "$Path.tmp"
    $Value | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $temp -Encoding UTF8
    Move-Item -LiteralPath $temp -Destination $Path -Force
}

function Get-Sha256([string]$Path) {
    return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}

function Assert-Game([string]$Path) {
    if (-not (Test-Path -LiteralPath (Join-Path $Path 'left4dead2.exe') -PathType Leaf)) {
        throw "left4dead2.exe not found: $Path"
    }
    if (-not (Test-Path -LiteralPath (Join-Path $Path 'bin') -PathType Container)) {
        throw "bin directory not found: $Path"
    }
    return (Resolve-Path -LiteralPath $Path).Path.TrimEnd('\')
}

function Resolve-Game([string]$Requested) {
    if ($Requested -and $Requested.Trim()) { return Assert-Game $Requested.Trim('"') }
    $candidates = New-Object 'System.Collections.Generic.List[string]'
    foreach ($registryPath in @('HKCU:\Software\Valve\Steam', 'HKLM:\SOFTWARE\WOW6432Node\Valve\Steam')) {
        try {
            $steamPath = (Get-ItemProperty -LiteralPath $registryPath -ErrorAction Stop).SteamPath
            if ($steamPath) { $candidates.Add((Join-Path $steamPath 'steamapps\common\Left 4 Dead 2')) }
        } catch { }
    }
    if (${env:ProgramFiles(x86)}) {
        $candidates.Add((Join-Path ${env:ProgramFiles(x86)} 'Steam\steamapps\common\Left 4 Dead 2'))
    }
    foreach ($candidate in $candidates) {
        if (Test-Path -LiteralPath (Join-Path $candidate 'left4dead2.exe') -PathType Leaf) {
            return Assert-Game $candidate
        }
    }
    $answer = Read-Host 'Enter the Left 4 Dead 2 folder containing left4dead2.exe'
    return Assert-Game $answer.Trim('"')
}

function Assert-NoGameProcess {
    foreach ($processName in @('left4dead2', 'NvRemixBridge', 'L4D2Bridge64')) {
        if (Get-Process -Name $processName -ErrorAction SilentlyContinue) {
            throw "$processName is still running. Close the game and Bridge before continuing. Steam may remain open."
        }
    }
}

function Get-PinnedArchive([string]$Name, [string]$Url, [string]$ExpectedHash) {
    [void][IO.Directory]::CreateDirectory($cacheDir)
    $path = Join-Path $cacheDir $Name
    if ((Test-Path -LiteralPath $path -PathType Leaf) -and (Get-Sha256 $path) -eq $ExpectedHash) {
        Write-Host "Verified cached archive: $Name"
        return $path
    }
    $partial = "$path.download"
    if (Test-Path -LiteralPath $partial) { Remove-Item -LiteralPath $partial -Force }
    Write-Host "Downloading $Name ..."
    & curl.exe --fail --location --retry 3 --output $partial $Url
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $partial -PathType Leaf)) {
        throw "Download failed: $Name"
    }
    $actualHash = Get-Sha256 $partial
    if ($actualHash -ne $ExpectedHash) {
        Remove-Item -LiteralPath $partial -Force
        throw "SHA256 mismatch for $Name. Expected $ExpectedHash, got $actualHash"
    }
    Move-Item -LiteralPath $partial -Destination $path -Force
    return $path
}

function Get-PeMachine([string]$Path) {
    $stream = [IO.File]::OpenRead($Path)
    try {
        $reader = New-Object IO.BinaryReader($stream)
        if ($reader.ReadUInt16() -ne 0x5A4D) { throw "Not a PE file: $Path" }
        $stream.Position = 0x3C
        $peOffset = $reader.ReadUInt32()
        $stream.Position = $peOffset
        if ($reader.ReadUInt32() -ne 0x4550) { throw "Invalid PE header: $Path" }
        return $reader.ReadUInt16()
    } finally { $stream.Dispose() }
}

function Get-PeLargeAddressAware([string]$Path) {
    $stream = [IO.File]::OpenRead($Path)
    try {
        $reader = New-Object IO.BinaryReader($stream)
        if ($reader.ReadUInt16() -ne 0x5A4D) { throw "Not a PE file: $Path" }
        $stream.Position = 0x3C
        $peOffset = $reader.ReadUInt32()
        $stream.Position = $peOffset + 22
        return (($reader.ReadUInt16() -band 0x20) -ne 0)
    } finally { $stream.Dispose() }
}

function Save-ThreadDump([int]$ProcessId, [string]$Path, [bool]$TargetIsX86) {
    $windowsDir = $env:WINDIR
    $subdir = if ($TargetIsX86) { 'SysWOW64' } else { 'System32' }
    $powerShell = Join-Path $windowsDir "$subdir\WindowsPowerShell\v1.0\powershell.exe"
    if (-not (Test-Path -LiteralPath $powerShell -PathType Leaf)) {
        throw "Windows PowerShell $subdir not found: $powerShell"
    }
    $worker = Join-Path $toolDir 'thread-dump-worker.ps1'
    $workerOutput = & $powerShell -NoProfile -ExecutionPolicy Bypass -File $worker -TargetPid $ProcessId -OutputPath $Path 2>&1 | Out-String
    if ($LASTEXITCODE -ne 0 -or -not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        throw "Thread dump worker failed for PID $ProcessId (x86=$TargetIsX86): $workerOutput"
    }
}

function Get-DumpArchitecture([string]$Path) {
    $bytes = [IO.File]::ReadAllBytes($Path)
    if ($bytes.Length -lt 32 -or [BitConverter]::ToUInt32($bytes, 0) -ne 0x504d444d) {
        throw "Invalid minidump: $Path"
    }
    $count = [BitConverter]::ToUInt32($bytes, 8)
    $directoryRva = [BitConverter]::ToUInt32($bytes, 12)
    for ($index = 0; $index -lt $count; $index++) {
        $offset = [int]$directoryRva + 12 * $index
        if ($offset + 12 -gt $bytes.Length) { throw "Truncated minidump: $Path" }
        if ([BitConverter]::ToUInt32($bytes, $offset) -eq 7) {
            $dataRva = [BitConverter]::ToUInt32($bytes, $offset + 8)
            if ($dataRva + 2 -gt $bytes.Length) { throw "Missing system info: $Path" }
            return [BitConverter]::ToUInt16($bytes, [int]$dataRva)
        }
    }
    throw "System info stream not found: $Path"
}

function Build-Payload {
    if (Test-Path -LiteralPath $stageDir) { Remove-Item -LiteralPath $stageDir -Recurse -Force }
    [void][IO.Directory]::CreateDirectory($stageDir)
    $upstreamZip = Get-PinnedArchive 'L4D2-Remix-CompatibilityMod-1.2.0.zip' $upstreamUrl $upstreamHash
    $baseZip = Get-PinnedArchive 'l4d2-rtx-base-mod-723bfb0f.zip' $baseUrl $baseHash
    $ldbZip = Get-PinnedArchive 'l4d2-bridge-v1.3.5.zip' $ldbUrl $ldbHash
    $upstreamExtract = Join-Path $stageDir 'upstream'
    $baseExtract = Join-Path $stageDir 'base'
    $ldbExtract = Join-Path $stageDir 'ldb'
    Write-Host 'Extracting pinned RTX release, base mod and LDB v1.3.5 ...'
    Expand-Archive -LiteralPath $upstreamZip -DestinationPath $upstreamExtract -Force
    Expand-Archive -LiteralPath $baseZip -DestinationPath $baseExtract -Force
    Expand-Archive -LiteralPath $ldbZip -DestinationPath $ldbExtract -Force
    $source = Join-Path $upstreamExtract 'L4D2-Remix-CompatibilityMod'
    $baseSource = Join-Path $baseExtract "l4d2-rtx-base-mod-$baseCommit\mods\l4d2rtx"
    if (-not (Test-Path -LiteralPath $source -PathType Container) -or
        -not (Test-Path -LiteralPath (Join-Path $baseSource '_compatibility.usda') -PathType Leaf)) {
        throw 'Upstream archive layout changed'
    }
    $payload = Join-Path $stageDir 'payload'
    [void][IO.Directory]::CreateDirectory($payload)
    Copy-Item -Path (Join-Path $source '*') -Destination $payload -Recurse -Force
    $baseTarget = Join-Path $payload 'rtx-remix\mods\l4d2rtx'
    [void][IO.Directory]::CreateDirectory($baseTarget)
    Copy-Item -Path (Join-Path $baseSource '*') -Destination $baseTarget -Recurse -Force

    # The Mod resolves Remix API from the module named d3d9.dll. Use the
    # pinned LDB client at that exact name and let its x64 Host own Remix.
    $hostTarget = Join-Path $payload 'bin\.l4d2bridge'
    [void][IO.Directory]::CreateDirectory($hostTarget)
    Copy-Item -Path (Join-Path $ldbExtract 'bin\.l4d2bridge\*') -Destination $hostTarget -Recurse -Force
    Copy-Item -LiteralPath (Join-Path $ldbExtract 'bin\dxvk_d3d9.dll') -Destination (Join-Path $payload 'bin\d3d9.dll') -Force
    $runtimeSource = Join-Path $payload 'bin\.trex'
    foreach ($file in @(Get-ChildItem -LiteralPath $runtimeSource -File -Recurse)) {
        $relative = $file.FullName.Substring($runtimeSource.Length + 1)
        if ($relative -in @('NvRemixBridge.exe', 'NvRemixBridge.pdb', 'bridge.conf', 'd3d9_runtime_pdb.zip', 'd3d9.pdb')) { continue }
        $target = Join-Path $hostTarget $relative
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
        Copy-Item -LiteralPath $file.FullName -Destination $target -Force
    }
    Remove-Item -LiteralPath $runtimeSource -Recurse -Force
    $bridgeConfig = Join-Path $hostTarget 'bridge.conf'
    $bridgeText = [IO.File]::ReadAllText($bridgeConfig)
    $bridgeSettings = [ordered]@{
        'server.useVanillaDxvk' = 'False'
        'exposeRemixApi' = 'True'
        'forceX64Server' = 'True'
        'client.testX86Server' = 'False'
        'server.presenterWindow' = 'False'
        'client.pageBlockRetentionPolicy' = 'keep'
        'server.colorDiagnostics' = 'False'
    }
    foreach ($key in $bridgeSettings.Keys) {
        $bridgeText = [regex]::Replace($bridgeText, "(?m)^\s*$([regex]::Escape($key))\s*=.*(?:\r?\n|$)", '')
    }
    $bridgeLines = foreach ($key in $bridgeSettings.Keys) { "$key = $($bridgeSettings[$key])" }
    $bridgeText = $bridgeText.TrimEnd() + "`r`n`r`n# B580 LDB + Remix transport experiment`r`n" + ($bridgeLines -join "`r`n") + "`r`n"
    [IO.File]::WriteAllText($bridgeConfig, $bridgeText, (New-Object System.Text.UTF8Encoding($false)))

    # PS 3.0 removed the repeated pixel-shader-load warnings in the previous
    # run. Keep it while testing a smaller ray-tracing workload.
    $dxvkConfig = Join-Path $payload 'dxvk.conf'
    $dxvkText = [IO.File]::ReadAllText($dxvkConfig)
    $dxvkText = [regex]::Replace($dxvkText, '(?m)^\s*d3d9\.psShaderModel\s*=.*(?:\r?\n|$)', '')
    $dxvkText = $dxvkText.TrimEnd() + "`r`n`r`n# B580 shader comparison`r`nd3d9.psShaderModel = 3`r`n"
    [IO.File]::WriteAllText($dxvkConfig, $dxvkText, (New-Object System.Text.UTF8Encoding($false)))

    $rtxConfig = Join-Path $payload 'rtx.conf'
    $originalConfig = [IO.File]::ReadAllText($rtxConfig)
    $settings = [ordered]@{
        'rtx.dlssPreset' = '2'
        'rtx.upscalerType' = '3'
        'rtx.enableRayReconstruction' = 'False'
        'rtx.dlfg.enable' = 'False'
        'rtx.reflexMode' = '0'
        'rtx.isReflexEnabled' = 'False'
        'rtx.integrateIndirectMode' = '0'
        'rtx.graphicsPreset' = '4'
        'rtx.pathMinBounces' = '0'
        'rtx.pathMaxBounces' = '2'
    }
    foreach ($key in $settings.Keys) {
        $originalConfig = [regex]::Replace($originalConfig, "(?m)^\s*$([regex]::Escape($key))\s*=.*(?:\r?\n|$)", '')
    }
    $lines = foreach ($key in $settings.Keys) { "$key = $($settings[$key])" }
    $newConfig = $originalConfig.TrimEnd() + "`r`n`r`n# Arc B580 LDB transport overrides`r`n" + ($lines -join "`r`n") + "`r`n"
    [IO.File]::WriteAllText($rtxConfig, $newConfig, (New-Object System.Text.UTF8Encoding($false)))

    $machines = [ordered]@{
        'bin\d3d9.dll' = 0x14C
        'l4d2-rtx.dll' = 0x14C
        'bin\.l4d2bridge\L4D2Bridge64.exe' = 0x8664
        'bin\.l4d2bridge\d3d9.dll' = 0x8664
    }
    foreach ($relative in $machines.Keys) {
        $found = Get-PeMachine (Join-Path $payload $relative)
        if ($found -ne $machines[$relative]) { throw "Wrong PE architecture: $relative ($found)" }
    }
    return $payload
}

function Is-Special([string]$Relative) {
    foreach ($special in $specialPaths) {
        if ($Relative.Equals($special, [StringComparison]::OrdinalIgnoreCase) -or
            $Relative.StartsWith("$special\", [StringComparison]::OrdinalIgnoreCase)) { return $true }
    }
    return $false
}

function Install-Overlay([string]$Game, [string]$Payload) {
    $gameDrive = New-Object IO.DriveInfo([IO.Path]::GetPathRoot($Game))
    if ($gameDrive.AvailableFreeSpace -lt 2147483648) {
        throw 'The game drive needs at least 2 GB free space for the LDB + Remix test overlay.'
    }
    $backupRoot = Join-Path $Game '.b580-rtx-test-backup'
    $statePath = Join-Path $backupRoot 'state.json'
    if (Test-Path -LiteralPath $statePath) { throw "Active backup exists: $statePath" }
    if (Test-Path -LiteralPath $activeFile) { throw "Active test exists: $activeFile" }
    if (Test-Path -LiteralPath $backupRoot) { Remove-Item -LiteralPath $backupRoot -Recurse -Force }
    [void][IO.Directory]::CreateDirectory($backupRoot)
    $specialMeta = @()
    foreach ($relative in $specialPaths) {
        $specialMeta += [ordered]@{ path = $relative; existed = [bool](Test-Path -LiteralPath (Join-Path $Game $relative)) }
    }
    $regularMeta = @()
    $stagedFiles = @(Get-ChildItem -LiteralPath $Payload -File -Recurse)
    foreach ($file in $stagedFiles) {
        $relative = $file.FullName.Substring($Payload.Length + 1)
        if (Is-Special $relative) { continue }
        $target = Join-Path $Game $relative
        $existed = Test-Path -LiteralPath $target -PathType Leaf
        $regularMeta += [ordered]@{ path = $relative; existed = [bool]$existed }
        if ($existed) {
            $backupFile = Join-Path $backupRoot "files\$relative"
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($backupFile))
            Copy-Item -LiteralPath $target -Destination $backupFile -Force
        }
    }
    $state = [ordered]@{
        schema = 1
        startedUtc = (Get-Date).ToUniversalTime().ToString('o')
        upstreamSha256 = $upstreamHash
        ldbSha256 = $ldbHash
        baseModCommit = $baseCommit
        special = @($specialMeta)
        regular = @($regularMeta)
    }
    Write-JsonFile $state $statePath
    Write-JsonFile @{ gameDir = $Game } $activeFile
    foreach ($entry in $specialMeta) {
        if (-not $entry.existed) { continue }
        $sourcePath = Join-Path $Game $entry.path
        $backupPath = Join-Path $backupRoot "trees\$($entry.path)"
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($backupPath))
        Move-Item -LiteralPath $sourcePath -Destination $backupPath
    }
    foreach ($file in $stagedFiles) {
        $relative = $file.FullName.Substring($Payload.Length + 1)
        $target = Join-Path $Game $relative
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
        Copy-Item -LiteralPath $file.FullName -Destination $target -Force
    }
    # The upstream Mod opens this file directly and does not create its parent.
    [void][IO.Directory]::CreateDirectory((Join-Path $Game 'rtx_comp'))
    if ((Get-Sha256 (Join-Path $Game 'bin\d3d9.dll')) -ne 'ae8906df81576797693f3b7a60a325f08dddcab38a320eff46ad9e326a2d3aba' -or
        (Get-Sha256 (Join-Path $Game 'bin\.l4d2bridge\d3d9.dll')) -ne '9c099dcf0bd6eba4fbba50958cd08865cb752a60f73aa095121292633e7bef23' -or
        (Test-Path -LiteralPath (Join-Path $Game 'bin\dxvk_d3d9.dll')) -or
        (Test-Path -LiteralPath (Join-Path $Game 'bin\.trex'))) {
        throw 'LDB Client or Remix runtime installation failed'
    }
    Write-Host 'LDB + RTX Remix transport experiment installed. Existing files have recoverable backups.'
}

function Get-ActiveGame([string]$Requested) {
    if ($Requested -and $Requested.Trim()) { return Assert-Game $Requested.Trim('"') }
    if (-not (Test-Path -LiteralPath $activeFile -PathType Leaf)) {
        throw "No active session file found. Pass the game directory to Recover-B580-RTX-Test.cmd."
    }
    $active = Get-Content -LiteralPath $activeFile -Raw | ConvertFrom-Json
    return Assert-Game $active.gameDir
}

function Isolate-VisualPlugin([string]$Game) {
    $backupRoot = Join-Path $Game '.b580-rtx-test-backup'
    $manifestPath = Join-Path $backupRoot 'visual-isolation.json'
    $bin = Join-Path $Game 'bin'
    $candidates = @()
    if (Test-Path -LiteralPath $bin -PathType Container) {
        $candidates = @(Get-ChildItem -LiteralPath $bin -File -Recurse -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -match '^L4D2Visual.*\.(dll|asi)$' })
    }
    $relativePaths = @($candidates | ForEach-Object { $_.FullName.Substring($Game.Length + 1) })
    Write-JsonFile @{ files = $relativePaths } $manifestPath
    foreach ($relative in $relativePaths) {
        $source = Join-Path $Game $relative
        $target = Join-Path $backupRoot "visual-plugin\$relative"
        [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
        Move-Item -LiteralPath $source -Destination $target
    }
    Write-Host "Temporarily isolated $($relativePaths.Count) L4D2Visual plugin file(s)."
}

function Retain-VisualPlugin([string]$Game) {
    $manifestPath = Join-Path $Game '.b580-rtx-test-backup\visual-isolation.json'
    $bin = Join-Path $Game 'bin'
    $retainedFiles = @()
    if (Test-Path -LiteralPath $bin -PathType Container) {
        $retainedFiles = @(Get-ChildItem -LiteralPath $bin -File -Recurse -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -match '^L4D2Visual.*\.(dll|asi)$' } |
            ForEach-Object { $_.FullName.Substring($Game.Length + 1) })
    }
    Write-JsonFile @{ files = @(); retainedFiles = $retainedFiles; mode = 'retained-for-control' } $manifestPath
    Write-Host "Retained $($retainedFiles.Count) L4D2Visual plugin file(s) for control run."
}

function Collect-Evidence([string]$Game, [string]$ExitDescription, [object]$RuntimeEvidence = $null) {
    $statePath = Join-Path $Game '.b580-rtx-test-backup\state.json'
    $state = Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json
    $visualIsolationPath = Join-Path $Game '.b580-rtx-test-backup\visual-isolation.json'
    $visualIsolation = $null
    if (Test-Path -LiteralPath $visualIsolationPath -PathType Leaf) {
        $visualIsolation = Get-Content -LiteralPath $visualIsolationPath -Raw | ConvertFrom-Json
    }
    $stamp = (Get-Date).ToUniversalTime().ToString('yyyyMMdd-HHmmss')
    $folder = Join-Path $resultsDir "rtx-ldb-b580-$stamp"
    [void][IO.Directory]::CreateDirectory($folder)
    $windowStart = ([datetime]::Parse($state.startedUtc)).ToUniversalTime()
    $copied = @()
    foreach ($relativeRoot in @('rtx-remix\logs', 'rtx_comp', 'L4D2BridgeLogs', 'bin\.l4d2bridge\logs')) {
        $logRoot = Join-Path $Game $relativeRoot
        if (-not (Test-Path -LiteralPath $logRoot -PathType Container)) { continue }
        foreach ($file in @(Get-ChildItem -LiteralPath $logRoot -File -Recurse -ErrorAction SilentlyContinue)) {
            if ($file.LastWriteTimeUtc -lt $windowStart) { continue }
            $relative = $file.FullName.Substring($Game.Length + 1)
            $target = Join-Path $folder $relative
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
            if ($file.Length -le 12582912 -and $file.Extension -ne '.dmp') {
                Copy-Item -LiteralPath $file.FullName -Destination $target -Force
                $copied += $relative
            } elseif ($file.Extension -in @('.log', '.txt')) {
                Get-Content -LiteralPath $file.FullName -Tail 5000 | Set-Content -LiteralPath "$target.tail.txt" -Encoding UTF8
                $copied += "$relative.tail.txt"
            }
        }
    }
    $colorLog = Join-Path $Game 'bin\.l4d2bridge\l4d2-color-host.log'
    if (Test-Path -LiteralPath $colorLog -PathType Leaf) {
        $target = Join-Path $folder 'l4d2-color-host.log'
        if ((Get-Item -LiteralPath $colorLog).Length -le 12582912) {
            Copy-Item -LiteralPath $colorLog -Destination $target -Force
            $copied += 'l4d2-color-host.log'
        } else {
            Get-Content -LiteralPath $colorLog -Tail 15000 | Set-Content -LiteralPath "$target.tail.txt" -Encoding UTF8
            $copied += 'l4d2-color-host.log.tail.txt'
        }
    }
    $hangRoot = Join-Path $Game '.b580-rtx-test-backup\hang-diagnostics'
    if (Test-Path -LiteralPath $hangRoot -PathType Container) {
        foreach ($file in @(Get-ChildItem -LiteralPath $hangRoot -File -Recurse -ErrorAction SilentlyContinue)) {
            # Thread-only dumps are normally small; do not silently produce a huge upload.
            if ($file.Length -gt 134217728) { continue }
            $relative = "hang-diagnostics\$($file.FullName.Substring($hangRoot.Length + 1))"
            $destination = Join-Path $folder $relative
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($destination))
            Copy-Item -LiteralPath $file.FullName -Destination $destination -Force
            $copied += $relative
        }
    }
    $gpus = @()
    try { $gpus = @(Get-CimInstance Win32_VideoController | Select-Object Name, DriverVersion) } catch { }
    $gameDllHashes = [ordered]@{}
    foreach ($relative in @('bin\engine.dll', 'bin\studiorender.dll', 'bin\shaderapidx9.dll', 'bin\materialsystem.dll', 'left4dead2\bin\client.dll', 'left4dead2\bin\server.dll')) {
        $modulePath = Join-Path $Game $relative
        if (Test-Path -LiteralPath $modulePath -PathType Leaf) {
            $gameDllHashes[$relative] = Get-Sha256 $modulePath
        }
    }
    $gameExe = Get-Item -LiteralPath (Join-Path $Game 'left4dead2.exe')
    $largeAddressAware = $null
    try { $largeAddressAware = Get-PeLargeAddressAware $gameExe.FullName } catch { }
    $report = [ordered]@{
        schema = 1
        startedUtc = $state.startedUtc
        collectedUtc = (Get-Date).ToUniversalTime().ToString('o')
        processExit = $ExitDescription
        upstreamSha256 = $state.upstreamSha256
        ldbSha256 = $state.ldbSha256
        baseModCommit = $state.baseModCommit
        gpu = $gpus
        gameExe = [ordered]@{
            sha256 = Get-Sha256 $gameExe.FullName
            bytes = $gameExe.Length
            fileVersion = $gameExe.VersionInfo.FileVersion
            largeAddressAware = $largeAddressAware
        }
        gameDllSha256 = $gameDllHashes
        copiedLogs = @($copied)
        runtimeEvidence = $RuntimeEvidence
        bridgeTransport = 'LDB-v1.3.5-client-host-with-xoxor4d-Remix-runtime'
        testProfile = 'manual-c1m1-map-start-x86-thread-hang-control'
        visualPluginIsolation = $visualIsolation
        retentionPolicy = 'keep; learned-aggressive disabled for Remix backend'
        settings = @('d3d9.psShaderModel=3', 'server.colorDiagnostics=False', 'rtx.dlssPreset=2', 'rtx.upscalerType=3', 'rtx.enableRayReconstruction=False', 'rtx.dlfg.enable=False', 'rtx.reflexMode=0', 'rtx.isReflexEnabled=False', 'rtx.integrateIndirectMode=0', 'rtx.graphicsPreset=4', 'rtx.pathMinBounces=0', 'rtx.pathMaxBounces=2', 'requested-resolution=1280x720', 'L4D2Visual=retained', 'map=manual')
    }
    Write-JsonFile $report (Join-Path $folder 'test-report.json')
    Copy-Item -LiteralPath (Join-Path $Game 'rtx.conf') -Destination (Join-Path $folder 'effective-rtx.conf') -Force
    Copy-Item -LiteralPath (Join-Path $Game 'dxvk.conf') -Destination (Join-Path $folder 'effective-dxvk.conf') -Force
    $zipPath = "$folder.zip"
    Compress-Archive -Path (Join-Path $folder '*') -DestinationPath $zipPath -Force
    Write-Host "Upload this result ZIP: $zipPath"
    return $zipPath
}

function Capture-HangDiagnostic([string]$Game, [object[]]$GameProcesses) {
    $stamp = (Get-Date).ToUniversalTime().ToString('yyyyMMdd-HHmmssfff')
    $directory = Join-Path $Game ".b580-rtx-test-backup\hang-diagnostics\snapshot-$stamp"
    [void][IO.Directory]::CreateDirectory($directory)
    $result = [ordered]@{ capturedUtc = (Get-Date).ToUniversalTime().ToString('o'); processes = @() }
    $targets = @($GameProcesses) + @(Get-Process -Name 'L4D2Bridge64' -ErrorAction SilentlyContinue)
    foreach ($target in $targets) {
        $targetIsX86 = $target.ProcessName -eq 'left4dead2'
        $expectedArchitecture = if ($targetIsX86) { 'x86' } else { 'x64' }
        $record = [ordered]@{
            name = $target.ProcessName
            pid = $target.Id
            expectedArchitecture = $expectedArchitecture
            privateBytes = 0
            threads = @()
            threadError = ''
            dump = ''
            dumpBytes = 0
            dumpArchitecture = -1
            error = ''
        }
        try { $record.privateBytes = [long]$target.PrivateMemorySize64 } catch { }
        try {
            $threadRecords = @()
            foreach ($thread in $target.Threads) {
                $waitReason = ''
                if ($thread.ThreadState -eq 'Wait') {
                    try { $waitReason = $thread.WaitReason.ToString() } catch { }
                }
                $threadRecords += [ordered]@{
                    tid = $thread.Id
                    state = $thread.ThreadState.ToString()
                    waitReason = $waitReason
                }
            }
            $record.threads = $threadRecords
        } catch { $record.threadError = $_.Exception.Message }
        $name = "$($target.ProcessName)-$($target.Id).dmp"
        $dumpPath = Join-Path $directory $name
        try {
            Save-ThreadDump $target.Id $dumpPath $targetIsX86
            $record.dump = $name
            $record.dumpBytes = (Get-Item -LiteralPath $dumpPath).Length
            $record.dumpArchitecture = Get-DumpArchitecture $dumpPath
            if (($targetIsX86 -and $record.dumpArchitecture -ne 0) -or
                (-not $targetIsX86 -and $record.dumpArchitecture -ne 9)) {
                throw "Unexpected dump architecture $($record.dumpArchitecture) for $($target.ProcessName)"
            }
        } catch {
            $record.error = $_.Exception.Message
            if ($dumpPath -and (Test-Path -LiteralPath $dumpPath -PathType Leaf)) {
                Remove-Item -LiteralPath $dumpPath -Force
            }
        }
        $result.processes += $record
    }
    Write-JsonFile $result (Join-Path $directory 'capture-report.json')
    return $result
}

function Watch-Runtime([string]$Game, [object]$LaunchedProcess) {
    $observedProcesses = New-Object 'System.Collections.Generic.List[object]'
    $observedModules = New-Object 'System.Collections.Generic.List[object]'
    $seenProcesses = @{}
    $seenModules = @{}
    $moduleInspectionError = ''
    $gamePeakVirtualBytes = [long]0
    $gamePeakPrivateBytes = [long]0
    $hostPeakPrivateBytes = [long]0
    $exitSeenAt = $null
    $startedAt = Get-Date
    $nonResponsiveSince = $null
    $lastStageProbe = [datetime]::MinValue
    $stageSamples = New-Object 'System.Collections.Generic.List[object]'
    $hostNewGameSeen = $false
    $mapDataSeen = $false
    $rayDispatchSeen = $false
    $deviceLostSeen = $false
    $hangCapture = $null
    $hangDirectory = Join-Path $Game '.b580-rtx-test-backup\hang-diagnostics'
    [void][IO.Directory]::CreateDirectory($hangDirectory)
    $wantedModules = @('d3d9.dll', 'dxvk_d3d9.dll', 'winmm.dll', 'l4d2-rtx.dll', 'shaderapidx9.dll', 'shaderapivk.dll')
    while ($true) {
        $gameProcesses = @(Get-Process -Name 'left4dead2' -ErrorAction SilentlyContinue)
        foreach ($processName in @('left4dead2', 'NvRemixBridge', 'L4D2Bridge64')) {
            foreach ($running in @(Get-Process -Name $processName -ErrorAction SilentlyContinue)) {
                $key = "$processName/$($running.Id)"
                if (-not $seenProcesses.ContainsKey($key)) {
                    $seenProcesses[$key] = $true
                    $observedProcesses.Add([ordered]@{ name = $processName; pid = $running.Id; observedUtc = (Get-Date).ToUniversalTime().ToString('o') })
                }
                try {
                    if ($processName -eq 'left4dead2') {
                        $gamePeakVirtualBytes = [Math]::Max($gamePeakVirtualBytes, [long]$running.VirtualMemorySize64)
                        $gamePeakPrivateBytes = [Math]::Max($gamePeakPrivateBytes, [long]$running.PrivateMemorySize64)
                    } elseif ($processName -eq 'L4D2Bridge64') {
                        $hostPeakPrivateBytes = [Math]::Max($hostPeakPrivateBytes, [long]$running.PrivateMemorySize64)
                    }
                } catch { }
                if ($processName -ne 'left4dead2') { continue }
                try {
                    foreach ($module in $running.Modules) {
                        if ($module.ModuleName -notin $wantedModules) { continue }
                        $moduleKey = "$($running.Id)/$($module.FileName)"
                        if ($seenModules.ContainsKey($moduleKey)) { continue }
                        $seenModules[$moduleKey] = $true
                        $moduleHash = ''
                        if (Test-Path -LiteralPath $module.FileName -PathType Leaf) {
                            $moduleHash = Get-Sha256 $module.FileName
                        }
                        $observedModules.Add([ordered]@{ pid = $running.Id; name = $module.ModuleName; path = $module.FileName; sha256 = $moduleHash })
                    }
                } catch {
                    $moduleInspectionError = $_.Exception.Message
                }
            }
        }
        if (((Get-Date) - $lastStageProbe).TotalSeconds -ge 5) {
            $lastStageProbe = Get-Date
            $modLog = Join-Path $Game 'rtx_comp\logfile.txt'
            $remixLog = Join-Path $Game 'rtx-remix\logs\remix-dxvk.log'
            $modBytes = [long]0
            $remixBytes = [long]0
            try {
                if (Test-Path -LiteralPath $modLog -PathType Leaf) {
                    $modBytes = (Get-Item -LiteralPath $modLog).Length
                    if (-not $hostNewGameSeen -or -not $mapDataSeen) {
                        $modText = Get-Content -LiteralPath $modLog -Raw -ErrorAction Stop
                        if ($modText -match '---- Host_NewGame ----') { $hostNewGameSeen = $true }
                        if ($modText -match 'c1m1_hotel_(commentary|entities)') { $mapDataSeen = $true }
                    }
                }
                if (Test-Path -LiteralPath $remixLog -PathType Leaf) {
                    $remixBytes = (Get-Item -LiteralPath $remixLog).Length
                    if (-not $rayDispatchSeen -or -not $deviceLostSeen) {
                        $remixTail = Get-Content -LiteralPath $remixLog -Tail 80 -ErrorAction Stop | Out-String
                        if ($remixTail -match 'Integrate Indirect Mode: .* - activated') { $rayDispatchSeen = $true }
                        if ($remixTail -match 'VK_ERROR_DEVICE_LOST') { $deviceLostSeen = $true }
                    }
                }
            } catch { }
            $gameCpuSeconds = @()
            foreach ($running in $gameProcesses) {
                try { $gameCpuSeconds += [double]$running.CPU }
                catch { $gameCpuSeconds += -1.0 }
            }
            $hostProcesses = @(Get-Process -Name 'L4D2Bridge64' -ErrorAction SilentlyContinue)
            $hostCpuSeconds = @()
            foreach ($running in $hostProcesses) {
                try { $hostCpuSeconds += [double]$running.CPU }
                catch { $hostCpuSeconds += -1.0 }
            }
            $nonResponsiveSeconds = 0
            if ($null -ne $nonResponsiveSince) {
                $nonResponsiveSeconds = [int](((Get-Date) - $nonResponsiveSince).TotalSeconds)
            }
            $sample = [ordered]@{
                utc = (Get-Date).ToUniversalTime().ToString('o')
                elapsedSeconds = [int](((Get-Date) - $startedAt).TotalSeconds)
                gamePids = @($gameProcesses | ForEach-Object { $_.Id })
                hostPids = @($hostProcesses | ForEach-Object { $_.Id })
                gameCpuSeconds = $gameCpuSeconds
                hostCpuSeconds = $hostCpuSeconds
                nonResponsiveSeconds = $nonResponsiveSeconds
                modLogBytes = $modBytes
                remixLogBytes = $remixBytes
                hostNewGame = $hostNewGameSeen
                mapData = $mapDataSeen
                rayDispatch = $rayDispatchSeen
                deviceLost = $deviceLostSeen
            }
            $stageSamples.Add($sample)
            Write-JsonFile @{ samples = @($stageSamples.ToArray()); hangCapture = $hangCapture } (Join-Path $hangDirectory 'stage-progress.json')
        }
        $gameUnresponsive = $false
        foreach ($running in $gameProcesses) {
            try {
                if ($running.MainWindowHandle -ne [IntPtr]::Zero -and -not $running.Responding) {
                    $gameUnresponsive = $true
                    break
                }
            } catch { }
        }
        if ($gameUnresponsive) {
            if ($null -eq $nonResponsiveSince) { $nonResponsiveSince = Get-Date }
        } else {
            $nonResponsiveSince = $null
        }
        if ($null -eq $hangCapture -and -not $hostNewGameSeen -and $gameProcesses.Count -gt 0 -and
            $null -ne $nonResponsiveSince -and ((Get-Date) - $nonResponsiveSince).TotalSeconds -ge 60) {
            Write-Host 'Game has not processed window messages for 60 seconds. Saving game and Host thread diagnostics...'
            $hangCapture = Capture-HangDiagnostic $Game $gameProcesses
            Write-Host 'Thread diagnostics saved. You may close the game if it remains stuck.'
        }
        $LaunchedProcess.Refresh()
        if ($LaunchedProcess.HasExited -and $null -eq $exitSeenAt) { $exitSeenAt = Get-Date }
        # Steam may briefly relaunch the game after the directly started process exits.
        if ($null -ne $exitSeenAt -and $gameProcesses.Count -eq 0 -and
            ((Get-Date) - $exitSeenAt).TotalSeconds -ge 15) { break }
        Start-Sleep -Seconds 1
    }
    $moduleNames = @($observedModules.ToArray() | ForEach-Object { $_.name.ToLowerInvariant() })
    $processNames = @($observedProcesses.ToArray() | ForEach-Object { $_.name.ToLowerInvariant() })
    $chainStatus = 'unverified'
    if ('nvremixbridge' -in $processNames -or 'shaderapivk.dll' -in $moduleNames -or
        'dxvk_d3d9.dll' -in $moduleNames) {
        $chainStatus = 'mixed-or-wrong-renderer'
    } elseif ('l4d2bridge64' -in $processNames -and 'shaderapidx9.dll' -in $moduleNames -and
             'd3d9.dll' -in $moduleNames) {
        $chainStatus = 'ldb-remix-chain-observed'
    }
    return [ordered]@{
        chainStatus = $chainStatus
        observedProcesses = @($observedProcesses.ToArray())
        observedModules = @($observedModules.ToArray())
        moduleInspectionError = $moduleInspectionError
        gamePeakVirtualBytes = $gamePeakVirtualBytes
        gamePeakPrivateBytes = $gamePeakPrivateBytes
        hostPeakPrivateBytes = $hostPeakPrivateBytes
        stageSamples = @($stageSamples.ToArray())
        hangCapture = $hangCapture
        ldbClientSha256AfterRun = Get-Sha256 (Join-Path $Game 'bin\d3d9.dll')
        remixRuntimeSha256AfterRun = Get-Sha256 (Join-Path $Game 'bin\.l4d2bridge\d3d9.dll')
    }
}

function Restore-Overlay([string]$Game) {
    Assert-NoGameProcess
    $backupRoot = Join-Path $Game '.b580-rtx-test-backup'
    $statePath = Join-Path $backupRoot 'state.json'
    if (-not (Test-Path -LiteralPath $statePath -PathType Leaf)) { throw "Backup state not found: $statePath" }
    $state = Get-Content -LiteralPath $statePath -Raw | ConvertFrom-Json
    foreach ($entry in @($state.regular)) {
        $target = Join-Path $Game $entry.path
        $backupFile = Join-Path $backupRoot "files\$($entry.path)"
        if ($entry.existed) {
            if (-not (Test-Path -LiteralPath $backupFile -PathType Leaf)) { throw "Missing original backup: $backupFile" }
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
            Copy-Item -LiteralPath $backupFile -Destination $target -Force
        } elseif (Test-Path -LiteralPath $target -PathType Leaf) {
            Remove-Item -LiteralPath $target -Force
        }
    }
    foreach ($entry in @($state.special)) {
        $target = Join-Path $Game $entry.path
        $backupPath = Join-Path $backupRoot "trees\$($entry.path)"
        if (Test-Path -LiteralPath $backupPath) {
            if (Test-Path -LiteralPath $target) { Remove-Item -LiteralPath $target -Recurse -Force }
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
            Move-Item -LiteralPath $backupPath -Destination $target
        } elseif (-not $entry.existed -and (Test-Path -LiteralPath $target)) {
            Remove-Item -LiteralPath $target -Recurse -Force
        }
    }
    $visualIsolationPath = Join-Path $backupRoot 'visual-isolation.json'
    if (Test-Path -LiteralPath $visualIsolationPath -PathType Leaf) {
        $visualIsolation = Get-Content -LiteralPath $visualIsolationPath -Raw | ConvertFrom-Json
        foreach ($relative in @($visualIsolation.files)) {
            $source = Join-Path $backupRoot "visual-plugin\$relative"
            $target = Join-Path $Game $relative
            if (Test-Path -LiteralPath $source -PathType Leaf) {
                if (Test-Path -LiteralPath $target) { throw "Visual plugin restore target already exists: $target" }
                [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target))
                Move-Item -LiteralPath $source -Destination $target
            }
        }
    }
    Remove-Item -LiteralPath $backupRoot -Recurse -Force
    if (Test-Path -LiteralPath $activeFile) { Remove-Item -LiteralPath $activeFile -Force }
    Write-Host 'Original game files restored.'
}

try {
    if ($Mode -eq 'Snapshot') {
        $game = Get-ActiveGame $GameDir
        $gameProcesses = @(Get-Process -Name 'left4dead2' -ErrorAction SilentlyContinue)
        if ($gameProcesses.Count -eq 0) { throw 'Game is not running; a live thread snapshot cannot be taken.' }
        $snapshot = Capture-HangDiagnostic $game $gameProcesses
        Write-Host "Saved live thread snapshot at $($snapshot.capturedUtc). Close the game to finish the main test and collect one result ZIP."
        exit 0
    }
    if ($Mode -eq 'Recover') {
        $game = Get-ActiveGame $GameDir
        Assert-NoGameProcess
        try { [void](Collect-Evidence $game 'recovered-after-interrupted-script') }
        finally { Restore-Overlay $game }
        exit 0
    }
    if (Test-Path -LiteralPath $activeFile) { throw "Restore the previous test first: $activeFile" }
    $game = ''
    if ($Mode -eq 'Run') {
        $game = Resolve-Game $GameDir
        Assert-NoGameProcess
    }
    $payload = Build-Payload
    if ($Mode -eq 'Verify') {
        $fixture = Join-Path $toolDir 'verify-fixture'
        if (Test-Path -LiteralPath $fixture) { Remove-Item -LiteralPath $fixture -Recurse -Force }
        [void][IO.Directory]::CreateDirectory((Join-Path $fixture 'bin'))
        [void][IO.Directory]::CreateDirectory((Join-Path $fixture 'bin\.trex'))
        [void][IO.Directory]::CreateDirectory((Join-Path $fixture 'bin\.l4d2bridge'))
        [void][IO.Directory]::CreateDirectory((Join-Path $fixture 'rtx_comp'))
        [void][IO.Directory]::CreateDirectory((Join-Path $fixture 'rtx-remix\logs'))
        [void][IO.Directory]::CreateDirectory((Join-Path $fixture 'rtx-remix\mods\unrelated'))
        [IO.File]::WriteAllText((Join-Path $fixture 'left4dead2.exe'), 'fixture')
        [IO.File]::WriteAllText((Join-Path $fixture 'dxgi.dll'), 'original-root-hook')
        [IO.File]::WriteAllText((Join-Path $fixture 'user.conf'), 'original-user-settings')
        [IO.File]::WriteAllText((Join-Path $fixture 'bin\d3d9.dll'), 'original-d3d9')
        [IO.File]::WriteAllText((Join-Path $fixture 'bin\dxvk_d3d9.dll'), 'original-ldb-client')
        [IO.File]::WriteAllText((Join-Path $fixture 'bin\.l4d2bridge\bridge.conf'), 'original-ldb-settings')
        [IO.File]::WriteAllText((Join-Path $fixture 'rtx_comp\old.log'), 'old-mod-log')
        [IO.File]::WriteAllText((Join-Path $fixture 'bin\.trex\original.txt'), 'original-trex')
        [IO.File]::WriteAllText((Join-Path $fixture 'rtx-remix\logs\old.log'), 'old-log')
        [IO.File]::WriteAllText((Join-Path $fixture 'rtx-remix\mods\unrelated\old.txt'), 'original-other-mod')
        [IO.File]::WriteAllText((Join-Path $fixture 'rtx.conf'), 'original-rtx-conf')
        [IO.File]::WriteAllText((Join-Path $fixture 'dxvk.conf'), 'original-dxvk-conf')
        [void][IO.Directory]::CreateDirectory((Join-Path $fixture 'bin\neko\plugins'))
        [IO.File]::WriteAllText((Join-Path $fixture 'bin\neko\plugins\L4D2Visual.dll'), 'original-visual-plugin')
        try {
            Install-Overlay $fixture $payload
            Retain-VisualPlugin $fixture
            if (-not (Test-Path -LiteralPath (Join-Path $fixture 'bin\neko\plugins\L4D2Visual.dll'))) {
                throw 'L4D2Visual plugin control was not retained'
            }
            if ((Get-Content -LiteralPath (Join-Path $fixture 'rtx.conf') -Raw) -notmatch 'rtx.upscalerType = 3' -or
                (Get-Content -LiteralPath (Join-Path $fixture 'rtx.conf') -Raw) -notmatch 'rtx.graphicsPreset = 4' -or
                (Get-Content -LiteralPath (Join-Path $fixture 'rtx.conf') -Raw) -notmatch 'rtx.integrateIndirectMode = 0') {
                throw 'B580 config was not installed'
            }
            if ((Get-Content -LiteralPath (Join-Path $fixture 'dxvk.conf') -Raw) -notmatch 'd3d9.psShaderModel = 3') {
                throw 'PS 3.0 comparison config was not installed'
            }
            $activeBridgeConfig = Get-Content -LiteralPath (Join-Path $fixture 'bin\.l4d2bridge\bridge.conf') -Raw
            if ($activeBridgeConfig -notmatch 'server.useVanillaDxvk = False' -or
                $activeBridgeConfig -notmatch 'exposeRemixApi = True' -or
                $activeBridgeConfig -notmatch 'client.pageBlockRetentionPolicy = keep' -or
                $activeBridgeConfig -notmatch 'server.colorDiagnostics = False' -or
                (Test-Path -LiteralPath (Join-Path $fixture 'bin\.trex'))) {
                throw 'LDB + Remix transport settings were not installed'
            }
            [void][IO.Directory]::CreateDirectory((Join-Path $fixture 'rtx-remix\logs'))
            [void][IO.Directory]::CreateDirectory((Join-Path $fixture 'L4D2BridgeLogs\fixture-session'))
            [IO.File]::WriteAllText((Join-Path $fixture 'rtx-remix\logs\remix-dxvk.log'), 'fixture-runtime-log')
            [IO.File]::WriteAllText((Join-Path $fixture 'L4D2BridgeLogs\fixture-session\bridge-client.log'), 'fixture-ldb-log')
            [IO.File]::WriteAllText((Join-Path $fixture 'rtx_comp\logfile.txt'), 'fixture-mod-log')
            [void][IO.Directory]::CreateDirectory((Join-Path $fixture '.b580-rtx-test-backup\hang-diagnostics'))
            [IO.File]::WriteAllText((Join-Path $fixture '.b580-rtx-test-backup\hang-diagnostics\fixture.txt'), 'fixture-hang-report')
            $evidenceZip = Collect-Evidence $fixture 'fixture-exit-code-0'
            Add-Type -AssemblyName System.IO.Compression.FileSystem
            $evidenceArchive = [IO.Compression.ZipFile]::OpenRead($evidenceZip)
            try {
                $entryNames = @($evidenceArchive.Entries | ForEach-Object { $_.FullName.Replace('\', '/') })
                if ($entryNames -notcontains 'rtx-remix/logs/remix-dxvk.log' -or
                    $entryNames -notcontains 'L4D2BridgeLogs/fixture-session/bridge-client.log' -or
                    $entryNames -notcontains 'effective-dxvk.conf' -or
                    $entryNames -notcontains 'rtx_comp/logfile.txt' -or
                    $entryNames -notcontains 'hang-diagnostics/fixture.txt' -or
                    $entryNames -notcontains 'test-report.json') {
                    throw "Evidence ZIP omitted runtime log or report. Members: $($entryNames -join ', ')"
                }
            } finally { $evidenceArchive.Dispose() }
        } finally {
            if (Test-Path -LiteralPath (Join-Path $fixture '.b580-rtx-test-backup\state.json')) {
                Restore-Overlay $fixture
            }
        }
        if ((Get-Content -LiteralPath (Join-Path $fixture 'rtx.conf') -Raw) -ne 'original-rtx-conf' -or
            (Get-Content -LiteralPath (Join-Path $fixture 'dxvk.conf') -Raw) -ne 'original-dxvk-conf' -or
            (Get-Content -LiteralPath (Join-Path $fixture 'bin\neko\plugins\L4D2Visual.dll') -Raw) -ne 'original-visual-plugin' -or
            (Get-Content -LiteralPath (Join-Path $fixture 'bin\d3d9.dll') -Raw) -ne 'original-d3d9' -or
            (Get-Content -LiteralPath (Join-Path $fixture 'bin\dxvk_d3d9.dll') -Raw) -ne 'original-ldb-client' -or
            (Get-Content -LiteralPath (Join-Path $fixture 'bin\.l4d2bridge\bridge.conf') -Raw) -ne 'original-ldb-settings' -or
            (Get-Content -LiteralPath (Join-Path $fixture 'rtx_comp\old.log') -Raw) -ne 'old-mod-log' -or
            (Get-Content -LiteralPath (Join-Path $fixture 'bin\.trex\original.txt') -Raw) -ne 'original-trex' -or
            (Get-Content -LiteralPath (Join-Path $fixture 'dxgi.dll') -Raw) -ne 'original-root-hook' -or
            (Get-Content -LiteralPath (Join-Path $fixture 'user.conf') -Raw) -ne 'original-user-settings' -or
            (Get-Content -LiteralPath (Join-Path $fixture 'rtx-remix\logs\old.log') -Raw) -ne 'old-log' -or
            (Get-Content -LiteralPath (Join-Path $fixture 'rtx-remix\mods\unrelated\old.txt') -Raw) -ne 'original-other-mod' -or
            (Test-Path -LiteralPath (Join-Path $fixture 'rtx-remix\logs\remix-dxvk.log')) -or
            (Test-Path -LiteralPath (Join-Path $fixture 'rtx_comp\logfile.txt'))) {
            throw 'Overlay restore changed original files'
        }
        $probeCommand = [Convert]::ToBase64String([Text.Encoding]::Unicode.GetBytes('Start-Sleep -Seconds 30'))
        foreach ($probeBits in @(32, 64)) {
            $probeSubdir = if ($probeBits -eq 32) { 'SysWOW64' } else { 'System32' }
            $probeExe = Join-Path $env:WINDIR "$probeSubdir\WindowsPowerShell\v1.0\powershell.exe"
            $probe = Start-Process -FilePath $probeExe -ArgumentList @('-NoProfile', '-EncodedCommand', $probeCommand) -PassThru -WindowStyle Hidden
            try {
                $probeDump = Join-Path $fixture "thread-dump-probe-$probeBits.dmp"
                Save-ThreadDump $probe.Id $probeDump ($probeBits -eq 32)
                if ((Get-Item -LiteralPath $probeDump).Length -lt 1024) { throw 'Thread dump probe was empty' }
                $expectedArch = if ($probeBits -eq 32) { 0 } else { 9 }
                if ((Get-DumpArchitecture $probeDump) -ne $expectedArch) {
                    throw "Wrong thread dump architecture for $probeBits-bit process"
                }
            } finally {
                Stop-Process -Id $probe.Id -Force -ErrorAction SilentlyContinue
            }
        }
        Remove-Item -LiteralPath $fixture -Recurse -Force
        Write-Host 'PASS: pinned archives, reversible install, evidence ZIP and thread dump probe.'
        exit 0
    }
    $exitDescription = 'not-launched'
    $runtimeEvidence = $null
    try {
        Install-Overlay $game $payload
        Retain-VisualPlugin $game
        Write-Host 'Launching LDB + Remix transport experiment. Close the game when the test is finished.'
        $env:DXVK_RTX_CONFIG_FILE = Join-Path $game 'rtx.conf'
        $env:RTX_DLSS_PRESET = '2'
        $env:DXVK_UPSCALER_TYPE = '3'
        $env:DXVK_RAY_RECONSTRUCTION = '0'
        $env:RTX_DLFG_ENABLE = '0'
        $env:RTX_INTEGRATE_INDIRECT_MODE = '0'
        # In this materialsystem build, -dx9 is consulted in the gamepad UI
        # branch; the desktop branch only tests for -vulkan.
        $launchArgs = @('-insecure', '-steam', '-novid', '-gamepadui', '-dx9', '-w', '1280', '-h', '720', '-disable_d3d9_hacks', '-limitvsconst', '-softparticlesdefaultoff', '-disallowhwmorph', '-no_compressed_verts', '+mat_phong', '1')
        $process = Start-Process -FilePath (Join-Path $game 'left4dead2.exe') -WorkingDirectory $game -ArgumentList $launchArgs -PassThru
        $runtimeEvidence = Watch-Runtime $game $process
        $exitDescription = "exit-code-$($process.ExitCode)"
    } catch {
        $exitDescription = "script-error: $($_.Exception.Message)"
        Write-Warning $exitDescription
    } finally {
        if (Test-Path -LiteralPath (Join-Path $game '.b580-rtx-test-backup\state.json')) {
            try { [void](Collect-Evidence $game $exitDescription $runtimeEvidence) } catch { Write-Warning "Evidence collection failed: $_" }
            Restore-Overlay $game
        }
    }
    if ($exitDescription -ne 'exit-code-0') { exit 1 }
    exit 0
} catch {
    [Console]::Error.WriteLine($_.ToString())
    exit 1
} finally {
    if (Test-Path -LiteralPath $stageDir) { Remove-Item -LiteralPath $stageDir -Recurse -Force }
}
