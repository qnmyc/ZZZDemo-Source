#pragma once
#include "Engine/GameEngine.h"
#include "ReelGameEngine.generated.h"

/** Process-local rendering budget. Dedicated-server simulation is untouched. */
UCLASS(Config=Engine)
class REEL_API UReelGameEngine : public UGameEngine
{
    GENERATED_BODY()
public:
    virtual void Init(IEngineLoop* InEngineLoop) override;
    virtual void Tick(float DeltaSeconds,bool bIdleMode) override;
    virtual void PreExit() override;
    virtual float GetMaxTickRate(float DeltaTime,bool bAllowFrameRateSmoothing=true) const override;
    static float ResolveFrameBudget(float ExistingLimit,float Foreground,float Background,float Minimized,bool bFocused,bool bMinimized);
    UPROPERTY(Config, EditAnywhere, Category="Client Rendering") float ForegroundFrameBudget = 60.f;
    UPROPERTY(Config, EditAnywhere, Category="Client Rendering") float BackgroundFrameBudget = 60.f;
    UPROPERTY(Config, EditAnywhere, Category="Client Rendering") float MinimizedFrameBudget = 10.f;
    UPROPERTY(Config, EditAnywhere, Category="Client Rendering") float BackgroundResolutionPercent = 85.f;
private:
    bool IsGameMinimized() const;
    void RestoreResolution();
    int32 LastWindowState = INDEX_NONE;
    bool bScaledBackground = false;
    float SavedResolution = 100.f;
    float AppliedResolution = 100.f;
    uint32 ResolutionPriority = 0;
};
