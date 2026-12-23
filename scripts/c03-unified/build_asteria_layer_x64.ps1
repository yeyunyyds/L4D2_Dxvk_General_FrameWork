# SPDX-License-Identifier: MIT
# ISOLATED native Windows x64 linked-Layer build attempt for pinned MIT source.
# No L4D2 game files, DLL installation, FFX dispatch, or generated Present.
# Call after ilammy/msvc-dev-cmd@v1 arch:x64 and after applying
# integration/fg/asteria-x64.patch to the locked upstream source tree.
param(
  [string]$SourceRoot = "pinned-asteria",
  [string]$Output = "build/asteria-c03-x64",
  [ValidateRange(1,4)][int]$CompileWorkers = 1
)
$ErrorActionPreference="Stop"
Set-StrictMode -Version Latest
$root=(Resolve-Path $SourceRoot).Path
if(!(Test-Path (Join-Path $root "Runtime/FrameGeneration/Layer/AsteriaFrameGenerationLayer.cpp"))){
 throw "Missing pinned Asteria source root"
}
$out=[System.IO.Path]::GetFullPath($Output)
New-Item -ItemType Directory -Path $out -Force | Out-Null
function Run([string]$command,[string[]]$options){
 & $command @options
 if($LASTEXITCODE -ne 0){throw "$command failed with exit $LASTEXITCODE"}
}
$pending=[Collections.Generic.List[object]]::new()
function FinishCompiles {
 if(!$pending.Count){return}
 Write-Host "C27_COMPILE_BATCH count=$($pending.Count) workers=$CompileWorkers"
 $results=@($pending | ForEach-Object -ThrottleLimit $CompileWorkers -Parallel {
   $opts=$_.Options
   & cl.exe @opts | Out-Host
   [pscustomobject]@{ObjectName=$_.ObjectName;Code=$LASTEXITCODE}
 })
 if($results.Count -ne $pending.Count){throw "Incomplete compiler batch"}
 foreach($result in $results){
   if($result.Code -ne 0){throw "Compile failed: $($result.ObjectName) exit=$($result.Code)"}
 }
 $pending.Clear()
}
function NativeCompile([string]$source,[string]$object,[string[]]$includes,
                       [string[]]$definitions=@()){
 $compilerArgs=@('/nologo','/c','/EHsc','/std:c++17','/MT','/O2','/DNOMINMAX',
                 '/D_DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR')
 $compilerArgs+=$definitions
 foreach($include in $includes){$compilerArgs+=('/I'+$include)}
 $compilerArgs+=('/Fo'+(Join-Path $out $object))
 $compilerArgs+=($source)
 if($compilerArgs.Count -lt 9 -or !(Test-Path $source)){
   throw "Invalid native compilation source or args for $object : $source"
 }
 Write-Host "NATIVE_COMPILE source=$source args=$($compilerArgs.Count)"
 if($CompileWorkers -eq 1){Run 'cl.exe' $compilerArgs;return}
 $pending.Add([pscustomobject]@{ObjectName=$object;Options=$compilerArgs})
}
$fg=Join-Path $root "Runtime/FrameGeneration"
$sdk=Join-Path $fg "Research/sdk-v1.1.4/sdk"
$port=Join-Path $fg "Port"
$layer=Join-Path $fg "Layer"
$research=Join-Path $fg "Research"
$researchCmake=Join-Path $research "CMakeLists.txt"
$cm=Get-Content $researchCmake -Raw
if(!$cm.Contains('set(FFX_PLATFORM_NAME x86)') -or
   !$cm.Contains('ffx_frameinterpolation_x86 ffx_opticalflow_x86')){
 throw "Pinned FFX CMake x86 ABI assumptions changed"
}
$cm=$cm.Replace('set(FFX_PLATFORM_NAME x86)','set(FFX_PLATFORM_NAME x64)')
$cm=$cm.Replace('ffx_frameinterpolation_x86 ffx_opticalflow_x86',
                'ffx_frameinterpolation_x64 ffx_opticalflow_x64')
Set-Content -Path $researchCmake -Value $cm -Encoding utf8
$fxBuild=Join-Path $out "ffx-core"
# Layer TU uses only the already patched and pinned source headers.
# Compile alongside the SDK; no generated SDK library is needed until link.
$includeSdk=Join-Path $sdk "include"
$layerIncludes=@((Join-Path $layer "ThirdParty/Vulkan-Headers/include"),
                  (Join-Path $root "Runtime/sdk/json"),
                  (Join-Path $port "include"),
                  (Join-Path $port "sources"),$includeSdk)
NativeCompile (Join-Path $layer "AsteriaFrameGenerationLayer.cpp") "AsteriaFrameGenerationLayer.obj" $layerIncludes
$early=$null
if($CompileWorkers -gt 1){
 $info=[Diagnostics.ProcessStartInfo]::new('cl.exe')
 $info.UseShellExecute=$false
 foreach($arg in $pending[0].Options){$info.ArgumentList.Add($arg)}
 $early=[Diagnostics.Process]::Start($info)
 $pending.Clear()
 Write-Host "C27_LAYER_OVERLAP pid=$($early.Id)"
}
try {
Run 'cmake' @('-S',$research,'-B',$fxBuild,'-G','Ninja',
             '-DCMAKE_BUILD_TYPE=Release')
Run 'cmake' @('--build',$fxBuild,'--config','Release','--parallel','4',
             '--target','ffx_frameinterpolation_x64','ffx_opticalflow_x64')
$coreFI=Join-Path $fxBuild "frameinterpolation/ffx_frameinterpolation_x64.lib"
$coreOF=Join-Path $fxBuild "opticalflow/ffx_opticalflow_x64.lib"
# Ninja+MSVC generated library placement may follow build type and cmake version.
foreach($lib in @($coreFI,$coreOF)){
 if(!(Test-Path $lib)){
  $name=[System.IO.Path]::GetFileName($lib)
  $found=Get-ChildItem $fxBuild -Recurse -Filter $name -File | Select-Object -First 1
  if(!$found){throw "Missing actual FFX x64 library: $name"}
  if($name -like "*interpolation*"){$coreFI=$found.FullName}
  else{$coreOF=$found.FullName}
 }
}
$vk=Join-Path $research "vulkan-headers-v1.3.250/include"

$shared=Join-Path $sdk "src/shared"
$backShared=Join-Path $sdk "src/backends/shared"
$component=Join-Path $sdk "src/components"
$shaders=Join-Path $port "Shaders"
$shaderIncludes=@((Join-Path $shaders "Generated"),$includeSdk,
                  $component,$backShared)
$shaderDefs=@('/DFFX_FI','/DFFX_OF')
NativeCompile (Join-Path $backShared "ffx_shader_blobs.cpp") "ffx_shader_blobs.obj" $shaderIncludes $shaderDefs
NativeCompile (Join-Path $backShared "blob_accessors/ffx_frameinterpolation_shaderblobs.cpp") "ffx_frameinterpolation_shaderblobs.obj" $shaderIncludes $shaderDefs
NativeCompile (Join-Path $backShared "blob_accessors/ffx_opticalflow_shaderblobs.cpp") "ffx_opticalflow_shaderblobs.obj" $shaderIncludes $shaderDefs
$shaderLib=Join-Path $out "AsteriaFGShaders-x64.lib"
$shaderObjects=@('ffx_shader_blobs.obj',
                 'ffx_frameinterpolation_shaderblobs.obj',
                 'ffx_opticalflow_shaderblobs.obj') |
               ForEach-Object {Join-Path $out $_}
FinishCompiles
Run 'lib.exe' (@('/nologo',('/out:'+$shaderLib))+$shaderObjects)
$backendIncludes=@((Join-Path $port "include"),$vk,$includeSdk,$shared,$backShared)
NativeCompile (Join-Path $port "sources/vk/ffx_vk.cpp") "ffx_vk.obj" $backendIncludes @('/DUNICODE','/D_UNICODE')
NativeCompile (Join-Path $port "AsteriaVkHandles.cpp") "AsteriaVkHandles.obj" @((Join-Path $port "include"),$vk)
$backendLib=Join-Path $out "AsteriaFGBackend-x64.lib"
FinishCompiles
Run 'lib.exe' @('/nologo',('/out:'+$backendLib),(Join-Path $out "ffx_vk.obj"),(Join-Path $out "AsteriaVkHandles.obj"))
$presenterIncludes=@((Join-Path $port "include"),$vk,$includeSdk,$shared,$backShared)
foreach($file in @('FrameInterpolationSwapchainVK.cpp',
                   'FrameInterpolationSwapchainVK_UiComposition.cpp',
                   'FrameInterpolationSwapchainVK_DebugPacing.cpp',
                   'FrameInterpolationSwapchainVK_Helpers.cpp')){
 NativeCompile (Join-Path $port "sources/FrameInterpolationSwapchain/$file") ($file.Replace('.cpp','.obj')) $presenterIncludes @('/DUNICODE','/D_UNICODE')
}
$presenterLib=Join-Path $out "AsteriaFGPresenter-x64.lib"
$presenterObjects=@('FrameInterpolationSwapchainVK.obj',
                   'FrameInterpolationSwapchainVK_UiComposition.obj',
                   'FrameInterpolationSwapchainVK_DebugPacing.obj',
                   'FrameInterpolationSwapchainVK_Helpers.obj') |
                  ForEach-Object {Join-Path $out $_}
FinishCompiles
Run 'lib.exe' (@('/nologo',('/out:'+$presenterLib))+$presenterObjects)
NativeCompile (Join-Path $port "sources/VulkanShim.cpp") "VulkanShim.obj" $layerIncludes
$dll=Join-Path $out "AsteriaFrameGenerationLayer64.dll"
$nativeLinkArgs=@('/NOLOGO','/DLL','/MACHINE:X64','/INCREMENTAL:NO',
                   ('/OUT:'+$dll),
                   ('/DEF:'+(Join-Path $layer "AsteriaFrameGenerationLayer.def")),
                   (Join-Path $out "AsteriaFrameGenerationLayer.obj"),
                   (Join-Path $out "VulkanShim.obj"),
                   $backendLib,$presenterLib,$shaderLib,$coreFI,$coreOF,'user32.lib')
if($nativeLinkArgs.Count -ne 14 -or !$nativeLinkArgs[4].StartsWith('/OUT:')){
 throw 'Native x64 Layer link arguments are malformed'
}
Write-Host "NATIVE_LINK_OUTPUT $dll args=$($nativeLinkArgs.Count)"
FinishCompiles
} finally {
 if($null -ne $early){
  $early.WaitForExit()
  $exitCode=$early.ExitCode
  $early.Dispose()
  if($exitCode -ne 0){throw "Layer compilation failed: $exitCode"}
  Write-Host 'C27_LAYER_JOIN_OK'
 }
}
Run 'link.exe' $nativeLinkArgs
if(!(Test-Path $dll)){throw "No linked x64 Layer DLL"}
$exportTable=(& dumpbin.exe /nologo /exports $dll | Out-String)
if($LASTEXITCODE -ne 0){throw "Cannot inspect actual native DLL exports"}
foreach($required in @('vkGetInstanceProcAddr','vkGetDeviceProcAddr',
                       'vkNegotiateLoaderLayerInterfaceVersion',
                       'AsteriaQueryFrameInputConsumerExactV2',
                       'AsteriaSubmitFrameInputsV2')){
 if(!$exportTable.Contains($required)){throw "Missing linked native Layer export: $required"}
}
$sha=(Get-FileHash -Algorithm SHA256 $dll).Hash
Write-Host "LDGF_C03_ASTERIA_X64_LINK_PASS linked_dll=1 sha256=$sha game=0 vulkan_layer_loaded=0 ffx_dispatch=0 generated_present=0"
