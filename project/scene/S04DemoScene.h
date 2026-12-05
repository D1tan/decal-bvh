#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "GameFramework/HUD.h"
#include "S04DemoScene.generated.h"

class UDecalComponent;
class UStaticMeshComponent;
class UMaterialInterface;
class ACameraActor;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class FDeferredDecalProxy;
class IConsoleVariable;
class UTextRenderComponent;

/** One manager, persistent components, no per-decal actor or tick. */
UCLASS()
class S04DECALDEMO_API AS04DemoScene : public AActor
{
    GENERATED_BODY()
public:
    AS04DemoScene();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    friend class AS04DemoHUD;
    UPROPERTY() TArray<TObjectPtr<UDecalComponent>> Decals;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Surfaces;
    UPROPERTY() TArray<TObjectPtr<UTextRenderComponent>> Signs;
    UPROPERTY() TArray<TObjectPtr<UMaterialInterface>> MarkMaterials;
    UPROPERTY() TObjectPtr<UMaterialInterface> MarkMaterial;
    UPROPERTY() TObjectPtr<ACameraActor> Camera;
    UPROPERTY() TObjectPtr<USceneCaptureComponent2D> Capture;
    UPROPERTY() TObjectPtr<UTextureRenderTarget2D> CaptureTarget;
    TArray<FDeferredDecalProxy*> BatchProxies;
    TArray<FVector> InitialLocations;
    int32 MutationPercent = 1;
    int32 CandidatePercent = 1;
    bool bRecoverySparse = false;
    FString SceneCase = TEXT("StaticStreet");
    bool bDefaultFade = false;
    int32 Count = 256;
    bool bScaleScene = false;
    FString ScaleView = TEXT("Route");
    double ScaleDuration = 0;
    bool bScaleCaptureReady = false;
    int32 ScalePlacementStep = 0;
    FString ScalePresentationCsv;
    void BuildScaleDistrict();
    void SetScaleCamera(int32 Sample);
    void HandleScalePresentation(double Now);
    int32 Seed = 596;
    int32 WarmupFrames = 300;
    int32 SampleFrames = 1000;
    int32 Frame = 0;
    double LastWallTime = 0;
    double SavedFixedDelta = 0;
    bool bSavedUseFixedTimeStep = false;
    bool bBenchmark = false;
    bool bReady = false;
    FString OutputDir;
    FString FramesCsv;
    FString RendererCsv;
    TMap<uint64,FString> PrimaryRendererRows;
    TMap<uint64,int32> SampleFrameIds;
    bool bRecordMetrics = false;
    int32 PreviousRecordMetrics = 0;
    bool bRunInvalid = false;
    int32 LastMetricD = 0;
    int32 LastMetricC = 0;
    int32 LastMetricK = 0;
    int32 LastMetricMode = 0;
    double LastMetricWorkMs = 0;
    double LastMetricGpuMs = 0;
    FString LastMetricFallback;
    bool bHasRenderMetrics = false;
    uint64 LastMetricFrame = 0;
    uint64 LastMetricBytes = 0;
    int32 LastMetricNodes = 0;
    double LastMetricBuildMs = 0;
    bool bWalkMode = false;
    bool bOverviewMode = false;
    bool bDebugStats = false;
    bool bRestartPending = false;
    int32 Sector = 0;
    double PresentationStart = 0;
    double PresentationRouteStart = 0;
    double LastPresentationStats = 0;
    int32 LastPresentationEvent = -1;
    TArray<FVector2D> PresentationHistory;
    double PresentationMeanMs = 0;
    double PresentationP95Ms = 0;
    FString QualityLabel;
    bool bPresentationSmokeShot = false;
    bool bCaptureRoute = false;
    int32 CaptureStep = 2;
    void HandlePresentation(float DeltaSeconds,double Now,double WallMs);
    void RequestSession(int32 NewMode,int32 NewCount,const FString& NewCase);
    void OnRendererMetric(IConsoleVariable* Variable);
    bool SaveMetricResults();
    void AddSurface(const FVector& Location, const FVector& Scale,
        const TCHAR* MaterialPath=TEXT("/Game/S04DecalDemo/M_Surface.M_Surface"),
        const TCHAR* MeshPath=TEXT("/Engine/BasicShapes/Cube.Cube"));
    void SetRouteSample(int32 Sample);
    void RunLifecycleEvent(int32 Sample);
    void RunWorkloadEvent(int32 Sample);
};

UCLASS()
class S04DECALDEMO_API AS04DemoHUD : public AHUD
{
    GENERATED_BODY()
public:
    UPROPERTY() TObjectPtr<AS04DemoScene> Manager;
    virtual void DrawHUD() override;
    void DrawScaleHUD();
};
