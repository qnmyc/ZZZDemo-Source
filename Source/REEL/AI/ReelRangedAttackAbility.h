#pragma once

#include "AbilitySystem/ReelGameplayAbility.h"
#include "ReelRangedAttackAbility.generated.h"

UCLASS()
class REEL_API UReelRangedAttackAbility : public UReelGameplayAbility
{
    GENERATED_BODY()
public:
    UReelRangedAttackAbility();
    virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event) override;
    virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled) override;
private:
    UFUNCTION() void Fire();
    UFUNCTION() void Finished();
};
