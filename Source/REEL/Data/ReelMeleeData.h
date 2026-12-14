#pragma once
#include "Engine/DataAsset.h"
#include "ReelMeleeData.generated.h"
class UAnimSequence;
USTRUCT(BlueprintType)
struct FReelAttackStep
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimSequence> Animation;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float DamageScale = 1.f;
};
UCLASS(BlueprintType)
class REEL_API UReelMeleeData : public UPrimaryDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelAttackStep> LightCombo;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FReelAttackStep HeavyAttack;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FReelAttackStep WeaponSpecial;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimSequence> DodgeAnimation;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimSequence> AttackAnimation;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimSequence> HitReactionAnimation;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimSequence> DeathAnimation;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float BaseDamage = 10.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="1")) float TraceRadius = 40.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float TraceReach = 65.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName TraceSocket = TEXT("hand_r");
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName MontageSlot = TEXT("DefaultSlot");
};
