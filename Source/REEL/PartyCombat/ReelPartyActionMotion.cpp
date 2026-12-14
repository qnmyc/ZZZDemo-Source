#include "PartyCombat/ReelPartyActionMotion.h"
#include "PartyCombat/ReelPartyActionAbility.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "PartyCombat/ReelAbilityTask_AttackTravel.h"
#include "Animation/AnimMontage.h"

void FReelPartyActionMotion::BeginPhase(AReelPartyCharacter* Pawn, const UReelCombatActionData* Action, const FReelPartyActionStep& Step)
{
    StopTravel();
}

void FReelPartyActionMotion::StartTravel(UGameplayAbility* Ability, AReelPartyCharacter* Pawn,
    const UReelCombatActionData* Action, const FReelPartyActionStep& Step, UAnimMontage* ActiveMontage)
{
    // CharacterMovement applies authored lift at the positive root-motion source key.
    const bool bAir = Pawn->GetCharacterMovement()->IsFalling();
    FVector Direction = Pawn->GetActorForwardVector();
    if (Action->Kind == EReelPartyAction::Dodge)
    {
        Direction = FRotator(0.f,DodgeYaw,0.f).Vector();
        const FVector RunDirection = Pawn->GetVelocity().GetSafeNormal2D();
        bSprintAfterDodge = bMovingDodge && (FVector::DotProduct(Direction, Pawn->GetActorForwardVector()) >= .7f ||
            (!RunDirection.IsNearlyZero() && FVector::DotProduct(Direction, RunDirection) >= .7f));
        if (auto* ActionAbility=Cast<UReelPartyActionAbility>(Ability))
            ActionAbility->FaceDirection(Direction.Rotation().Yaw,0.f,0.f,TEXT("闪避方向"));
    }
    UCurveFloat* VerticalSpeed = (bAir || Step.bLaunchFromGround) ? Step.VerticalTravelSpeed.Get() : nullptr;
    UCurveFloat* HorizontalSpeed = Step.AttackTravelSpeed.Get();
    if ((HorizontalSpeed || VerticalSpeed) && ActiveMontage)
    {
        const float Rate = FMath::Max(.1f, Step.PlayRate);
        auto* Task = UReelAbilityTask_AttackTravel::Start(Ability, HorizontalSpeed,
            FMath::Max(.01f, ActiveMontage->GetPlayLength() - Step.MontageStartTime) / Rate,
            Rate, VerticalSpeed, Step.MontageStartTime);
        TravelTask = Task;
        bUsesVerticalTravel = VerticalSpeed != nullptr;
        Task->ReadyForActivation();
        return;
    }
    if (FMath::IsNearlyZero(Step.TravelDistance)) return;
    auto* Task = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(Ability, TEXT("PartyTravel"), Direction,
        Step.TravelDistance / FMath::Max(.01f, Step.TravelDuration), Step.TravelDuration, false, nullptr,
        ERootMotionFinishVelocityMode::ClampVelocity, FVector::ZeroVector, 0.f, true);
    TravelTask = Task;
    Task->ReadyForActivation();
}

void FReelPartyActionMotion::StopTravel()
{
    if (auto* Task = TravelTask.Get()) Task->EndTask();
    TravelTask.Reset();
    bUsesVerticalTravel = false;
}
void FReelPartyActionMotion::StartParryRecoil(UGameplayAbility* Ability, AReelPartyCharacter* Pawn,
    const UReelCombatActionData* Action)
{
    StopTravel();
    // This phase owns the source. CharacterMovement sweeps the capsule; there
    // is no teleport, additive impulse, or residual velocity after cancellation.
    auto* Task = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(Ability,
        TEXT("ParryRecoil"), -Pawn->GetActorForwardVector().GetSafeNormal2D(),
        Action->ParryRecoilDistance / FMath::Max(.01f, Action->ParryRecoilSeconds),
        Action->ParryRecoilSeconds, false, Action->ParryRecoilFalloff,
        ERootMotionFinishVelocityMode::ClampVelocity, FVector::ZeroVector, 0.f, true);
    TravelTask = Task;
    Task->ReadyForActivation();
}

void FReelPartyActionMotion::StopVerticalTravel(AReelPartyCharacter* Pawn)
{
    if (bUsesVerticalTravel) StopTravel();
}

void FReelPartyActionMotion::Finish(AReelPartyCharacter* Pawn)
{
    StopTravel();
    StopVerticalTravel(Pawn);
    bSprintAfterDodge = false;
}

