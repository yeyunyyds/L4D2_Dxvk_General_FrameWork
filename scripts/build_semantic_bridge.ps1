# Isolated native build only: no releases, installation, or FSR dependency rebuild.
param([string]$Source='.research/semantic-bridge-source',[string]$VcVarsVer='14.29')
$ErrorActionPreference='Stop'
$repo=Split-Path $PSScriptRoot -Parent
$root=(Resolve-Path (Join-Path $repo $Source)).Path
$receipt=Get-Content (Join-Path $root 'capture-source.json') -Raw | ConvertFrom-Json
if (-not $receipt.semantic_observer_only) { throw 'Semantic receipt missing' }
foreach ($p in $receipt.semantic_sources_sha256.PSObject.Properties) {
  if ((Get-FileHash (Join-Path $root $p.Name) -Algorithm SHA256).Hash.ToLower() -ne $p.Value) { throw "Source hash mismatch: $($p.Name)" }
}
$env:L4D2_BRIDGE_BUILD_ID='semantic-observer+'+$receipt.build_fingerprint.Substring(0,16)
Push-Location (Join-Path $root 'bridge')
try {
  foreach ($role in @('x86','x64','x86_server')) {
    $arch=if ($role -eq 'x64') { 'x64' } else { 'x86' }
    $extra=if ($role -eq 'x86_server') { '-Dexperimental_x86_server=true' } else { '' }
    $command=". .\build_common.ps1; SetupVS -Platform $arch -VcVarsVer $VcVarsVer; & meson setup _semantic_$role --buildtype release --backend ninja $extra; if (`$LASTEXITCODE -ne 0) { exit `$LASTEXITCODE }; Copy-Item Directory.Build.Props _semantic_$role; & meson compile -C _semantic_$role; exit `$LASTEXITCODE"
    & powershell.exe -NoProfile -Command $command
    if ($LASTEXITCODE -ne 0) { throw "Native $role build failed" }
  }
} finally { Pop-Location }
