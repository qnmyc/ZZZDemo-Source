// Copyright Epic Games, Inc. All Rights Reserved.
#include "PartyCombat/ReelAbilityTask_AttackTravel.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "PartyCombat/ReelRootMotionSource_ActionVelocity.h"
#include "Net/UnrealNetwork.h"

UReelAbilityTask_AttackTravel* UReelAbilityTask_AttackTravel::Start(UGameplayAbility* Owner, UCurveFloat* Speed,
    float Seconds, float PlayRate, UCurveFloat* VerticalSpeed, float SourceStartTime)
{
    auto* Task = NewAbilityTask<UReelAbilityTask_AttackTravel>(Owner,TEXT("AttackTravel"));
    Task->ForceName = TEXT("AttackTravel");
    Task->WorldDirection = FVector::ForwardVector;
    Task->Strength = 100.f * PlayRate; // Source curves use metres/sec; UE movement uses centimetres/sec.
    Task->Duration = Seconds;
    Task->bIsAdditive = false;
    Task->StrengthOverTime = Speed;
    Task->VerticalTravelSpeed = VerticalSpeed;
    Task->SourceStartTime = SourceStartTime;
    Task->SourceDuration = SourceStartTime + Seconds * PlayRate;
    Task->FinishVelocityMode = VerticalSpeed ? ERootMotionFinishVelocityMode::MaintainLastRootMotionVelocity : ERootMotionFinishVelocityMode::ClampVelocity;
    Task->FinishClampVelocity = 0.f;
    Task->bEnableGravity = VerticalSpeed == nullptr;
    Task->SharedInitAndApply();
    return Task;
}
void UReelAbilityTask_AttackTravel::SharedInitAndApply()
{
    Super::SharedInitAndApply();
    if (MovementComponent.IsValid())
    {
        if (auto Source = MovementComponent->GetRootMotionSourceByID(RootMotionSourceID))
        {
            Source->bInLocalSpace = true;
            if (StrengthOverTime || VerticalTravelSpeed)
            {
                auto VelocitySource = MakeShared<FReelRootMotionSource_ActionVelocity>();
                static_cast<FRootMotionSource_ConstantForce&>(*VelocitySource) =
                    *static_cast<FRootMotionSource_ConstantForce*>(Source.Get());
                VelocitySource->VerticalSpeed = VerticalTravelSpeed;
                VelocitySource->SourceStartTime = SourceStartTime;
                VelocitySource->SourceDuration = SourceDuration;
                MovementComponent->RemoveRootMotionSourceByID(RootMotionSourceID);
                RootMotionSourceID = MovementComponent->ApplyRootMotionSource(VelocitySource);
            }
        }
    }
}

void UReelAbilityTask_AttackTravel::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UReelAbilityTask_AttackTravel, VerticalTravelSpeed);
    DOREPLIFETIME(UReelAbilityTask_AttackTravel, SourceStartTime);
    DOREPLIFETIME(UReelAbilityTask_AttackTravel, SourceDuration);
}
