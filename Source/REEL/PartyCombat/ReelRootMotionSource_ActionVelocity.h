// Copyright Epic Games, Inc. All Rights Reserved.
// Facing-relative skill travel sampled on the source animation clock.
#pragma once
#include "GameFramework/RootMotionSource.h"
#include "ReelRootMotionSource_ActionVelocity.generated.h"

USTRUCT()
struct REEL_API FReelRootMotionSource_ActionVelocity : public FRootMotionSource_ConstantForce
{
    GENERATED_BODY()

    UPROPERTY() TObjectPtr<UCurveFloat> VerticalSpeed;
    UPROPERTY() float SourceStartTime = 0.f;
    UPROPERTY() float SourceDuration = 0.f;
    virtual FRootMotionSource* Clone() const override;
    virtual bool Matches(const FRootMotionSource* Other) const override;
    virtual void PrepareRootMotion(float SimulationTime, float MovementTickTime,
        const ACharacter& Character, const UCharacterMovementComponent& MoveComponent) override;
    virtual bool NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess) override;
    virtual UScriptStruct* GetScriptStruct() const override;
    virtual void AddReferencedObjects(FReferenceCollector& Collector) override;
};

template<> struct TStructOpsTypeTraits<FReelRootMotionSource_ActionVelocity>
    : public TStructOpsTypeTraitsBase2<FReelRootMotionSource_ActionVelocity>
{
    enum { WithNetSerializer = true, WithCopy = true };
};
