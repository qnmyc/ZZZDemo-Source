#pragma once
#include "Abilities/GameplayAbility.h"
#include "ReelGameplayAbility.generated.h"

UENUM(BlueprintType)
enum class EReelInputPolicy : uint8 { OnPressed, WhileHeld };

UENUM(BlueprintType)
enum class EReelAbilityActivationGroup : uint8 { Independent, ExclusiveReplaceable, ExclusiveBlocking };

UCLASS(Abstract, Blueprintable)
class REEL_API UReelGameplayAbility : public UGameplayAbility
{
    GENERATED_BODY()
public:
    UReelGameplayAbility();
    virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        const FGameplayTagContainer* Source = nullptr, const FGameplayTagContainer* Target = nullptr, FGameplayTagContainer* Relevant = nullptr) const override;
    virtual FGameplayEffectContextHandle MakeEffectContext(const FGameplayAbilitySpecHandle Handle,
        const FGameplayAbilityActorInfo* ActorInfo) const override;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="REEL|Input")
    EReelInputPolicy InputPolicy = EReelInputPolicy::OnPressed;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="REEL|Activation")
    EReelAbilityActivationGroup ActivationGroup = EReelAbilityActivationGroup::Independent;
};
