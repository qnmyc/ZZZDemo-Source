#pragma once
#include "AbilitySystem/ReelGameplayAbility.h"
#include "ReelLightAttackAbility.generated.h"
class UAnimMontage;
class UAbilityTask_PlayMontageAndWait;
UENUM() enum class EReelAttackKind : uint8 { Light, Heavy, WeaponSpecial };
UCLASS(Abstract)
class REEL_API UReelAttackAbility : public UReelGameplayAbility
{
    GENERATED_BODY()
public:
    UReelAttackAbility();
    virtual bool CanActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        const FGameplayTagContainer* Source=nullptr, const FGameplayTagContainer* Target=nullptr, FGameplayTagContainer* Relevant=nullptr) const override;
    virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        const FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event) override;
    virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        const FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled) override;
    void ComboWindowChanged(bool bOpen);
    int32 GetComboIndex() const { return ComboIndex; }
protected:
    EReelAttackKind Kind = EReelAttackKind::Light;
private:
    void PlayStep();
    void ListenForInput();
    bool TryAdvanceCombo();
    UFUNCTION() void ComboPressed(float Waited);
    UFUNCTION() void MontageCompleted();
    UFUNCTION() void MontageInterrupted();
    UFUNCTION() void MeleeHit(FGameplayEventData Event);
    FGameplayEffectSpecHandle DamageSpec;
    UPROPERTY(Transient) TObjectPtr<UAnimMontage> ActiveMontage;
    UPROPERTY(Transient) TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;
    int32 ComboIndex = 0;
    bool bBuffered = false, bWindowOpen = false;
    float InputTime = -100.f;
};
UCLASS() class REEL_API UReelLightAttackAbility : public UReelAttackAbility
{
    GENERATED_BODY()
public: UReelLightAttackAbility();
};
