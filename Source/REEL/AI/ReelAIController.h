#pragma once

#include "AIController.h"
#include "GameplayTagContainer.h"
#include "Perception/AIPerceptionTypes.h"
#include "ReelAIController.generated.h"

class UAISenseConfig_Sight;
class UReelEnemyAIData;
class UAbilitySystemComponent;

/** Warrior perception + Aura Blackboard/BT startup, with explicit server GAS state gates. */
UCLASS()
class REEL_API AReelAIController : public AAIController
{
    GENERATED_BODY()
public:
    AReelAIController();
    virtual void OnPossess(APawn* InPawn) override;
    virtual void OnUnPossess() override;
    void RefreshCombatState();
    AActor* GetCombatTarget() const;
    const UReelEnemyAIData* GetAIData() const { return AIData; }

private:
    UFUNCTION() void PerceptionUpdated(AActor* Actor, FAIStimulus Stimulus);
    void StateChanged(FGameplayTag Tag, int32 Count);
    UPROPERTY() TObjectPtr<UAISenseConfig_Sight> SightConfig;
    UPROPERTY() TObjectPtr<UReelEnemyAIData> AIData;
    TWeakObjectPtr<UAbilitySystemComponent> BoundASC;
    FDelegateHandle DeadHandle;
    FDelegateHandle StunHandle;
};
