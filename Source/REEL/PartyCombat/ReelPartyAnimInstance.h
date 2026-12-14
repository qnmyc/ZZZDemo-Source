#pragma once
#include "Animation/AnimInstance.h"
#include "GameplayEffectTypes.h"
#include "ReelPartyAnimInstance.generated.h"

/** UE exposes Unregister as protected; the Pawn lifecycle needs explicit unbinding. */
USTRUCT()
struct FReelAnimTagPropertyMap : public FGameplayTagBlueprintPropertyMap
{
    GENERATED_BODY()
    void ClearBindings() { Unregister(); }
};

/** AnimBP owns poses and blending; this instance supplies movement observations only. */
UCLASS(Blueprintable)
class REEL_API UReelPartyAnimInstance : public UAnimInstance
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintPure, Category="Movement|Source", meta=(BlueprintThreadSafe))
    bool IsGroundPose(int32 Pose) const { return GroundPoseIndex / 2 == Pose; }
    UFUNCTION(BlueprintPure, Category="Movement|Source", meta=(BlueprintThreadSafe))
    bool IsGroundPoseAlternate() const { return (GroundPoseIndex & 1) != 0; }
    UFUNCTION(BlueprintPure, Category="Movement|Source", meta=(BlueprintThreadSafe))
    bool IsCombatScene() const { return !bInCity; }
    void InitializeWithAbilitySystem(UAbilitySystemComponent* ASC);
    virtual void NativeInitializeAnimation() override;
    virtual void NativeUninitializeAnimation() override;
    UPROPERTY(EditDefaultsOnly, Category="GameplayTags") FReelAnimTagPropertyMap GameplayTagPropertyMap;
    UPROPERTY(BlueprintReadOnly, Category="Movement") FVector LocalVelocity = FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly, Category="Movement") FVector LocalAcceleration = FVector::ZeroVector;
    UPROPERTY(BlueprintReadOnly, Category="Movement") bool bHasAcceleration = false;
    UPROPERTY(BlueprintReadOnly, Category="Movement") bool bWantsMove = false;
    UPROPERTY(BlueprintReadOnly, Category="Movement") bool bWantsStop = true;
    UPROPERTY(BlueprintReadOnly, Category="Movement") bool bWantsWalk = false;
    UPROPERTY(BlueprintReadOnly, Category="Movement") bool bWantsRun = false;
    UPROPERTY(BlueprintReadOnly, Category="Movement") bool bInCity = false;
    UPROPERTY(BlueprintReadOnly, Category="Movement") bool bWantsCityRun = false;
    UPROPERTY(BlueprintReadOnly, Category="Movement") bool bWantsCombatMove = false;
    UPROPERTY(BlueprintReadOnly, Category="Movement") bool bWantsSprint = false;
    UPROPERTY(BlueprintReadOnly, Category="Movement") float GroundDistance = 0.f;
    UPROPERTY(BlueprintReadOnly, Category="Movement") float LocomotionPlayRate = 1.f;
    UPROPERTY(BlueprintReadOnly, Category="Movement") float WalkPlayRate = 1.f;
    UPROPERTY(BlueprintReadOnly, Category="Movement") float RunPlayRate = 1.f;
    UPROPERTY(BlueprintReadOnly, Category="Movement") float CityRunPlayRate = 1.f;
    UPROPERTY(BlueprintReadOnly, Category="Movement") float SprintPlayRate = 1.f;
    UPROPERTY(BlueprintReadOnly, Category="Movement|Source") int32 GroundPoseIndex = 0;
    UPROPERTY(BlueprintReadOnly, Category="Movement|Source") float GroundPoseStartOffset = 0.f;
    UPROPERTY(BlueprintReadOnly, Category="Movement|Source") float GroundPoseBlendSeconds = .1f;
    UPROPERTY(BlueprintReadOnly, Category="Movement|Source") float GroundPoseRate = 1.f;
    UPROPERTY(EditDefaultsOnly, Category="Movement", meta=(ClampMin="1")) float AuthoredCityRunSpeed = 500.f;
    UPROPERTY(EditDefaultsOnly, Category="Movement", meta=(ClampMin="1")) float AuthoredSprintSpeed = 600.f;
    UPROPERTY(EditDefaultsOnly, Category="Movement", meta=(ClampMin="1")) float AuthoredRunSpeed = 500.f;
    UPROPERTY(EditDefaultsOnly, Category="Movement", meta=(ClampMin="1")) float AuthoredWalkSpeed = 180.f;
    UPROPERTY(BlueprintReadOnly, Category="Movement") bool bMoving = false;
    UPROPERTY(BlueprintReadOnly, Category="Movement") bool bSprinting = false;
    UPROPERTY(BlueprintReadOnly, Category="Movement") bool bCityWalking = false;
    UPROPERTY(BlueprintReadOnly, Category="Movement") bool bInAir = false;
    UPROPERTY(BlueprintReadOnly, Category="Movement") bool bRising = false;
    UPROPERTY(BlueprintReadOnly, Category="Movement") bool bLanding = false;
    UPROPERTY(EditDefaultsOnly, Category="Movement") TObjectPtr<class UAnimSequence> LandingAnimation;
    UPROPERTY(BlueprintReadOnly, Category="Movement") float GroundSpeed = 0.f;
    UPROPERTY(EditDefaultsOnly, Category="Movement") TObjectPtr<class UAnimMontage> SprintBrakeMontage;
    virtual void NativeUpdateAnimation(float DeltaSeconds) override;
private:
    TWeakObjectPtr<UAbilitySystemComponent> BoundASC;
    float LandingRemaining = 0.f;
    bool bHadMovementSample = false;
};
