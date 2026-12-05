param(
    [ValidateSet(0,1,2,3)][int]$Mode=0,
    [ValidateRange(128,2097152)][int]$Count=262144,
    [int]$Samples=300,
    [int]$Warmup=300,
    [string]$Name,
    [switch]$Presentation,
    [ValidateSet('Route','Overview','Closeup')][string]$View='Route',
    [double]$Duration=20,
    [switch]$Screenshot,
    [switch]$Placement
)
$ErrorActionPreference='Stop'
$root=(Resolve-Path "$PSScriptRoot/..").Path
$engine=(Resolve-Path "$root/../../../../../..").Path
$project="$engine/skill/research/topics/S-04/implementation/d-decal-run/S04DecalDemo/S04DecalDemo.uproject"
$exe="$engine/Engine/Binaries/Win64/UnrealEditor-Cmd.exe"
if($Presentation){$exe="$engine/Engine/Binaries/Win64/UnrealEditor.exe"}
if(!$Name){$Name="screen-d$Count-m$Mode-$(Get-Date -Format yyyyMMdd-HHmmss)"}
$output=Join-Path "$root/raw" $Name
if(Test-Path -LiteralPath $output){throw "Run exists: $output"}
New-Item -ItemType Directory -Path $output | Out-Null
$launch=@($project,'/Game/S04DecalDemo/L_Street','-game','-d3d12','-windowed','-ResX=1920','-ResY=1080','-WinX=30','-WinY=30','-unattended','-nosound','-NoVSync','-NoLiveCoding','-notraceserver','-traceautostart=0','-ddc=NoZenLocalFallback','-S04Case=ScaleDistrict',"-S04Count=$Count",'-S04Seed=1596',"-S04Warmup=$Warmup","-S04Samples=$Samples",'-S04RecordMetrics',"-S04Output=$output","-abslog=$output/editor.log",'-ini:Engine:[ConsoleVariables]:r.S04.DecalIndex.RecordMetrics=1',"-ini:Engine:[ConsoleVariables]:r.S04.DecalIndex.Mode=$Mode",'-ini:Engine:[ConsoleVariables]:r.S04.DecalIndex.LeafCapacity=16','-ini:Engine:[ConsoleVariables]:r.S04.DecalIndex.SmallThreshold=1024','-ini:Engine:[ConsoleVariables]:r.S04.DecalIndex.ProfileDetail=0','-ExecCmds=r.VSync 0,t.MaxFPS 0,t.IdleWhenNotForeground 0,r.DynamicRes.OperationMode 0,r.ScreenPercentage 100,r.SecondaryScreenPercentage.GameViewport 100,sg.ViewDistanceQuality 3,sg.AntiAliasingQuality 3,sg.ShadowQuality 3,sg.PostProcessQuality 3,sg.TextureQuality 3,sg.EffectsQuality 3,sg.FoliageQuality 3,sg.ShadingQuality 3,sg.GlobalIlluminationQuality 3,sg.ReflectionQuality 3,r.S04.VSMIndex.Mode 0')
if(Test-Path -LiteralPath "$engine/skill/research/topics/S-04/implementation/d-decal-run/S04DecalDemo/Content/S04DecalDemo/L_ScaleDistrict.umap"){$launch[1]='/Game/S04DecalDemo/L_ScaleDistrict'}
if($Presentation){$launch+=@("-S04ScaleView=$View","-S04ScaleDuration=$Duration")}else{$launch+='-S04Benchmark'}
if($Presentation){$launch=@($launch | ForEach-Object {if($_ -like '-ExecCmds=*'){$_+',DisableAllScreenMessages'}else{$_}})}
if($Screenshot){$launch+='-S04ScaleScreenshot'}
if($Placement){$launch+='-S04ScalePlacement'}
@{mode=$Mode;count=$Count;sample_frames=$Samples;additional_warmup=$Warmup;presentation=[bool]$Presentation;view=$View;screenshot=[bool]$Screenshot;status='running';args=$launch} | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath "$output/meta.json"
Get-FileHash -LiteralPath "$engine/Engine/Binaries/Win64/UnrealEditor-Renderer.dll","$engine/skill/research/topics/S-04/implementation/d-decal-run/S04DecalDemo/Binaries/Win64/UnrealEditor-S04DecalDemo.dll","$engine/skill/research/topics/S-04/implementation/d-decal-run/S04DecalDemo/Source/S04DecalDemo/S04DecalScaleScene.cpp" | Select-Object Path,Hash | ConvertTo-Json | Set-Content -LiteralPath "$output/artifacts.json"
if($Presentation){
    $quoted=@($launch | ForEach-Object { '"'+$_.Replace('"','\"')+'"' })
    $app=Start-Process -FilePath $exe -ArgumentList ($quoted -join ' ') -WindowStyle Normal -Wait -PassThru
    $exit=$app.ExitCode
}else{
    & $exe @launch
    $exit=$LASTEXITCODE
}
$meta=Get-Content -LiteralPath "$output/meta.json" -Raw | ConvertFrom-Json
$meta.status=if($exit -eq 0){'completed'}else{'failed'}
$meta | Add-Member -NotePropertyName exit_code -NotePropertyValue $exit
$meta | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath "$output/meta.json"
if($exit -ne 0){throw "Run failed ($exit): $output"}
if(!$Presentation){& python "$PSScriptRoot/analyze.py" $output;if($LASTEXITCODE -ne 0){throw 'Validation failed'}}
Write-Output "SCALE_RUN_COMPLETE $output"
