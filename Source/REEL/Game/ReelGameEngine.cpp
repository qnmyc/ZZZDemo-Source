#include "Game/ReelGameEngine.h"
#include "Engine/GameViewportClient.h"
#include "HAL/IConsoleManager.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Widgets/SWindow.h"

void UReelGameEngine::Init(IEngineLoop* InEngineLoop)
{
    Super::Init(InEngineLoop);
    if (IsRunningDedicatedServer() || IsRunningCommandlet()) return;
    float CommandBudget=0.f;
    if (FParse::Value(FCommandLine::Get(),TEXT("ReelClientFPS="),CommandBudget))
        ForegroundFrameBudget=BackgroundFrameBudget=FMath::Clamp(CommandBudget,20.f,240.f);
    if (auto* Idle=IConsoleManager::Get().FindConsoleVariable(TEXT("t.IdleWhenNotForeground")))
        Idle->Set(0,ECVF_SetByCode);
}
bool UReelGameEngine::IsGameMinimized() const
{
    const auto Window=GameViewport ? GameViewport->GetWindow() : nullptr;
    return Window.IsValid() && Window->IsWindowMinimized();
}
float UReelGameEngine::ResolveFrameBudget(float Existing,float Foreground,float Background,float Minimized,bool bFocused,bool bMinimized)
{
    const float Budget=bMinimized ? Minimized : (bFocused ? Foreground : Background);
    if (Budget<=0.f) return Existing;
    return Existing>0.f ? FMath::Min(Existing,Budget) : Budget;
}
float UReelGameEngine::GetMaxTickRate(float DeltaTime,bool bAllowFrameRateSmoothing) const
{
    const float Existing=Super::GetMaxTickRate(DeltaTime,bAllowFrameRateSmoothing);
    if (IsRunningDedicatedServer() || IsRunningCommandlet()) return Existing;
    return ResolveFrameBudget(Existing,ForegroundFrameBudget,BackgroundFrameBudget,MinimizedFrameBudget,FApp::HasFocus(),IsGameMinimized());
}
void UReelGameEngine::RestoreResolution()
{
    if (!bScaledBackground) return;
    if (auto* Resolution=IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage"));
        Resolution && FMath::IsNearlyEqual(Resolution->GetFloat(),AppliedResolution))
        Resolution->Set(SavedResolution,EConsoleVariableFlags(ResolutionPriority));
    bScaledBackground=false;
}
void UReelGameEngine::Tick(float DeltaSeconds,bool bIdleMode)
{
    if (!IsRunningDedicatedServer() && !IsRunningCommandlet())
    {
        const int32 State=IsGameMinimized() ? 2 : (FApp::HasFocus() ? 0 : 1);
        if (State!=LastWindowState)
        {
            RestoreResolution();
            if (State==1 && BackgroundResolutionPercent<100.f)
                if (auto* Resolution=IConsoleManager::Get().FindConsoleVariable(TEXT("r.ScreenPercentage")))
                {
                    SavedResolution=Resolution->GetFloat();
                    ResolutionPriority=uint32(Resolution->GetFlags()) & uint32(ECVF_SetByMask);
                    AppliedResolution=(SavedResolution>0.f ? SavedResolution : 100.f)*FMath::Clamp(BackgroundResolutionPercent,.0f,100.f)/100.f;
                    AppliedResolution=FMath::Max(25.f,AppliedResolution);
                    Resolution->Set(AppliedResolution,EConsoleVariableFlags(ResolutionPriority));
                    bScaledBackground=true;
                }
            UE_LOG(LogTemp,Display,TEXT("Client rendering budget: window=%s limit=%.0f foreground=%.0f background=%.0f backgroundResolution=%.0f%%"),
                State==0 ? TEXT("foreground") : State==1 ? TEXT("visible-background") : TEXT("minimized"),
                GetMaxTickRate(DeltaSeconds),ForegroundFrameBudget,BackgroundFrameBudget,BackgroundResolutionPercent);
            LastWindowState=State;
        }
    }
    Super::Tick(DeltaSeconds,bIdleMode);
}
void UReelGameEngine::PreExit()
{
    RestoreResolution();
    Super::PreExit();
}
