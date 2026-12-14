#pragma once
#include "GameFramework/HUD.h"
#include "ReelSelectionHUD.generated.h"

class UReelOverlayController;
class UReelOverlayWidget;
class UReelAbilityInfo;
class AReelEnemyCharacter;

UCLASS()
class REEL_API AReelSelectionHUD : public AHUD
{
    GENERATED_BODY()
public:
    AReelSelectionHUD();
    virtual void Tick(float DeltaSeconds) override;
    virtual void DrawHUD() override;
    void TogglePanel(FName Panel);
    UReelOverlayController* GetOverlayController() const { return OverlayController; }
    UReelOverlayWidget* GetOverlayWidget() const { return OverlayWidget; }
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    UPROPERTY(EditDefaultsOnly, Category="UI") TSubclassOf<UReelOverlayWidget> OverlayWidgetClass;
    UPROPERTY(EditDefaultsOnly, Category="UI") TObjectPtr<UReelAbilityInfo> AbilityInfo;
private:
    UPROPERTY(Transient) TObjectPtr<UReelOverlayController> OverlayController;
    UPROPERTY(Transient) TObjectPtr<UReelOverlayWidget> OverlayWidget;
    TArray<TWeakObjectPtr<AReelEnemyCharacter>> Targets;
    float RefreshTargetsAt = -1.f;
};
