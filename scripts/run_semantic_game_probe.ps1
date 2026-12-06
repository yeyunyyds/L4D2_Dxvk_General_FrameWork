# Run with the game open and loaded into a map. Requires installed Python 3.
$ErrorActionPreference='Stop'
$game=@(Get-Process -Name left4dead2 -ErrorAction SilentlyContinue)
if($game.Count -ne 1){throw 'Start exactly one Left 4 Dead 2 process and enter a map.'}
$stamp=Get-Date -Format 'yyyyMMdd-HHmmss-fff'
$output=Join-Path $PSScriptRoot "ldgf-game-binding-$stamp.json"
$python=Get-Command py -ErrorAction SilentlyContinue
if($python){
  & py -3 (Join-Path $PSScriptRoot 'semantic_game_probe.py') --pid $game[0].Id --output $output
}else{
  & python (Join-Path $PSScriptRoot 'semantic_game_probe.py') --pid $game[0].Id --output $output
}
$code=$LASTEXITCODE
Write-Host "Evidence: $output"
exit $code
