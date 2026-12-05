#include "S04DemoScene.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/DecalComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformTime.h"
#include "InputCoreTypes.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

static void S04AddPlacementLight(AS04DemoScene* Owner)
{
    // Inspection only, after the real-time comparison has finished recording.
    UPointLightComponent* Light=NewObject<UPointLightComponent>(Owner);
    Light->SetMobility(EComponentMobility::Movable);
    Light->SetWorldLocation(FVector(-12000,-2900,650));
    Light->SetIntensityUnits(ELightUnits::Candelas);
    Light->SetIntensity(200);Light->SetAttenuationRadius(5000);
    Light->SetCastShadows(false);Light->RegisterComponent();
}

// Separate exploratory workload. It does not alter the frozen D experiment.
void AS04DemoScene::BuildScaleDistrict()
{
    constexpr int32 PerWall=4096,Columns=16;
    const int32 Local=FMath::Min(Count,128),Walls=FMath::DivideAndRoundUp(Count-Local,PerWall);
    const int32 Rows=FMath::Max(1,FMath::DivideAndRoundUp(Walls,Columns));
    AddSurface(FVector(0,0,-25),FVector(22,22,.5),TEXT("/Game/S04DecalDemo/M_Road.M_Road"));
    AddSurface(FVector(0,600,600),FVector(12,.5,12));
    AddSurface(FVector(0,-Rows*1100.,-25),FVector(265,Rows*22.+16,.5),TEXT("/Game/S04DecalDemo/M_Road.M_Road"));
    FString Layout=TEXT("wall,column,row,center_x,center_y,center_z,first_id,count\n");
    for(int32 W=0;W<Walls;++W)
    {
        const double X=(W%Columns-7.5)*1600,Y=-(W/Columns+1)*2200.+600;
        AddSurface(FVector(X,Y,600),FVector(12,.5,12));
        Layout+=FString::Printf(TEXT("%d,%d,%d,%.3f,%.3f,600,%d,%d\n"),W,W%Columns,W/Columns,X,Y,Local+W*PerWall,FMath::Min(PerWall,Count-Local-W*PerWall));
    }
    FFileHelper::SaveStringToFile(Layout,*(OutputDir/TEXT("placement-walls.csv")));
    FString Manifest=TEXT("id,group,material,sort_order,x,y,z,pitch,yaw,roll,size_x,size_y,size_z,fade_screen_size\n");
    Manifest.Reserve(Count*140);Decals.Reserve(Count);InitialLocations.Reserve(Count);
    FRandomStream Random(Seed);
    for(int32 Id=0;Id<Count;++Id)
    {
        const bool Near=Id<Local;const int32 Index=Id-Local,Wall=Near?0:Index/PerWall,Slot=Near?Id:Index%PerWall;
        const double X=Near ? Random.FRandRange(-460,460) : (Wall%Columns-7.5)*1600.+(Slot%64-31.5)*17.;
        const double Y=Near ? 573. : -(Wall/Columns+1)*2200.+573.;
        const double Z=Near ? Random.FRandRange(65,440) : 64.+(Slot/64)*17.;
        const FVector Position(X,Y,Z);const FRotator Rotation(0,-90,Near?Random.FRandRange(-180,180):0);
        UDecalComponent* Decal=NewObject<UDecalComponent>(this,*FString::Printf(TEXT("Scale_%07d"),Id));
        // Static world-space components need no shared attachment list.
        // Ownership still belongs to this manager; avoid quadratic setup/teardown.
        Decal->SetWorldLocationAndRotation(Position,Rotation);
        Decal->DecalSize=FVector(8,6,6);const int32 MaterialIndex=Id%20==0?1:0;
        Decal->SetDecalMaterial(MarkMaterials[MaterialIndex]);Decal->SetSortOrder(MaterialIndex);
        Decal->SetFadeScreenSize(0);Decal->SetComponentTickEnabled(false);Decal->RegisterComponent();
        Decals.Add(Decal);InitialLocations.Add(Position);
        Manifest+=FString::Printf(TEXT("%d,%s,%s,%d,%.3f,%.3f,%.3f,0,-90,%.3f,8,6,6,0\n"),Id,Near?TEXT("Local"):TEXT("RemoteGrid"),*MarkMaterials[MaterialIndex]->GetPathName(),MaterialIndex,X,Y,Z,Rotation.Roll);
        if(Id%65536==0)UE_LOG(LogTemp,Display,TEXT("S04_SCALE_GENERATING %d/%d"),Id,Count);
    }
    FFileHelper::SaveStringToFile(Manifest,*(OutputDir/TEXT("scene-manifest.csv")));
    const FString Spec=FString::Printf(TEXT("{\"case\":\"ScaleDistrict\",\"D\":%d,\"local\":%d,\"remote_walls\":%d,\"columns\":16,\"rows\":%d,\"max_decals_per_wall\":4096,\"wall_grid\":\"64x64\",\"spacing_cm\":17,\"all_components_real\":true,\"world_partition\":false,\"per_decal_actor_or_tick\":false}\n"),Count,Local,Walls,Rows);
    FFileHelper::SaveStringToFile(Spec,*(OutputDir/TEXT("placement.json")));
    ScalePresentationCsv=TEXT("elapsed_s,wall_ms,mode,D,C,K,decal_cpu_ms,gpu_unit_ms,rt_frame\n");
}

void AS04DemoScene::SetScaleCamera(int32 Sample)
{
    if(!bBenchmark && ScaleView==TEXT("Overview"))
    {
        const int32 Rows=FMath::Max(1,FMath::DivideAndRoundUp(FMath::Max(0,Count-128),4096*16));
        const FVector Center(0,-Rows*1100.,0),Position(0,Center.Y-Rows*1400.-6500,Rows*1800.+11000);
        Camera->GetCameraComponent()->SetFieldOfView(70);Camera->SetActorLocationAndRotation(Position,(Center-Position).Rotation());return;
    }
    if(!bBenchmark && ScaleView==TEXT("Closeup"))
    {
        Camera->GetCameraComponent()->SetFieldOfView(60);
        Camera->SetActorLocationAndRotation(FVector(-12000,-3200,600),FRotator(0,90,0));return;
    }
    Camera->GetCameraComponent()->SetFieldOfView(75);
    const double Phase=(Sample%1000)*UE_TWO_PI/1000.;
    const FVector Position(-220+150*FMath::Sin(Phase),-100,230);
    const FVector Target(150,573,260+30*FMath::Cos(Phase));
    Camera->SetActorLocationAndRotation(Position,(Target-Position).Rotation());
}

void AS04DemoScene::HandleScalePresentation(double Now)
{
    double Elapsed=Now-PresentationStart;
    if(APlayerController* PC=GetWorld()->GetFirstPlayerController())
    {
        if(!bScaleCaptureReady)
        {
            // Begin the presentation clock after the first drawable tick, not
            // before mass registration/first-view work. Recording begins later.
            PresentationStart=PresentationRouteStart=Now;Elapsed=0;
            PresentationHistory.Reset();PresentationMeanMs=PresentationP95Ms=0;
            // Overview is a separate placement illustration, never a timing view.
            if(ScaleView==TEXT("Overview"))PC->ConsoleCommand(TEXT("ShowFlag.Decals 0"),false);
            if(ScaleView==TEXT("Closeup"))S04AddPlacementLight(this);
            bScaleCaptureReady=true;
        }
        if(PC->WasInputKeyJustPressed(EKeys::O))
        {
            ScaleView=ScaleView==TEXT("Overview")?TEXT("Route"):TEXT("Overview");
            PC->ConsoleCommand(ScaleView==TEXT("Overview")?TEXT("ShowFlag.Decals 0"):TEXT("ShowFlag.Decals 1"),false);
        }
    }
    if(FParse::Param(FCommandLine::Get(),TEXT("S04ScalePlacement")))
    {
        if(Elapsed>=24 && ScalePlacementStep==0)
        {ScaleView=TEXT("Closeup");S04AddPlacementLight(this);ScalePlacementStep=1;}
        else if(Elapsed>=26 && ScalePlacementStep==1)
        {ScalePlacementStep=2;FScreenshotRequest::RequestScreenshot(OutputDir/TEXT("placement-closeup.png"),false,false);}
        else if(Elapsed>=28 && ScalePlacementStep==2)
        {
            ScaleView=TEXT("Overview");ScalePlacementStep=3;
            if(APlayerController* PC=GetWorld()->GetFirstPlayerController())PC->ConsoleCommand(TEXT("ShowFlag.Decals 0"),false);
        }
        else if(Elapsed>=30 && ScalePlacementStep==3)
        {ScalePlacementStep=4;FScreenshotRequest::RequestScreenshot(OutputDir/TEXT("placement-overview.png"),false,false);}
    }
    SetScaleCamera(FMath::FloorToInt(Elapsed*60)%1000);
    const double LastWall=PresentationHistory.IsEmpty()?0:PresentationHistory.Last().Y;
    ScalePresentationCsv+=FString::Printf(TEXT("%.6f,%.6f,%d,%d,%d,%d,%.6f,%.6f,%llu\n"),Elapsed,LastWall,LastMetricMode,LastMetricD,LastMetricC,LastMetricK,LastMetricWorkMs,LastMetricGpuMs,LastMetricFrame);
    if(Elapsed>8 && FParse::Param(FCommandLine::Get(),TEXT("S04ScaleScreenshot")) && !bPresentationSmokeShot)
    {bPresentationSmokeShot=true;FScreenshotRequest::RequestScreenshot(OutputDir/TEXT("scale.png"),false,false);}
    if(Elapsed>5 && LastPresentationEvent<0)
    {LastPresentationEvent=0;UE_LOG(LogTemp,Display,TEXT("S04_SCALE_CAPTURE_READY view=%s mode=%d D=%d"),*ScaleView,LastMetricMode,LastMetricD);}
    if(ScaleDuration>0 && Elapsed>=ScaleDuration)
    {
        FFileHelper::SaveStringToFile(ScalePresentationCsv,*(OutputDir/TEXT("presentation-frames.csv")));
        FPlatformMisc::RequestExitWithStatus(false,0);
    }
}

void AS04DemoHUD::DrawScaleHUD()
{
    const AS04DemoScene& M=*Manager;const FLinearColor White(.94,.94,.94),Muted(.7,.7,.7);
    DrawRect(FLinearColor(.02,.02,.02,.88),18,18,610,142);
    const auto Text=[&](const FString& S,float Y,float Scale,const FLinearColor& Color){DrawText(S,Color,34,Y,GEngine->GetMediumFont(),Scale,false);};
    const TCHAR* Mode=M.LastMetricMode==1?TEXT("BVH"):(M.LastMetricMode==3?TEXT("CACHED SCAN"):TEXT("LINEAR SCAN"));
    if(M.ScaleView==TEXT("Overview"))
    {
        Text(TEXT("DECAL PLACEMENT / OVERVIEW"),30,1.2,White);
        Text(FString::Printf(TEXT("%d loaded decals / 128 near camera"),M.Count),67,1.15,White);
        Text(TEXT("Remote walls: 64 x 64 decals each / 17 cm spacing"),99,.9,Muted);
        Text(TEXT("Layout view only: decal drawing disabled at this distance"),128,.8,Muted);return;
    }
    if(M.ScaleView==TEXT("Closeup"))
    {
        Text(TEXT("DECAL PLACEMENT / ONE REMOTE WALL"),30,1.2,White);
        Text(TEXT("4096 real decal components / 64 x 64 grid"),67,1.1,White);
        Text(TEXT("12 cm marks / 17 cm spacing / inspection fill light"),104,.95,Muted);return;
    }
    Text(FString::Printf(TEXT("%s  /  %d LOADED DECALS"),Mode,M.LastMetricD),29,1.15,White);
    Text(M.PresentationMeanMs>0?FString::Printf(TEXT("%.1f FPS     %.2f ms"),1000/M.PresentationMeanMs,M.PresentationMeanMs):TEXT("WARMING UP"),62,1.9,White);
    Text(FString::Printf(TEXT("Decal CPU %.2f ms   /   Candidates %d   /   Visible %d"),M.LastMetricWorkMs,M.LastMetricC,M.LastMetricK),112,.95,Muted);
    Text(TEXT("Live wall-clock values / 2 second window / O: layout overview"),139,.72,Muted);
}
