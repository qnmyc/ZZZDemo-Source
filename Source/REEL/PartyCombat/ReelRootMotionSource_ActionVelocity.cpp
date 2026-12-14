// Copyright Epic Games, Inc. All Rights Reserved.
#include "PartyCombat/ReelRootMotionSource_ActionVelocity.h"
#include "Curves/CurveFloat.h"

FRootMotionSource* FReelRootMotionSource_ActionVelocity::Clone() const
{
    return new FReelRootMotionSource_ActionVelocity(*this);
}

bool FReelRootMotionSource_ActionVelocity::Matches(const FRootMotionSource* Other) const
{
    if (!Other || Other->GetScriptStruct() != StaticStruct() || !FRootMotionSource_ConstantForce::Matches(Other)) return false;
    const auto* Source = static_cast<const FReelRootMotionSource_ActionVelocity*>(Other);
    return VerticalSpeed == Source->VerticalSpeed && SourceStartTime == Source->SourceStartTime && SourceDuration == Source->SourceDuration;
}

void FReelRootMotionSource_ActionVelocity::PrepareRootMotion(float SimulationTime, float MovementTickTime,
    const ACharacter& Character, const UCharacterMovementComponent& MoveComponent)
{
    RootMotionParams.Clear();
    const float SourceSeconds = SourceStartTime + GetTime() * Force.X / 100.f;
    const float Fraction = SourceDuration > 0.f ? FMath::Clamp(SourceSeconds / SourceDuration, 0.f, 1.f) : 0.f;
    const float Horizontal = StrengthOverTime ? StrengthOverTime->GetFloatValue(Fraction) : 0.f;
    const float Vertical = VerticalSpeed ? VerticalSpeed->GetFloatValue(SourceSeconds) : 0.f;
    // One override source owns both axes. Two override sources would discard the lower-priority one.
    const float Catchup = MovementTickTime > UE_SMALL_NUMBER ? SimulationTime / MovementTickTime : 1.f;
    RootMotionParams.Set(FTransform(FVector(Horizontal, 0.f, Vertical) * Force.X * Catchup));
    SetTime(GetTime() + SimulationTime);
}

bool FReelRootMotionSource_ActionVelocity::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
    if (!FRootMotionSource_ConstantForce::NetSerialize(Ar, Map, bOutSuccess)) return false;
    Ar << VerticalSpeed;
    Ar << SourceStartTime;
    Ar << SourceDuration;
    bOutSuccess = !Ar.IsError();
    return true;
}

UScriptStruct* FReelRootMotionSource_ActionVelocity::GetScriptStruct() const
{
    return StaticStruct();
}

void FReelRootMotionSource_ActionVelocity::AddReferencedObjects(FReferenceCollector& Collector)
{
    Collector.AddReferencedObject(VerticalSpeed);
    FRootMotionSource_ConstantForce::AddReferencedObjects(Collector);
}
