#pragma once
#include "AbilitySystemComponent.h"
#include "AbilitySystem/ReelGameplayAbility.h"
#include "ReelAbilitySystemComponent.generated.h"
class UReelAbilityTagRelationshipMapping;

UCLASS()
class REEL_API UReelAbilitySystemComponent : public UAbilitySystemComponent
{
    GENERATED_BODY()
public:
    FSimpleMulticastDelegate OnAbilityListChanged;
    virtual FGameplayEffectContextHandle MakeEffectContext() const override;
    bool IsActivationGroupBlocked(EReelAbilityActivationGroup Group) const;
    void SetTagRelationshipMapping(UReelAbilityTagRelationshipMapping* Mapping);
    void GetAdditionalActivationRequirements(const FGameplayTagContainer& Tags, FGameplayTagContainer& Required, FGameplayTagContainer& Blocked) const;
    virtual void ApplyAbilityBlockAndCancelTags(const FGameplayTagContainer& Tags, UGameplayAbility* RequestingAbility,
        bool bEnableBlockTags, const FGameplayTagContainer& BlockTags, bool bExecuteCancelTags, const FGameplayTagContainer& CancelTags) override;
    virtual float PlayMontage(UGameplayAbility* Ability, FGameplayAbilityActivationInfo Activation,
        UAnimMontage* Montage, float Rate, FName Section = NAME_None, float StartTime = 0.f) override;
    void InputTagPressed(FGameplayTag Tag);
    void InputTagReleased(FGameplayTag Tag);
    void ProcessAbilityInput(bool bPaused);
    void ClearInput();
protected:
    virtual void NotifyAbilityActivated(FGameplayAbilitySpecHandle Handle, UGameplayAbility* Ability) override;
    virtual void NotifyAbilityEnded(FGameplayAbilitySpecHandle Handle, UGameplayAbility* Ability, bool bWasCancelled) override;
    virtual void OnGiveAbility(FGameplayAbilitySpec& Spec) override;
    virtual void OnRemoveAbility(FGameplayAbilitySpec& Spec) override;
    virtual void OnRep_ActivateAbilities() override;
    virtual void AbilitySpecInputPressed(FGameplayAbilitySpec& Spec) override;
    virtual void AbilitySpecInputReleased(FGameplayAbilitySpec& Spec) override;
private:
    UPROPERTY() TObjectPtr<UReelAbilityTagRelationshipMapping> TagRelationshipMapping;
    int32 ActivationGroupCounts[3] = {0, 0, 0};
    TArray<FGameplayAbilitySpecHandle> Pressed;
    TArray<FGameplayAbilitySpecHandle> Released;
    TArray<FGameplayAbilitySpecHandle> Held;
};
