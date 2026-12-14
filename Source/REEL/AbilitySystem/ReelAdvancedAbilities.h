#pragma once
#include "AbilitySystem/ReelLightAttackAbility.h"
#include "GameplayEffectTypes.h"
#include "ReelAdvancedAbilities.generated.h"
UCLASS() class REEL_API UReelHeavyAttackAbility : public UReelAttackAbility { GENERATED_BODY() public: UReelHeavyAttackAbility(); };
UCLASS() class REEL_API UReelCleaveAbility : public UReelAttackAbility { GENERATED_BODY() public: UReelCleaveAbility(); };
UCLASS() class REEL_API UReelWeaponSpecialAbility : public UReelAttackAbility { GENERATED_BODY() public: UReelWeaponSpecialAbility(); };
UCLASS() class REEL_API UReelTrainingAttackAbility : public UReelLightAttackAbility { GENERATED_BODY() public: UReelTrainingAttackAbility(); };
UCLASS() class REEL_API UReelDodgeAbility : public UReelGameplayAbility
{
    GENERATED_BODY()
public:
    UReelDodgeAbility();
    virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        const FGameplayTagContainer* Source=nullptr, const FGameplayTagContainer* Target=nullptr, FGameplayTagContainer* Relevant=nullptr) const override;
    virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info, const FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event) override;
    virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info, const FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled) override;
private:
    UFUNCTION() void Finished();
    FActiveGameplayEffectHandle InvulnerableHandle;
};
UCLASS() class REEL_API UReelBlockAbility : public UReelGameplayAbility
{
    GENERATED_BODY()
public:
    UReelBlockAbility();
    virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info, const FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event) override;
    virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info, const FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled) override;
private:
    UFUNCTION() void Released(float HeldSeconds);
    FActiveGameplayEffectHandle BlockHandle, ParryHandle;
};
UCLASS() class REEL_API UReelRageAbility : public UReelGameplayAbility
{
    GENERATED_BODY()
public:
    UReelRageAbility();
    virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info, const FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event) override;
};
