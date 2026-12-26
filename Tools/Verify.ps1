param([string]$Engine = 'C:\Program Files\Epic Games\UE_5.8\Engine')
$ErrorActionPreference = 'Stop'
$project = (Resolve-Path "$PSScriptRoot\..\Godgame.uproject").Path
$maps = Join-Path (Split-Path $project) 'Content\Hearth'
if (!(Test-Path -LiteralPath "$maps\Hearthmere.umap")) {
    Expand-Archive -LiteralPath "$PSScriptRoot\..\Maps\Hearthmere.umap.zip" -DestinationPath $maps
}
foreach ($scene in @('Genesis','Hearthmere')) {
    $tests = if ($scene -eq 'Genesis') {'Godgame.Genesis.Surface','Godgame.Genesis.AnatomyActions','Godgame.Genesis.ActiveWeb','Godgame.Genesis.RangeContinuity','Godgame.Genesis.Biosphere','Godgame.Genesis.AirVision','Godgame.Genesis.Stride','Godgame.Genesis.HerdSpace','Godgame.Genesis.Gait','Godgame.Genesis.FoxCohort','Godgame.Genesis.Scent','Godgame.Genesis.Pursuit','Godgame.Genesis.FaunaSouls','Godgame.Genesis.WolfLens','Godgame.Genesis.Folk','Godgame.Genesis.FolkLive','Godgame.Genesis.FolkLives','Godgame.Genesis.FolkHeredity','Godgame.Genesis.FolkBody','Godgame.Genesis.FolkTies','Godgame.Genesis.FolkGods','Godgame.Genesis.FolkMind','Godgame.Genesis.FolkSelf','Godgame.Genesis.FolkChange','Godgame.Genesis.FolkRolls','Godgame.Genesis.FolkNear','Godgame.Genesis.Land','Godgame.Genesis.StoryLab'} else {'Godgame.FirstLight'}
    $test = $tests -join '+'
    $log = Join-Path $env:TEMP ("Godgame-" + [guid]::NewGuid() + ".log")
    & "$Engine\Binaries\Win64\UnrealEditor-Cmd.exe" $project "/Game/Hearth/$scene" -game -unattended -nullrhi -nosound -nop4 "-abslog=$log" "-ExecCmds=Automation RunTests $test" '-TestExit=Automation Test Queue Empty' | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "$scene failed. See $log" }
    $passed = Select-String -Path $log -SimpleMatch 'Test Completed. Result={Success}'
    foreach ($name in $tests) {
        if (!($passed | Where-Object { $_.Line.Contains("Path={$name}") })) {
            throw "$name failed or was not executed. See $log"
        }
    }
    Write-Output "$scene passed. See $log"
}
