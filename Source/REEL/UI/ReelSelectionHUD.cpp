#include "UI/ReelSelectionHUD.h"
#include "UI/ReelOverlayController.h"
#include "UI/ReelOverlayWidget.h"
#include "UI/ReelVitalsViewModel.h"
#include "Player/ReelPlayerState.h"
#include "Character/ReelEnemyCharacter.h"
#include "Combat/ReelCombatComponent.h"
#include "Combat/ReelTargetingComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/Canvas.h"
#include "EngineUtils.h"

AReelSelectionHUD::AReelSelectionHUD()
{
    OverlayWidgetClass = UReelOverlayWidget::StaticClass();
}
void AReelSelectionHUD::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    // Startup retry only; all displayed values subsequently arrive through delegates.
    if (!OverlayWidget && PlayerOwner && PlayerOwner->IsLocalController() &&
        PlayerOwner->GetPlayerState<AReelPlayerState>())
    {
        if (!OverlayController) OverlayController = NewObject<UReelOverlayController>(this);
        OverlayController->AbilityInfo = AbilityInfo;
        if (OverlayController->Initialize(PlayerOwner))
        {
            OverlayWidget = CreateWidget<UReelOverlayWidget>(PlayerOwner, OverlayWidgetClass);
            if (OverlayWidget)
            {
                OverlayWidget->SetWidgetController(OverlayController);
                OverlayWidget->AddToPlayerScreen();
                OverlayController->BroadcastInitialValues();
            }
        }
    }
}
void AReelSelectionHUD::TogglePanel(FName Panel)
{
    if (OverlayWidget) OverlayWidget->TogglePanel(Panel);
}
void AReelSelectionHUD::DrawHUD()
{
    Super::DrawHUD();
    if (!PlayerOwner || !Canvas) return;
    // Projection must follow moving actors each frame. Values use their existing
    // attribute subscriptions; player UI is exclusively rendered by UMG.
    if (GetWorld()->GetTimeSeconds() >= RefreshTargetsAt)
    {
        Targets.Reset();
        for (TActorIterator<AReelEnemyCharacter> It(GetWorld()); It; ++It) Targets.Add(*It);
        RefreshTargetsAt = GetWorld()->GetTimeSeconds() + .5f;
    }
    for (const auto& Target : Targets)
    {
        if (!Target.IsValid()) continue;
        const auto* Vitals = Target->GetVitals();
        if (!Vitals || Vitals->MaxHealth <= 0.f || Vitals->Health <= 0.f) continue;
        FVector2D Screen;
        if (!PlayerOwner->ProjectWorldLocationToScreen(Target->GetActorLocation() + FVector(0,0,125),Screen)) continue;
        if (Screen.X < 0 || Screen.Y < 0 || Screen.X > Canvas->SizeX || Screen.Y > Canvas->SizeY) continue;
        const float Left = Screen.X - 55.f;
        DrawRect(FLinearColor(.03f,.03f,.04f),Left,Screen.Y,110.f,7.f);
        DrawRect(FLinearColor(.8f,.2f,.12f),Left,Screen.Y,110.f * FMath::Clamp(Vitals->Health / Vitals->MaxHealth,0.f,1.f),7.f);
        if (FPlatformTime::Seconds() - Vitals->LastDamageTime < .8)
            DrawText(FString::Printf(TEXT("-%.0f"),Vitals->LastDamage),FLinearColor(1.f,.75f,.2f),Screen.X,Screen.Y-30.f,nullptr,1.3f);
        if (const auto* Combat = Target->FindComponentByClass<UReelCombatComponent>())
            if (FPlatformTime::Seconds() - Combat->GetFeedbackTime() < .75)
            {
                const auto Outcome = Combat->GetLastOutcome();
                const TCHAR* Label = Outcome == EReelCombatOutcome::Parried ? TEXT("PARRY") :
                    Outcome == EReelCombatOutcome::Blocked ? TEXT("BLOCK") : Outcome == EReelCombatOutcome::Evaded ? TEXT("EVADE") : TEXT("");
                DrawText(Label,FLinearColor::Yellow,Left,Screen.Y-48.f);
            }
    }
    const APawn* Pawn = PlayerOwner->GetPawn();
    if (const auto* Targeting = Pawn ? Pawn->FindComponentByClass<UReelTargetingComponent>() : nullptr)
        if (auto* Target = Targeting->GetTarget())
        {
            FVector2D Point;
            if (PlayerOwner->ProjectWorldLocationToScreen(Target->GetActorLocation()+FVector(0,0,75),Point))
            {
                DrawLine(Point.X-10,Point.Y,Point.X+10,Point.Y,FLinearColor::Yellow,2.f);
                DrawLine(Point.X,Point.Y-10,Point.X,Point.Y+10,FLinearColor::Yellow,2.f);
            }
        }
}
void AReelSelectionHUD::EndPlay(const EEndPlayReason::Type Reason)
{
    if (OverlayWidget) OverlayWidget->RemoveFromParent();
    if (OverlayController) OverlayController->Shutdown();
    Super::EndPlay(Reason);
}
