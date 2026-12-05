#include "S04DemoScene.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "HAL/PlatformProcess.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

void AS04DemoScene::RequestSession(int32 NewMode,int32 NewCount,const FString& NewCase)
{
    if (bRestartPending) { return; }
    const FString Folder=FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("Presentations")/
        (FDateTime::UtcNow().ToString(TEXT("%Y%m%d-%H%M%S"))+FString::Printf(TEXT("-%llu"),FPlatformTime::Cycles64())));
    IFileManager::Get().MakeDirectory(*Folder,true);
    const FString Project=FPaths::ConvertRelativePathToFull(FPaths::GetProjectFilePath());
    const auto CVarInt=[](const TCHAR* Name,int32 Default)
    { const IConsoleVariable* V=IConsoleManager::Get().FindConsoleVariable(Name); return V ? V->GetInt() : Default; };
    FString Args=FString::Printf(TEXT("\"%s\" /Game/S04DecalDemo/L_Street -game -d3d12 -windowed -ResX=1920 -ResY=1080 -NoVSync -nosound -unattended -notraceserver -traceautostart=0 -ddc=NoZenLocalFallback -NoLiveCoding -S04Count=%d -S04Seed=%d -S04Case=%s \"-S04Output=%s\" \"-abslog=%s/editor.log\" -S04RecordMetrics -ini:Engine:[ConsoleVariables]:r.S04.DecalIndex.Mode=%d -ini:Engine:[ConsoleVariables]:r.S04.DecalIndex.RecordMetrics=1 -ini:Engine:[ConsoleVariables]:r.S04.DecalIndex.ProfileDetail=0 -ini:Engine:[ConsoleVariables]:r.S04.DecalIndex.LeafCapacity=%d -ini:Engine:[ConsoleVariables]:r.S04.DecalIndex.SmallThreshold=%d -ExecCmds=\"r.VSync 0,t.MaxFPS 0,r.ScreenPercentage 100,r.SecondaryScreenPercentage.GameViewport 100,r.DynamicRes.OperationMode 0,t.IdleWhenNotForeground 0,sg.ViewDistanceQuality 3,sg.AntiAliasingQuality 3,sg.ShadowQuality 3,sg.PostProcessQuality 3,sg.TextureQuality 3,sg.EffectsQuality 3,sg.FoliageQuality 3,sg.ShadingQuality 3,sg.GlobalIlluminationQuality 3,sg.ReflectionQuality 3,r.S04.VSMIndex.Mode 0\""),
        *Project,NewCount,Seed,*NewCase,*Folder,*Folder,NewMode,CVarInt(TEXT("r.S04.DecalIndex.LeafCapacity"),8),CVarInt(TEXT("r.S04.DecalIndex.SmallThreshold"),256));
    if (QualityLabel==TEXT("Lumen + VSM"))
    { Args+=TEXT(" -ini:Engine:[/Script/Engine.RendererSettings]:r.DynamicGlobalIlluminationMethod=1 -ini:Engine:[/Script/Engine.RendererSettings]:r.ReflectionMethod=1 -ini:Engine:[/Script/Engine.RendererSettings]:r.Shadow.Virtual.Enable=1 -ini:Engine:[/Script/Engine.RendererSettings]:r.GenerateMeshDistanceFields=True"); }
    const bool bChainSmoke=FParse::Param(FCommandLine::Get(),TEXT("S04SessionChainSmoke"));
    if (bChainSmoke) { Args+=TEXT(" -S04PresentationSmoke"); }
    uint32 ChildPid=0;
    FProcHandle Child=FPlatformProcess::CreateProc(FPlatformProcess::ExecutablePath(),*Args,true,false,false,&ChildPid,0,nullptr,nullptr);
    if (Child.IsValid())
    {
        FPlatformProcess::CloseProc(Child);
        bRestartPending=true;
        const FString ChildReceipt=FString::Printf(TEXT("{\"pid\":%u,\"mode\":%d,\"requested_D\":%d,\"output\":\"%s\"}\n"),ChildPid,NewMode,NewCount,*Folder.ReplaceCharWithEscapedChar());
        FFileHelper::SaveStringToFile(ChildReceipt,*(OutputDir/TEXT("session-child.json")));
        UE_LOG(LogTemp,Display,TEXT("S04_NEW_SESSION pid=%u mode=%d requested_D=%d case=%s; independent process, no hot switch"),ChildPid,NewMode,NewCount,*NewCase);
        FPlatformMisc::RequestExit(false);
    }
    else { UE_LOG(LogTemp,Error,TEXT("S04 could not start new session")); }
}

void AS04DemoScene::HandlePresentation(float DeltaSeconds,double Now,double WallMs)
{
    APlayerController* PC=GetWorld()->GetFirstPlayerController();
    if (!PC) { return; }
    PresentationHistory.Emplace(Now,WallMs);
    int32 Expired=0;
    while (Expired<PresentationHistory.Num() && PresentationHistory[Expired].X<Now-2.0) { ++Expired; }
    if (Expired) { PresentationHistory.RemoveAt(0,Expired,EAllowShrinking::No); }
    if (Now-LastPresentationStats>.25)
    {
        TArray<double> Sorted; double Sum=0;
        for (const FVector2D& P:PresentationHistory) { Sorted.Add(P.Y); Sum+=P.Y; }
        Sorted.Sort();
        PresentationMeanMs=Sum/FMath::Max(1,Sorted.Num());
        PresentationP95Ms=Sorted.IsEmpty() ? 0 : Sorted[FMath::Clamp(FMath::CeilToInt(Sorted.Num()*.95)-1,0,Sorted.Num()-1)];
        LastPresentationStats=Now;
    }
    if (bScaleScene) { HandleScalePresentation(Now); return; }
    if (FParse::Param(FCommandLine::Get(),TEXT("S04LiveHudShot")))
    {
        // A real presentation frame, with live counters and a stationary camera.
        // No overview/camera changes or earlier screenshots enter the 2s window.
        SetRouteSample(250);
        bDebugStats=true;
        const double Elapsed=Now-PresentationStart;
        if (Elapsed>12 && bHasRenderMetrics && LastMetricD==Count && !bPresentationSmokeShot)
        {
            bPresentationSmokeShot=true;
            FScreenshotRequest::RequestScreenshot(OutputDir/TEXT("live-hud.png"),false,false);
        }
        if (Elapsed>13.5 && bPresentationSmokeShot)
        { FPlatformMisc::RequestExitWithStatus(false,0); }
        return;
    }
    if (PC->WasInputKeyJustPressed(EKeys::SpaceBar)) { bWalkMode=!bWalkMode; bOverviewMode=false; }
    if (PC->WasInputKeyJustPressed(EKeys::O)) { bOverviewMode=!bOverviewMode; bWalkMode=false; }
    if (PC->WasInputKeyJustPressed(EKeys::Tab)) { bDebugStats=!bDebugStats; }
    if (PC->WasInputKeyJustPressed(EKeys::PageDown)) { Sector=FMath::Clamp(Sector+1,0,15); bWalkMode=false; bOverviewMode=false; }
    if (PC->WasInputKeyJustPressed(EKeys::PageUp)) { Sector=FMath::Clamp(Sector-1,0,15); bWalkMode=false; bOverviewMode=false; }
    if (PC->WasInputKeyJustPressed(EKeys::R)) { PresentationRouteStart=Now; Sector=0; bWalkMode=bOverviewMode=false; }
    if (PC->WasInputKeyJustPressed(EKeys::F1)) { RequestSession(0,Count,SceneCase); }
    if (PC->WasInputKeyJustPressed(EKeys::F2)) { RequestSession(1,Count,SceneCase); }
    if (PC->WasInputKeyJustPressed(EKeys::F3)) { RequestSession(3,Count,SceneCase); }
    if (PC->WasInputKeyJustPressed(EKeys::F4))
    {
        const int32 Counts[]={256,1024,4096,16384,65536}; int32 Next=256;
        for (int32 I=0;I<UE_ARRAY_COUNT(Counts);++I) { if (Counts[I]==Count) { Next=Counts[(I+1)%UE_ARRAY_COUNT(Counts)]; break; } }
        RequestSession(LastMetricMode,Next,SceneCase);
    }
    if (PC->WasInputKeyJustPressed(EKeys::F5)) { RequestSession(LastMetricMode,Count,SceneCase==TEXT("SustainedShots") ? TEXT("StaticStreet") : TEXT("SustainedShots")); }
    if (PC->WasInputKeyJustPressed(EKeys::LeftMouseButton))
    {
        float X,Y;
        if (PC->GetMousePosition(X,Y) && Y>=150 && Y<=182)
        {
            if (X>=38 && X<=198) { RequestSession(0,Count,SceneCase); }
            if (X>=208 && X<=368) { RequestSession(1,Count,SceneCase); }
            if (X>=378 && X<=538) { RequestSession(3,Count,SceneCase); }
        }
    }
    const double Elapsed=Now-PresentationStart;
    if (Elapsed>2.3 && FParse::Param(FCommandLine::Get(),TEXT("S04SessionChainSmoke")))
    { RequestSession(3,1024,TEXT("StaticStreet")); return; }
    const int32 SimSample=FMath::Max(0,FMath::FloorToInt(Elapsed*60));
    // Presentation follows real elapsed time; formal sessions use their fixed
    // simulation tick above. Repeated render frames never repeat a shot event.
    for (int32 S=LastPresentationEvent+1;S<=SimSample;++S) { RunWorkloadEvent(S); }
    LastPresentationEvent=SimSample;
    if (!bWalkMode) { SetRouteSample(FMath::FloorToInt((Now-PresentationRouteStart)*60)%1000); }
    else
    {
        FRotator Rotation=Camera->GetActorRotation();
        if (PC->IsInputKeyDown(EKeys::RightMouseButton))
        {
            float DX,DY; PC->GetInputMouseDelta(DX,DY);
            Rotation.Yaw+=DX*.18; Rotation.Pitch=FMath::Clamp(Rotation.Pitch-DY*.18,-85.,85.);
            Camera->SetActorRotation(Rotation);
        }
        FVector Forward=Rotation.Vector(); Forward.Z=0; Forward.Normalize();
        const FVector Right=FRotationMatrix(FRotator(0,Rotation.Yaw,0)).GetUnitAxis(EAxis::Y);
        FVector Move=Forward*((PC->IsInputKeyDown(EKeys::W)?1:0)-(PC->IsInputKeyDown(EKeys::S)?1:0))
            +Right*((PC->IsInputKeyDown(EKeys::D)?1:0)-(PC->IsInputKeyDown(EKeys::A)?1:0));
        Move.Z=(PC->IsInputKeyDown(EKeys::E)?1:0)-(PC->IsInputKeyDown(EKeys::Q)?1:0);
        FVector P=Camera->GetActorLocation()+Move*FMath::Min(DeltaSeconds,.05f)*(PC->IsInputKeyDown(EKeys::LeftShift)?1200:400);
        P.X=FMath::Clamp(P.X,-18500.,1500.); P.Y=FMath::Clamp(P.Y,-500.,500.); P.Z=FMath::Clamp(P.Z,80.,2000.);
        Camera->SetActorLocation(P);
    }
    if (FParse::Param(FCommandLine::Get(),TEXT("S04PresentationSmoke")))
    {
        if (Elapsed>2.2 && Elapsed<2.8) { bWalkMode=true; Camera->AddActorWorldOffset(FVector(-DeltaSeconds*300,0,0)); }
        if (Elapsed>2.8 && Elapsed<3.4) { bWalkMode=false; Sector=3; }
        if (Elapsed>3.4 && Elapsed<4) { bOverviewMode=true; }
        if (Elapsed>4) { bOverviewMode=false; Sector=0; bDebugStats=true; }
        if (Elapsed>4.8 && !bPresentationSmokeShot) { bPresentationSmokeShot=true; FScreenshotRequest::RequestScreenshot(OutputDir/TEXT("presentation.png"),false,false); }
        if (Elapsed>6)
        {
            const bool Passed=bHasRenderMetrics && LastMetricD==Count && PresentationMeanMs>0 && PresentationHistory.Num()>0;
            const FString Result=FString::Printf(TEXT("{\"passed\":%s,\"mode\":%d,\"actual_D\":%d,\"K\":%d,\"metric_frame\":%llu,\"window_seconds\":2,\"mean_wall_ms\":%.9f,\"fps_from_mean_wall\":%.6f,\"scope\":\"programmatic route/walk/sector/overview/HUD smoke, not physical keyboard or VR hardware\"}\n"),Passed?TEXT("true"):TEXT("false"),LastMetricMode,LastMetricD,LastMetricK,LastMetricFrame,PresentationMeanMs,PresentationMeanMs>0?1000/PresentationMeanMs:0);
            FFileHelper::SaveStringToFile(Result,*(OutputDir/TEXT("presentation-smoke.json")));
            UE_LOG(LogTemp,Display,TEXT("S04_PRESENTATION_SMOKE_COMPLETE passed=%d actual_D=%d K=%d"),Passed,LastMetricD,LastMetricK);
            FPlatformMisc::RequestExitWithStatus(false,Passed?0:5);
        }
    }
}

void AS04DemoHUD::DrawHUD()
{
    Super::DrawHUD();
    if (!IsValid(Manager)) { for (TActorIterator<AS04DemoScene> It(GetWorld());It;++It) { Manager=*It; break; } }
    if (!IsValid(Manager) || Manager->bBenchmark || !Canvas) { return; }
    if (Manager->bScaleScene) { DrawScaleHUD(); return; }
    const AS04DemoScene& M=*Manager;
    const FLinearColor White(.87,.91,.96,1),Muted(.45,.57,.68,1),Accent(.1,.8,.68,1);
    DrawRect(FLinearColor(.012,.021,.035,.93),24,24,550,M.bDebugStats?328:234);
    const auto Text=[&](const FString& S,float X,float Y,float Scale,FLinearColor C)
    { DrawText(S,C,X,Y,GEngine->GetMediumFont(),Scale,false); };
    const TCHAR* Mode=M.LastMetricMode==1 ? TEXT("BVH") : (M.LastMetricMode==3 ? TEXT("COMPACT SCAN") : TEXT("ORIGINAL"));
    if (FParse::Param(FCommandLine::Get(),TEXT("S04LiveHudShot")))
    {
        DrawRect(FLinearColor(.012,.021,.035,.96),24,24,960,334);
        Text(FString::Printf(TEXT("LIVE DEMO  /  %s  /  Mode %d"),Mode,M.LastMetricMode),48,42,1.7,Accent);
        const bool LiveReady=M.bHasRenderMetrics && M.LastMetricD==M.Count && M.PresentationMeanMs>0;
        Text(LiveReady ? FString::Printf(TEXT("%.1f FPS     %.3f ms"),1000/M.PresentationMeanMs,M.PresentationMeanMs) : TEXT("PREPARING"),48,91,2.8,White);
        Text(TEXT("Wall-clock FPS / frame time: rolling 2 second window"),48,145,1.05,Muted);
        Text(FString::Printf(TEXT("Decal CPU work:  %.4f ms"),M.LastMetricWorkMs),48,188,2.1,White);
        Text(FString::Printf(TEXT("Latest completed RT view 0 frame: %llu"),M.LastMetricFrame),48,236,1.1,Muted);
        Text(FString::Printf(TEXT("Loaded %d   Visible %d   Candidates %d   Nodes %d"),M.LastMetricD,M.LastMetricK,M.LastMetricC,M.LastMetricNodes),48,270,1.15,White);
        Text(TEXT("Fixed camera sample 250  /  Live engine values  /  No post-added metrics"),48,310,.95,Accent);
        if (FScreenshotRequest::IsScreenshotRequested())
        {
            const FString Receipt=FString::Printf(TEXT("{\"mode\":%d,\"loaded_D\":%d,\"visible_K\":%d,\"camera_sample\":250,\"rt_frame\":%llu,\"wall_mean_2s_ms\":%.9f,\"live_fps_2s\":%.6f,\"latest_decal_cpu_ms\":%.9f,\"source\":\"HUD draw immediately before native viewport screenshot; no postprocessing\"}\n"),M.LastMetricMode,M.LastMetricD,M.LastMetricK,M.LastMetricFrame,M.PresentationMeanMs,1000/M.PresentationMeanMs,M.LastMetricWorkMs);
            FFileHelper::SaveStringToFile(Receipt,*(M.OutputDir/TEXT("live-hud-receipt.json")));
        }
        return;
    }
    Text(FString::Printf(TEXT("S04   PERSISTENT MARKS   /   %s"),Mode),38,34,1.1,Accent);
    const bool Ready=!M.bRestartPending && M.bReady && M.bHasRenderMetrics && M.LastMetricD==M.Count && FPlatformTime::Seconds()-M.PresentationStart>=2;
    if (Ready) { Text(FString::Printf(TEXT("%.0f FPS     %.2f ms     p95 %.2f ms"),1000/M.PresentationMeanMs,M.PresentationMeanMs,M.PresentationP95Ms),38,65,1.4,White); }
    else { Text(TEXT("PREPARING / collecting a 2 second window"),38,65,1.0,White); }
    Text(M.bHasRenderMetrics ? FString::Printf(TEXT("LOADED  %d       VISIBLE  %d"),M.LastMetricD,M.LastMetricK) : FString::Printf(TEXT("WAITING FOR RENDER DATA / requested %d"),M.Count),38,99,1.0,White);
    Text(M.bWalkMode ? FString::Printf(TEXT("FREE ROAM  /  SECTOR %02d"),M.Sector) : FString::Printf(TEXT("%s  /  SECTOR %02d  /  ROUTE %.0f%%"),M.bOverviewMode?TEXT("OVERVIEW"):TEXT("CRUISE"),M.Sector,FMath::Fmod((FPlatformTime::Seconds()-M.PresentationRouteStart)*6.,100.)),38,125,.8,Muted);
    const TCHAR* Labels[]={TEXT("F1  Original"),TEXT("F2  BVH"),TEXT("F3  Compact")};
    for (int32 I=0;I<3;++I) { DrawRect(FLinearColor(.04,.13,.18,1),38+I*170,150,160,32); Text(Labels[I],48+I*170,155,.9,White); }
    Text(TEXT("New process per mode / F4 count / F5 static <-> shots"),38,187,.73,Muted);
    Text(TEXT("SPACE walk  RMB look  WASD/QE  O overview  PgUp/Dn sector"),38,205,.72,Muted);
    Text(TEXT("R restart route   TAB technical details   graph: last 2 seconds"),38,222,.72,Muted);
    if (M.bDebugStats)
    {
        Text(FString::Printf(TEXT("C %d  nodes %d  index %.2f MiB  /  %s"),M.LastMetricC,M.LastMetricNodes,M.LastMetricBytes/(1024.*1024.),*M.QualityLabel),38,251,.78,White);
        Text(FString::Printf(TEXT("decal CPU %.4f ms   build %.4f ms   GPU unit %.3f ms (lagged)"),M.LastMetricWorkMs,M.LastMetricBuildMs,M.LastMetricGpuMs),38,274,.70,White);
        Text(FString::Printf(TEXT("fallback %s  /  RT view 0 frame %llu  /  %s"),*M.LastMetricFallback,M.LastMetricFrame,*M.SceneCase),38,296,.74,Muted);
        Text(TEXT("Live render metrics; HUD never scans components. Formal timing has no HUD."),38,319,.68,Muted);
    }
    const float GraphY=M.bDebugStats?364:270;
    DrawRect(FLinearColor(.012,.021,.035,.85),24,GraphY,550,64);
    DrawLine(36,GraphY+30,560,GraphY+30,FLinearColor(.4,.3,.12,1));
    const double Now=FPlatformTime::Seconds(); FVector2D Previous; bool HavePrevious=false;
    const int32 Step=FMath::Max(1,M.PresentationHistory.Num()/160);
    for (int32 I=0;I<M.PresentationHistory.Num();I+=Step)
    {
        const FVector2D& H=M.PresentationHistory[I];
        const FVector2D P(36+FMath::Clamp((H.X-(Now-2))/2.,0.,1.)*524,GraphY+58-FMath::Clamp(H.Y/33.334,0.,1.)*56);
        if (HavePrevious) { DrawLine(Previous.X,Previous.Y,P.X,P.Y,Accent,1); } Previous=P; HavePrevious=true;
    }
}
