// Copyright Epic Games, Inc. All Rights Reserved.
// Adapts ApplyRootMotionConstantForce's lifecycle to facing-relative authored attack travel.
#pragma once
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "ReelAbilityTask_AttackTravel.generated.h"

UCLASS()
class REEL_API UReelAbilityTask_AttackTravel : public UAbilityTask_ApplyRootMotionConstantForce
{
    GENERATED_BODY()
public:
    static UReelAbilityTask_AttackTravel* Start(UGameplayAbility* Owner, UCurveFloat* Speed, float Seconds,
        float PlayRate, UCurveFloat* VerticalSpeed = nullptr, float SourceStartTime = 0.f);
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void SharedInitAndApply() override;
    UPROPERTY(Replicated) TObjectPtr<UCurveFloat> VerticalTravelSpeed;
    UPROPERTY(Replicated) float SourceStartTime = 0.f;
    UPROPERTY(Replicated) float SourceDuration = 0.f;
};
