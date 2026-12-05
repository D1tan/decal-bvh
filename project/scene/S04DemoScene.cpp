#include "S04DemoScene.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DecalComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "HAL/PlatformMemory.h"
#include "HAL/PlatformProcess.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "ShaderCompiler.h"
#include "UnrealClient.h"
#include "HAL/IConsoleManager.h"
#include "Engine/GameViewportClient.h"
#include "ProfilingDebugging/MiscTrace.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "SceneInterface.h"
#include "SceneProxies/DeferredDecalProxy.h"
#include "DeferredDecalSceneProxyDesc.h"
#include "Kismet/GameplayStatics.h"
#include "RenderTimer.h"
#include "DynamicRHI.h"
#include "ContentStreaming.h"
#include "CoreGlobals.h"
#include "Components/TextRenderComponent.h"
#include "InputCoreTypes.h"

static const TCHAR* S04MetricHeader=TEXT("game_engine_frame_id,scene,view_index,scene_capture,mode,prepare_serial,revision,view_count,D,C,K,nodes,sphere_tests,always_test,snapshot_bytes,scratch_est_bytes,built,probe,fallback,prepare_ms,geometry_ms,build_ms,query_ms,candidate_sort_ms,exact_filter_ms,visible_ms,stage_ms,wait_visible_ms,wait_relevant_ms,wait_finish_ms,rt_unit_busy_ms,rt_unit_wait_ms,rt_unit_critical_ms,gpu_unit_busy_ms,render_width,render_height,invalidate_ms,gt_unit_busy_ms,gt_unit_wait_ms,gt_unit_critical_ms,gt_receive_frame\n");

AS04DemoScene::AS04DemoScene()
{
    PrimaryActorTick.bCanEverTick = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    RootComponent->SetMobility(EComponentMobility::Static);
}

void AS04DemoScene::AddSurface(const FVector& Location, const FVector& Scale,const TCHAR* MaterialPath,const TCHAR* MeshPath)
{
    UStaticMeshComponent* Surface = NewObject<UStaticMeshComponent>(this);
    Surface->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,MeshPath));
    Surface->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr,MaterialPath));
    Surface->SetMobility(EComponentMobility::Static);
    Surface->SetupAttachment(RootComponent);
    Surface->SetRelativeLocation(Location);
    Surface->SetRelativeScale3D(Scale);
    Surface->SetComponentTickEnabled(false);
    Surface->RegisterComponent();
    Surfaces.Add(Surface);
}

void AS04DemoScene::BeginPlay()
{
    Super::BeginPlay();
    if (ActorHasTag(TEXT("ScaleDistrict"))) { SceneCase=TEXT("ScaleDistrict");Count=1048576; }
    const TCHAR* Cmd = FCommandLine::Get();
    FParse::Value(Cmd, TEXT("S04Count="), Count);
    FParse::Value(Cmd, TEXT("S04Seed="), Seed);
    FParse::Value(Cmd, TEXT("S04Warmup="), WarmupFrames);
    FParse::Value(Cmd, TEXT("S04Samples="), SampleFrames);
    FParse::Value(Cmd, TEXT("S04Case="), SceneCase);
    bScaleScene=SceneCase==TEXT("ScaleDistrict");
    FParse::Value(Cmd,TEXT("S04ScaleView="),ScaleView);
    FParse::Value(Cmd,TEXT("S04ScaleDuration="),ScaleDuration);
    FParse::Value(Cmd, TEXT("S04MutationPercent="), MutationPercent);
    MutationPercent=FMath::Clamp(MutationPercent,1,100);
    FParse::Value(Cmd,TEXT("S04CandidatePercent="),CandidatePercent);
    CandidatePercent=FMath::Clamp(CandidatePercent,1,100);
    bDefaultFade = SceneCase == TEXT("DefaultFade");
    bBenchmark = FParse::Param(Cmd, TEXT("S04Benchmark"));
    bCaptureRoute=FParse::Param(Cmd,TEXT("S04CaptureRoute"));
    FParse::Value(Cmd,TEXT("S04CaptureStep="),CaptureStep);
    CaptureStep=FMath::Clamp(CaptureStep,1,10);
    bRecordMetrics = FParse::Param(Cmd,TEXT("S04RecordMetrics")) || !bBenchmark;
    if (bRecordMetrics)
    {
        IConsoleVariable* Stream=IConsoleManager::Get().FindConsoleVariable(TEXT("r.S04.DecalIndex.MetricStream"));
        IConsoleVariable* Enabled=IConsoleManager::Get().FindConsoleVariable(TEXT("r.S04.DecalIndex.RecordMetrics"));
        if (!Stream || !Enabled)
        {
            UE_LOG(LogTemp,Error,TEXT("S04 renderer metric bridge unavailable"));
            FPlatformMisc::RequestExitWithStatus(false,5); return;
        }
        Stream->OnChangedDelegate().AddUObject(this,&AS04DemoScene::OnRendererMetric);
        PreviousRecordMetrics=Enabled->GetInt();
        Enabled->Set(1,ECVF_SetByCode);
        RendererCsv=S04MetricHeader;
    }
    if (Count < 1 || Count > (bScaleScene ? 2097152 : 65536) || WarmupFrames < 0 || SampleFrames < 1)
    {
        UE_LOG(LogTemp, Error, TEXT("S04 invalid count/warmup/sample parameters"));
        FPlatformMisc::RequestExitWithStatus(false, 2);
        return;
    }
    OutputDir = FPaths::ProjectSavedDir() / TEXT("S04Demo");
    FParse::Value(Cmd, TEXT("S04Output="), OutputDir);
    IFileManager::Get().MakeDirectory(*OutputDir, true);
    const double Start = FPlatformTime::Seconds();
    MarkMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/S04DecalDemo/M_Impact.M_Impact"));
    MarkMaterials={MarkMaterial,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/S04DecalDemo/M_Paint04.M_Paint04")),LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/S04DecalDemo/M_Grime.M_Grime"))};
    if (MarkMaterials.Contains(nullptr))
    {
        UE_LOG(LogTemp, Error, TEXT("S04 missing saved deferred decal material; run create_scene.py"));
        FPlatformMisc::RequestExitWithStatus(false, 3);
        return;
    }
    if (bScaleScene) { BuildScaleDistrict(); }
    else {
    // Fixed geometry for every D. Remote segments are behind the main route.
    AddSurface(FVector(-8000, 0, -25), FVector(220, 100, 0.5),TEXT("/Game/S04DecalDemo/M_Road.M_Road"));
    AddSurface(FVector(-9000,500,8),FVector(195,1.2,.16));
    AddSurface(FVector(-9000,-500,8),FVector(195,1.2,.16));
    for (int32 Segment = 0; Segment < 16; ++Segment)
    {
        AddSurface(FVector(-Segment * 1200, 600, 250), FVector(11, 0.5, 5));
        AddSurface(FVector(-Segment * 1200, -600, 250), FVector(11, 0.5, 5));
        AddSurface(FVector(-Segment*1200,0,1),FVector(1.8,.08,.02),TEXT("/Game/S04DecalDemo/M_Safety.M_Safety"));
        for (int32 Side:{-1,1})
        {
            AddSurface(FVector(-Segment*1200,Side*900,450),FVector(11,5,9));
            for (int32 Window=0;Window<3;++Window)
            {
                AddSurface(FVector(-Segment*1200-350+Window*350,Side*646,670),FVector(1.8,.05,2),TEXT("/Game/S04DecalDemo/M_Window.M_Window"));
            }
            AddSurface(FVector(-Segment*1200-500,Side*565,200),FVector(.18,.18,4),TEXT("/Game/S04DecalDemo/M_Safety.M_Safety"));
            AddSurface(FVector(-Segment*1200-400,Side*572,100),FVector(.9,.04,2),TEXT("/Game/S04DecalDemo/M_Trim.M_Trim"));
        }
        AddSurface(FVector(-Segment*1200-180,-440,55),FVector(.65,.65,1.1),TEXT("/Game/S04DecalDemo/M_Safety.M_Safety"),TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
        UTextRenderComponent* Sign=NewObject<UTextRenderComponent>(this);
        Sign->SetupAttachment(RootComponent); Sign->SetMobility(EComponentMobility::Static);
        Sign->SetRelativeLocationAndRotation(FVector(100-Segment*1200,570,420),FRotator(0,-90,0));
        Sign->SetText(FText::FromString(FString::Printf(TEXT("S04 / SECTOR %02d"),Segment)));
        Sign->SetHorizontalAlignment(EHTA_Center); Sign->SetWorldSize(28); Sign->SetTextRenderColor(FColor(235,170,55));
        Sign->SetComponentTickEnabled(false); Sign->RegisterComponent(); Signs.Add(Sign);
    }
    FRandomStream Random(Seed);
    FString Manifest = TEXT("id,group,material,sort_order,x,y,z,pitch,yaw,roll,size_x,size_y,size_z,fade_screen_size\n");
    for (int32 Id = 0; Id < Count; ++Id)
    {
        const bool bPressure=SceneCase==TEXT("CandidatePressure");
        const int32 LocalCount=bPressure ? FMath::DivideAndRoundUp(Count*CandidatePercent,100) : FMath::Min(Count,128);
        const bool bLocal = Id < LocalCount;
        const bool bAllVisibleLayout = SceneCase == TEXT("AllVisible") || SceneCase == TEXT("CandidateRecovery");
        const int32 Segment = (bLocal || bAllVisibleLayout) ? 0 : 2 + ((Id - LocalCount) % 14);
        const bool bRight = bAllVisibleLayout || bPressure || (Id % 2) == 0;
        const FVector Position(-Segment * 1200 + Random.FRandRange(-500, 500), bRight ? 573 : -573, Random.FRandRange(60, 440));
        const FRotator Rotation(0, bRight ? -90 : 90, Random.FRandRange(-180, 180));
        UDecalComponent* Decal = NewObject<UDecalComponent>(this, *FString::Printf(TEXT("Impact_%06d"), Id));
        Decal->SetupAttachment(RootComponent);
        Decal->SetRelativeLocationAndRotation(Position, Rotation);
        Decal->DecalSize = FVector(8, 9, 9);
        const int32 MaterialIndex=(Id/2)%10==0 ? 2 : ((Id/2)%10==1 ? 1 : 0);
        const int32 Layer=MaterialIndex==2 ? 0 : (MaterialIndex==1 ? 2 : 1);
        Decal->SetDecalMaterial(MarkMaterials[MaterialIndex]);
        Decal->SetSortOrder(Layer); // Artistic layers; original pointer tie-break stays unchanged.
        if (!bDefaultFade) { Decal->SetFadeScreenSize(0); } // DefaultFade retains component default
        Decal->SetComponentTickEnabled(false);
        Decal->RegisterComponent();
        Decals.Add(Decal);
        InitialLocations.Add(Position);
        Manifest += FString::Printf(TEXT("%d,%s,%s,%d,%.9f,%.9f,%.9f,%.9f,%.9f,%.9f,8,9,9,%.9f\n"), Id, bLocal ? TEXT("Local") : (bAllVisibleLayout ? TEXT("PressureVisible") : TEXT("RetainedRemote")),*MarkMaterials[MaterialIndex]->GetPathName(),Layer, Position.X, Position.Y, Position.Z, Rotation.Pitch, Rotation.Yaw, Rotation.Roll, Decal->FadeScreenSize);
    }
    FFileHelper::SaveStringToFile(Manifest, *(OutputDir / TEXT("scene-manifest.csv")));
    }
    Camera = GetWorld()->SpawnActor<ACameraActor>();
    Camera->GetCameraComponent()->SetFieldOfView(75);
    if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
    {
        PC->SetViewTarget(Camera);
        // FViewport::Draw ORs bCinematicMode into its present VSync flag.
        // A fixed route must not enable cinematic mode for timing sessions.
        PC->SetIgnoreMoveInput(true);
        PC->SetIgnoreLookInput(true);
        if (!bBenchmark)
        {
            PC->ClientSetHUD(AS04DemoHUD::StaticClass());
            if (AS04DemoHUD* HUD=Cast<AS04DemoHUD>(PC->GetHUD())) { HUD->Manager=this; }
            PC->bShowMouseCursor=true;
            FInputModeGameAndUI Input; Input.SetHideCursorDuringCapture(false);
            PC->SetInputMode(Input);
        }
    }
    SavedFixedDelta = FApp::GetFixedDeltaTime();
    bSavedUseFixedTimeStep = FApp::UseFixedTimeStep();
    FApp::SetFixedDeltaTime(1.0 / 60.0);
    FApp::SetUseFixedTimeStep(bBenchmark);
    FramesCsv = TEXT("sample_id,game_engine_frame_id,requested_D,wall_frame_ms\n");
    SetRouteSample(0);
    UE_LOG(LogTemp, Display, TEXT("S04_GENERATED requested_D=%d components=%d generation_ms=%.3f; render-thread D still requires verification"), Count, Decals.Num(), (FPlatformTime::Seconds()-Start)*1000);
}

void AS04DemoScene::SetRouteSample(int32 Sample)
{
    if (bScaleScene) { SetScaleCamera(Sample); return; }
    if (!bBenchmark && bOverviewMode)
    {
        const FVector Position(-9000,-4500,13500);
        Camera->SetActorLocationAndRotation(Position,(FVector(-9000,0,200)-Position).Rotation()); return;
    }
    if (SceneCase == TEXT("AllVisible") || SceneCase == TEXT("CandidateRecovery") || SceneCase==TEXT("CandidatePressure"))
    {
        Camera->GetCameraComponent()->SetFieldOfView(90);
        Camera->SetActorLocationAndRotation(FVector(0, 0, 250), FRotator(0, bRecoverySparse ? -90 : 90, 0));
        return;
    }
    const double Phase = (Sample % 1000) * UE_TWO_PI / 1000.0;
    const double SectorOffset=bBenchmark ? 0 : -Sector*1200;
    const FVector Position(SectorOffset-240 + 120 * FMath::Sin(Phase), 80 * FMath::Cos(Phase), 180);
    const FVector Target(SectorOffset+160, 570, 240 + 40 * FMath::Sin(Phase));
    Camera->SetActorLocationAndRotation(Position, (Target - Position).Rotation());
}

void AS04DemoScene::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!Camera) return;
    if (!bReady)
    {
        if ((GShaderCompilingManager && GShaderCompilingManager->IsCompiling()) || IsAsyncLoading()) return;
        FString Settings = TEXT("{\n");
        const FString RHIName=GDynamicRHI ? GDynamicRHI->GetName() : TEXT("None");
        Settings+=GRHIGlobals.SupportsFrameCyclesBubblesRemoval ? TEXT("  \"gpu_unit_removes_cpu_bubbles\":true,\n") : TEXT("  \"gpu_unit_removes_cpu_bubbles\":false,\n");
        Settings+=FString::Printf(TEXT("  \"rhi\":\"%s\", \"adapter\":\"%s\", \"ready_since_engine_start_ms\":%.6f,\n"),
            *RHIName.ReplaceCharWithEscapedChar(),*GRHIAdapterName.ReplaceCharWithEscapedChar(),(FPlatformTime::Seconds()-GStartTime)*1000);
        const TCHAR* Names[] = { TEXT("r.VSync"), TEXT("t.MaxFPS"), TEXT("r.DynamicRes.OperationMode"), TEXT("r.ScreenPercentage"), TEXT("r.SecondaryScreenPercentage.GameViewport"), TEXT("t.IdleWhenNotForeground"), TEXT("r.AntiAliasingMethod"), TEXT("r.DynamicGlobalIlluminationMethod"), TEXT("r.ReflectionMethod"), TEXT("r.Shadow.Virtual.Enable"), TEXT("r.ForwardShading"), TEXT("r.DBuffer"), TEXT("r.DefaultFeature.AutoExposure"), TEXT("r.S04.VSMIndex.Mode"), TEXT("r.S04.DecalIndex.ProfileDetail"), TEXT("r.S04.DecalIndex.Mode"), TEXT("sg.ViewDistanceQuality"), TEXT("sg.AntiAliasingQuality"), TEXT("sg.ShadowQuality"), TEXT("sg.PostProcessQuality"), TEXT("sg.TextureQuality"), TEXT("sg.EffectsQuality"), TEXT("sg.FoliageQuality"), TEXT("sg.ShadingQuality"), TEXT("sg.GlobalIlluminationQuality"), TEXT("sg.ReflectionQuality"), TEXT("r.S04.DecalIndex.LeafCapacity"), TEXT("r.S04.DecalIndex.SmallThreshold"), TEXT("r.S04.DecalIndex.RecordMetrics"), TEXT("r.S04.DecalIndex.ImageAudit"), TEXT("r.Test.FreezeTemporalSequences"), TEXT("r.TemporalAA.Debug.OverrideTemporalIndex") };
        for (const TCHAR* Name : Names)
        {
            IConsoleVariable* CVar = IConsoleManager::Get().FindConsoleVariable(Name);
            Settings += FString::Printf(TEXT("  \"%s\": \"%s\",\n"), Name, CVar ? *CVar->GetString() : TEXT("unavailable"));
        }
        Settings += GEngine && GEngine->bUseFixedFrameRate ? TEXT("  \"fixed_frame_rate\": true,\n") : TEXT("  \"fixed_frame_rate\": false,\n");
        const FPlatformMemoryStats Memory = FPlatformMemory::GetStats();
        Settings += FString::Printf(TEXT("  \"used_physical_mb\": %.3f, \"peak_used_physical_mb\": %.3f, \"available_physical_mb\": %.3f,\n"), double(Memory.UsedPhysical)/(1024*1024), double(Memory.PeakUsedPhysical)/(1024*1024), double(Memory.AvailablePhysical)/(1024*1024));
        const FIntPoint Size = GEngine && GEngine->GameViewport && GEngine->GameViewport->Viewport ? GEngine->GameViewport->Viewport->GetSizeXY() : FIntPoint::ZeroValue;
        Settings += FString::Printf(TEXT("  \"width\": %d, \"height\": %d, \"smooth_frame_rate\": %s, \"fixed_simulation_step\": %.12f, \"use_fixed_simulation_step\": %s, \"scene_case\": \"%s\"\n}\n"), Size.X, Size.Y, GEngine && GEngine->bSmoothFrameRate ? TEXT("true") : TEXT("false"), FApp::GetFixedDeltaTime(), FApp::UseFixedTimeStep() ? TEXT("true") : TEXT("false"), *SceneCase);
        FFileHelper::SaveStringToFile(Settings, *(OutputDir / TEXT("effective-settings.json")));
        bReady = true;
        PresentationStart=FPlatformTime::Seconds();
        PresentationRouteStart=PresentationStart;
        const IConsoleVariable* GI=IConsoleManager::Get().FindConsoleVariable(TEXT("r.DynamicGlobalIlluminationMethod"));
        QualityLabel=GI && GI->GetInt()==1 ? TEXT("Lumen + VSM") : TEXT("Controlled");
        LastWallTime = FPlatformTime::Seconds();
        UE_LOG(LogTemp, Display, TEXT("S04_READY seed=%d requested_D=%d warmup=%d samples=%d"), Seed, Count, WarmupFrames, SampleFrames);
        return;
    }
    const double Now = FPlatformTime::Seconds();
    const double WallMs = (Now - LastWallTime) * 1000;
    LastWallTime = Now;
    // Set this tick's camera before the viewport builds its view family.
    // Its FrameCounter is an explicit copy of this tick's GFrameCounter.
    const int32 TotalWarmupFrames = 1000 + WarmupFrames;
    const int32 Sample = Frame - TotalWarmupFrames;
    static bool bTraveledOnce = false;
    if (Sample == 500 && !bTraveledOnce && FParse::Param(FCommandLine::Get(),TEXT("S04TravelOnce")))
    {
        bTraveledOnce = true;
        FFileHelper::SaveStringToFile(FramesCsv,*(OutputDir/TEXT("travel-before-game-frames.csv")));
        UE_LOG(LogTemp,Display,TEXT("S04_TRAVEL_BEGIN game_frame=%llu sample=%d"),GFrameCounter,Sample);
        UGameplayStatics::OpenLevel(this,FName(TEXT("/Game/S04DecalDemo/L_Street")));
        return;
    }
    if (bBenchmark && SceneCase == TEXT("Lifecycle")) { RunLifecycleEvent(Sample); }
    if (bBenchmark) { RunWorkloadEvent(Sample); }
    const int32 WarmRoute = Frame < 1000 ? Frame : (1000 - WarmupFrames % 1000 + Frame - 1000) % 1000;
    if (bBenchmark) { SetRouteSample(Sample < 0 ? WarmRoute : Sample); }
    else { HandlePresentation(DeltaSeconds,Now,WallMs); }
    if (bBenchmark && Sample == 0) { TRACE_BEGIN_REGION(TEXT("S04Samples")); TRACE_BOOKMARK(TEXT("S04_SAMPLE_START game_frame=%llu"), GFrameCounter); }
    if (bBenchmark && Sample == SampleFrames-1) { TRACE_BOOKMARK(TEXT("S04_SAMPLE_END game_frame=%llu"), GFrameCounter); }
    if (bBenchmark && Sample >= 0 && Sample < SampleFrames)
    {
        if ((GShaderCompilingManager && GShaderCompilingManager->IsCompiling()) || IsAsyncLoading() || IStreamingManager::Get().GetNumWantingResources()>0) { bRunInvalid=true; }
        SampleFrameIds.Add(GFrameCounter,Sample);
        FramesCsv += FString::Printf(TEXT("%d,%llu,%d,%.9f\n"), Sample, static_cast<unsigned long long>(GFrameCounter), Count, WallMs);
    }
    if (bBenchmark && (Sample == 0 || Sample == 250 || Sample == 500 || Sample == 750 || Sample == 999) && FParse::Param(FCommandLine::Get(), TEXT("S04Screenshot")))
    {
        FScreenshotRequest::RequestScreenshot(OutputDir / FString::Printf(TEXT("scene-%04d.png"),Sample), false, false);
    }
    if (bBenchmark && bCaptureRoute && Sample>=0 && Sample<SampleFrames && Sample%CaptureStep==0)
    { FScreenshotRequest::RequestScreenshot(OutputDir/FString::Printf(TEXT("route-%04d.png"),Sample),false,false); }
    ++Frame;
    if (bBenchmark && Frame > TotalWarmupFrames + SampleFrames)
    {
        if (bRecordMetrics)
        {
            bool Complete=true;
            for (const auto& Pair:SampleFrameIds) { Complete &= PrimaryRendererRows.Contains(Pair.Key); }
            if (!Complete && Frame<TotalWarmupFrames+SampleFrames+120) { return; }
            if (!Complete) { UE_LOG(LogTemp,Error,TEXT("S04 missing renderer metric events after drain")); FPlatformMisc::RequestExitWithStatus(false,5); return; }
        }
        TRACE_END_REGION(TEXT("S04Samples"));
        const bool bSaved = FFileHelper::SaveStringToFile(FramesCsv, *(OutputDir / TEXT("game-frames.csv"))) && SaveMetricResults();
        UE_LOG(LogTemp, Display, TEXT("S04_SAMPLES_COMPLETE samples=%d saved=%d"), SampleFrames, bSaved);
        FPlatformMisc::RequestExitWithStatus(false, !bSaved ? 4 : (bRunInvalid ? 6 : 0));
    }
}

void AS04DemoScene::EndPlay(const EEndPlayReason::Type Reason)
{
    if (bScaleScene && !Decals.IsEmpty())
    {
        // Scene removal uses a linear search plus RemoveAtSwap. Releasing the
        // first proxy, then the remaining insertion order in reverse, keeps the
        // next proxy at slot zero. This changes teardown only, never timed work.
        Decals[0]->DestroyComponent();
        for (int32 I=Decals.Num()-1;I>0;--I) { Decals[I]->DestroyComponent(); }
        Decals.Reset();
    }
    if (bRecordMetrics)
    {
        if (IConsoleVariable* Enabled=IConsoleManager::Get().FindConsoleVariable(TEXT("r.S04.DecalIndex.RecordMetrics")))
        { Enabled->Set(PreviousRecordMetrics,ECVF_SetByCode); }
    }
    if (IConsoleVariable* Stream=IConsoleManager::Get().FindConsoleVariable(TEXT("r.S04.DecalIndex.MetricStream")))
    { Stream->OnChangedDelegate().RemoveAll(this); }
    if (BatchProxies.Num() && GetWorld()->Scene)
    {
        TArray<FDeferredDecalUpdateParams> Updates;
        for (FDeferredDecalProxy* Proxy:BatchProxies)
        {
            FDeferredDecalUpdateParams& U=Updates.AddDefaulted_GetRef();
            U.DecalProxy=Proxy;
            U.OperationType=FDeferredDecalUpdateParams::EOperationType::RemoveFromSceneAndDelete;
        }
        GetWorld()->Scene->BatchUpdateDecals(MoveTemp(Updates));
        BatchProxies.Reset();
    }
    FApp::SetFixedDeltaTime(SavedFixedDelta);
    FApp::SetUseFixedTimeStep(bSavedUseFixedTimeStep);
    Super::EndPlay(Reason);
}

void AS04DemoScene::RunLifecycleEvent(int32 Sample)
{
    const TCHAR* Event = nullptr;
    if (Sample == 10 || Sample == 50)
    {
        UDecalComponent* D=NewObject<UDecalComponent>(this);
        D->SetupAttachment(RootComponent);
        D->SetRelativeLocationAndRotation(FVector(50,573,200),FRotator(0,-90,0));
        D->DecalSize=FVector(8,9,9);
        D->SetDecalMaterial(MarkMaterial);
        D->SetFadeScreenSize(0);
        D->RegisterComponent();
        Decals.Add(D);
        Event=Sample==10 ? TEXT("add") : TEXT("reallocate_after_delete");
    }
    else if (Sample == 30)
    {
        Decals[3]->DestroyComponent();
        Decals.RemoveAtSwap(3);
        Event=TEXT("remove_non_last");
    }
    else if (Sample == 70 || Sample == 90)
    {
        Decals[0]->SetRelativeLocation(FVector(100,573,200));
        if (Sample==90)
        {
            Decals[0]->SetRelativeLocation(FVector(200,573,210));
            Decals[0]->SetRelativeLocation(FVector(300,573,220));
        }
        Event=Sample==70 ? TEXT("single_transform") : TEXT("same_frame_transforms");
    }
    else if (Sample == 110 || Sample == 130 || Sample == 150)
    {
        Decals[0]->SetRelativeScale3D(Sample==110 ? FVector(-1,3,0.5) : (Sample==130 ? FVector(100000,1000,1) : FVector::OneVector));
        Event=Sample==110 ? TEXT("negative_nonuniform_scale") : (Sample==130 ? TEXT("huge_decal") : TEXT("restore_scale"));
    }
    else if (Sample == 170 || Sample == 190)
    {
        Decals[0]->SetRelativeLocation(Sample==170 ? FVector(1.e7,0,0) : FVector(100,573,200));
        Event=Sample==170 ? TEXT("supported_coordinate_endpoint") : TEXT("restore_location");
    }
    else if (Sample == 200 || Sample == 210 || Sample == 230)
    {
        TArray<FDeferredDecalUpdateParams> Updates;
        const auto Add=[&](const FVector& Position)
        {
            FDeferredDecalSceneProxyDesc Desc;
            Desc.Component=Decals[1];
            Desc.DecalMaterial=MarkMaterial;
            Desc.TransformWithDecalScale=FTransform(FRotator(0,-90,0),Position,FVector(8,9,9));
            Desc.Bounds=FBoxSphereBounds(Position,FVector(20),35);
            Desc.bDrawInGame=true;
            Desc.bDrawInEditor=true;
            Desc.FadeScreenSize=0;
            FDeferredDecalProxy* Proxy=new FDeferredDecalProxy(Desc);
            BatchProxies.Add(Proxy);
            FDeferredDecalUpdateParams& U=Updates.AddDefaulted_GetRef();
            U.OperationType=FDeferredDecalUpdateParams::EOperationType::AddToSceneAndUpdate;
            U.DecalProxy=Proxy; U.Transform=Desc.TransformWithDecalScale; U.Bounds=Desc.Bounds; U.FadeScreenSize=0;
        };
        const auto Remove=[&](int32 I)
        {
            FDeferredDecalUpdateParams& U=Updates.AddDefaulted_GetRef();
            U.OperationType=FDeferredDecalUpdateParams::EOperationType::RemoveFromSceneAndDelete;
            U.DecalProxy=BatchProxies[I];
            BatchProxies.RemoveAt(I);
        };
        if (Sample==200) { Add(FVector(0,573,250)); Add(FVector(100,573,250)); }
        if (Sample==210)
        {
            FDeferredDecalUpdateParams& U=Updates.AddDefaulted_GetRef();
            U.DecalProxy=BatchProxies[0]; U.Transform=FTransform(FRotator(0,-90,0),FVector(200,573,250),FVector(8,9,9));
            U.Bounds=FBoxSphereBounds(FVector(200,573,250),FVector(20),35); U.FadeScreenSize=0;
            Remove(1); Add(FVector(300,573,250));
        }
        if (Sample==230) { while (BatchProxies.Num()) { Remove(0); } }
        GetWorld()->Scene->BatchUpdateDecals(MoveTemp(Updates));
        Event=Sample==200 ? TEXT("batch_add") : (Sample==210 ? TEXT("mixed_batch_add_update_remove") : TEXT("batch_remove"));
    }
    else if (Sample==250) { Decals[0]->SetFadeOut(0,1000,false); Event=TEXT("live_time_fade"); }
    else if (Sample==270) { Decals[0]->SetSortOrder(7); Event=TEXT("sort_proxy_recreation"); }
    else if (Sample==290 || Sample==310) { Decals[0]->SetVisibility(Sample==310); Event=Sample==290 ? TEXT("hide") : TEXT("show"); }
    else if (Sample==330) { Decals[0]->SetDecalMaterial(MarkMaterial); Event=TEXT("material_proxy_recreation"); }
    else if (Sample==350 || Sample==370)
    {
        const bool bRebased=GetWorld()->SetNewWorldOrigin(Sample==350 ? FIntVector(100000,0,0) : FIntVector::ZeroValue);
        check(bRebased);
        Event=Sample==350 ? TEXT("world_origin_shift") : TEXT("world_origin_restore");
    }
    else if (Sample==390)
    {
        CaptureTarget=NewObject<UTextureRenderTarget2D>(this);
        CaptureTarget->InitAutoFormat(256,256);
        Capture=NewObject<USceneCaptureComponent2D>(this);
        Capture->bCaptureEveryFrame=false;
        Capture->bCaptureOnMovement=false;
        Capture->TextureTarget=CaptureTarget;
        Capture->SetWorldLocationAndRotation(Camera->GetActorLocation(),Camera->GetActorRotation());
        Capture->RegisterComponent();
        Capture->CaptureScene();
        Event=TEXT("scene_capture_create");
    }
    else if (Sample==400) { Capture->CaptureScene(); Event=TEXT("scene_capture_again"); }
    else if (Sample==410) { Capture->DestroyComponent(); Capture=nullptr; Event=TEXT("scene_capture_unload"); }
    if (Event)
    {
        UE_LOG(LogTemp,Display,TEXT("S04_LIFECYCLE_EVENT sample=%d game_frame=%llu event=%s component_count=%d"),Sample,GFrameCounter,Event,Decals.Num());
    }
}

void AS04DemoScene::RunWorkloadEvent(int32 Sample)
{
    if (Sample<0 || (bBenchmark && Sample>=SampleFrames)) { return; }
    if (SceneCase==TEXT("CandidateRecovery") && Sample==400)
    {
        bRecoverySparse=true;
        UE_LOG(LogTemp,Display,TEXT("S04_WORKLOAD_EVENT sample=%d game_frame=%llu event=camera_to_sparse"),Sample,GFrameCounter);
    }
    if (SceneCase==TEXT("TransformChurn") || SceneCase==TEXT("TransformStorm"))
    {
        const int32 Percent=SceneCase==TEXT("TransformStorm") ? 100 : MutationPercent;
        const int32 Updates=FMath::Max(1,FMath::DivideAndRoundUp(Count*Percent,100));
        const FVector Offset(10*FMath::Sin((Sample+1)*0.1),0,5*FMath::Cos((Sample+1)*0.1));
        for (int32 I=0;I<Updates;++I) { Decals[I]->SetRelativeLocation(InitialLocations[I]+Offset); }
        if (Sample==0) { UE_LOG(LogTemp,Display,TEXT("S04_WORKLOAD_CONFIG transform_updates_per_frame=%d percent=%d"),Updates,Percent); }
    }
    const bool bShot=SceneCase==TEXT("SustainedShots") && Sample%6==0;
    const bool bBurst=SceneCase==TEXT("Burst16") && Sample%60==0;
    if (bShot || bBurst)
    {
        const int32 Pairs=bBurst ? 16 : 1;
        for (int32 N=0;N<Pairs;++N)
        {
            const int32 I=(Sample/6+N)%FMath::Min(Count,128);
            const FTransform Transform=Decals[I]->GetRelativeTransform();
            const FVector Size=Decals[I]->DecalSize;
            UMaterialInterface* Material=Decals[I]->GetDecalMaterial();
            const int32 Layer=Decals[I]->SortOrder;
            Decals[I]->DestroyComponent();
            UDecalComponent* D=NewObject<UDecalComponent>(this,*FString::Printf(TEXT("Shot_%06d_%02d"),Sample,N));
            D->SetupAttachment(RootComponent); D->SetRelativeTransform(Transform);
            D->DecalSize=Size; D->SetDecalMaterial(Material); D->SetSortOrder(Layer); D->SetFadeScreenSize(0);
            D->SetComponentTickEnabled(false); D->RegisterComponent(); Decals[I]=D;
        }
        // Event logs are diagnostic only; formal runs record the rebuild flag
        // in the buffered renderer metric stream rather than logging per shot.
        const IConsoleVariable* Detail=IConsoleManager::Get().FindConsoleVariable(TEXT("r.S04.DecalIndex.ProfileDetail"));
        if (Detail && Detail->GetInt()>0) { UE_LOG(LogTemp,Display,TEXT("S04_WORKLOAD_EVENT sample=%d game_frame=%llu event=%s pairs=%d"),Sample,GFrameCounter,bBurst ? TEXT("burst16") : TEXT("shot"),Pairs); }
    }
}

void AS04DemoScene::OnRendererMetric(IConsoleVariable* Variable)
{
    check(IsInGameThread());
    if (!GetWorld() || !GetWorld()->Scene) { return; }
    const FString Payload=Variable->GetString();
    TArray<FString> V; Payload.ParseIntoArray(V,TEXT(","),false);
    if (V.Num()!=37) { bRunInvalid=true; return; }
    if (FCString::Strtoui64(*V[1],nullptr,10)!=uint64(UPTRINT(GetWorld()->Scene->GetRenderScene()))) { return; }
    const FString Row=Payload+FString::Printf(TEXT(",%.9f,%.9f,%.9f,%llu\n"),
        FPlatformTime::ToMilliseconds(GGameThreadTime),FPlatformTime::ToMilliseconds(GGameThreadWaitTime),
        FPlatformTime::ToMilliseconds(GGameThreadTimeCriticalPath),GFrameCounter);
    if (bBenchmark) { RendererCsv+=Row; }
    if (FCString::Atoi(*V[2])==0 && FCString::Atoi(*V[3])==0)
    {
        if (bBenchmark) { PrimaryRendererRows.Add(FCString::Strtoui64(*V[0],nullptr,10),Row); }
        bHasRenderMetrics=true;
        LastMetricFrame=FCString::Strtoui64(*V[0],nullptr,10);
        LastMetricBytes=FCString::Strtoui64(*V[14],nullptr,10);
        LastMetricNodes=FCString::Atoi(*V[11]);
        LastMetricBuildMs=FCString::Atod(*V[21]);
        LastMetricMode=FCString::Atoi(*V[4]); LastMetricD=FCString::Atoi(*V[8]);
        LastMetricC=FCString::Atoi(*V[9]); LastMetricK=FCString::Atoi(*V[10]);
        LastMetricFallback=V[18];
        LastMetricWorkMs=FCString::Atod(*V[19])+FCString::Atod(*V[25])+FCString::Atod(*V[36]);
        LastMetricGpuMs=FCString::Atod(*V[33]);
    }
}

int64 S04QueryLocalVideoMemory(int64& Budget);
bool AS04DemoScene::SaveMetricResults()
{
    const FPlatformMemoryStats Memory=FPlatformMemory::GetStats();
    int64 VideoBudget=-1;
    const int64 LocalUsage=S04QueryLocalVideoMemory(VideoBudget);
    const int64 VRAM=LocalUsage>=0 ? LocalUsage : (GRHISupportsGPUUsage ? int64(RHIGetGPUUsage(0).CurrentProcessMemoryUsage) : -1);
    const APlayerController* Player=GetWorld()->GetFirstPlayerController();
    const bool bCinematic=Player && Player->bCinematicMode;
    const FString Summary=FString::Printf(TEXT("{\"used_physical_bytes\":%llu,\"peak_process_physical_bytes\":%llu,\"available_physical_bytes\":%llu,\"vram_process_bytes_at_end\":%lld,\"vram_local_budget_bytes\":%lld,\"vram_source\":\"%s\",\"gpu_usage_supported\":%s,\"sampling_shader_async_or_streaming_detected\":%s,\"route_resource_warmup_frames\":1000,\"additional_warmup_frames\":%d,\"cinematic_mode\":%s,\"record_metrics\":%s}\n"),
        uint64(Memory.UsedPhysical),uint64(Memory.PeakUsedPhysical),uint64(Memory.AvailablePhysical),VRAM,VideoBudget,LocalUsage>=0 ? TEXT("DXGI process local segment at end; not peak") : TEXT("RHI usage or unavailable"),
        GRHISupportsGPUUsage ? TEXT("true") : TEXT("false"),bRunInvalid ? TEXT("true") : TEXT("false"),WarmupFrames,bCinematic ? TEXT("true") : TEXT("false"),bRecordMetrics ? TEXT("true") : TEXT("false"));
    bool Saved=FFileHelper::SaveStringToFile(Summary,*(OutputDir/TEXT("run-validation.json")));
    if (!bRecordMetrics) { return Saved; }
    FString Sampled=S04MetricHeader;
    TArray<uint64> Keys; SampleFrameIds.GetKeys(Keys); Keys.Sort();
    for (uint64 Key:Keys)
    {
        const FString* Row=PrimaryRendererRows.Find(Key);
        if (!Row) { return false; }
        Sampled+=*Row;
    }
    Saved &= FFileHelper::SaveStringToFile(RendererCsv,*(OutputDir/TEXT("renderer-all-views.csv")));
    Saved &= FFileHelper::SaveStringToFile(Sampled,*(OutputDir/TEXT("renderer-frames.csv")));
    return Saved;
}
