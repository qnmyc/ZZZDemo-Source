#pragma once
#include "Components/Button.h"
#include "GameplayTagContainer.h"
#include "ReelActionButton.generated.h"
class AReelGASPlayerController;
UENUM() enum class EReelUIAction : uint8 { Health, Attack, Defense, Skill, Save, Load, Travel, Host, Find, Join, Leave, Reconnect, Setting };

/** Carries only a request; all purchases and world changes are validated by the server. */
UCLASS()
class REEL_API UReelActionButton : public UButton
{
    GENERATED_BODY()
public:
    UReelActionButton();
    void Configure(AReelGASPlayerController* Player, EReelUIAction InAction, FGameplayTag InTag = FGameplayTag(), int32 InSlot = 0);
private:
    UFUNCTION() void HandleClick();
    TWeakObjectPtr<AReelGASPlayerController> Controller;
    EReelUIAction Action = EReelUIAction::Health;
    FGameplayTag Tag;
    int32 Slot = 0;
};
