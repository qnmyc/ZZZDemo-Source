// Copyright Epic Games, Inc. All Rights Reserved.
// Equipment source lookup and target-data flow adapted from Lyra ranged weapon abilities.
#pragma once

#include "AbilitySystem/ReelGameplayAbility.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "ReelGunAbilities.generated.h"

class UReelEquipmentInstance;

UCLASS(Abstract)
class REEL_API UReelGunAbility : public UReelGameplayAbility
{
    GENERATED_BODY()
public:
    UReelGunAbility();
    static UReelEquipmentInstance* FindEquipment(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info);
    virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        const FGameplayTagContainer* Source = nullptr, const FGameplayTagContainer* Target = nullptr,
        FGameplayTagContainer* Relevant = nullptr) const override;
protected:
    UReelEquipmentInstance* GetEquipment() const;
};

UCLASS()
class REEL_API UReelGunFireAbility : public UReelGunAbility
{
    GENERATED_BODY()
public:
    UReelGunFireAbility();
    virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        const FGameplayTagContainer* Source = nullptr, const FGameplayTagContainer* Target = nullptr,
        FGameplayTagContainer* Relevant = nullptr) const override;
    virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event) override;
    virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled) override;
private:
    void TargetDataReady(const FGameplayAbilityTargetDataHandle& Data, FGameplayTag ApplicationTag);
    UFUNCTION() void Finished();
    UFUNCTION() void TargetDataTimeout();
    FDelegateHandle TargetDataDelegate;
    bool bDataProcessed = false;
};

UCLASS()
class REEL_API UReelGunReloadAbility : public UReelGunAbility
{
    GENERATED_BODY()
public:
    UReelGunReloadAbility();
    virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        const FGameplayTagContainer* Source = nullptr, const FGameplayTagContainer* Target = nullptr,
        FGameplayTagContainer* Relevant = nullptr) const override;
    virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event) override;
    virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled) override;
private:
    UFUNCTION() void Finished();
};

UCLASS()
class REEL_API UReelGunAimAbility : public UReelGunAbility
{
    GENERATED_BODY()
public:
    UReelGunAimAbility();
    virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event) override;
    virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled) override;
private:
    UFUNCTION() void Released(float HeldTime);
    float PreviousFOV = 90.f;
};
