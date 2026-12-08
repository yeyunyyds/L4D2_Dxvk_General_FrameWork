@echo off
setlocal
cd /d "%~dp0"
if not exist "semantic-depth-ablation.exe" (
  echo Missing semantic-depth-ablation.exe
  exit /b 1
)
if not exist "depth-ablation\baseline.spv" (
  echo Missing depth-ablation shader directory
  exit /b 1
)
(
 echo LDGF independent depth benchmark
 echo 1920x1200
) > LDGF-depth-benchmark.log
"semantic-depth-ablation.exe" "depth-ablation" %* >> LDGF-depth-benchmark.log 2>&1
if errorlevel 1 goto failed
echo 1920x1080 >> LDGF-depth-benchmark.log
"semantic-depth-ablation.exe" "depth-ablation" --1080p %* >> LDGF-depth-benchmark.log 2>&1
if errorlevel 1 goto failed
echo Completed >> LDGF-depth-benchmark.log
type LDGF-depth-benchmark.log
echo Send LDGF-depth-benchmark.log for analysis.
pause
exit /b 0
:failed
echo Benchmark failed. See LDGF-depth-benchmark.log
type LDGF-depth-benchmark.log
pause
exit /b 1
