#include "PartyCombat/ReelPartyActionAbility.h"
#include "PartyCombat/ReelPartyPlayerState.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyComponent.h"
#include "PartyCombat/ReelAssistGeometry.h"
#include "PartyCombat/ReelDazeComponent.h"
#include "PartyCombat/ReelPartyTags.h"
#include "PartyCombat/ReelCombatEffectContext.h"
#include "AI/ReelRWBYAttackAbility.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Combat/ReelCombatComponent.h"
#include "Data/ReelMeleeData.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionMoveToActorForce.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"
#include "Engine/World.h"

bool UReelPartyActionAbility::CanReachParryTarget() const
{
    const auto* Pawn = Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo());
    const auto* Combat = Pawn ? Pawn->FindComponentByClass<UReelCombatComponent>() : nullptr;
    const auto* Data = Combat ? Combat->GetCombatData() : nullptr;
    const auto* Target = ParryTarget.Get();
    if (!Pawn || !Target || !Data || !GetWorld()) return false;
    // Arrival is a gameplay distance test, before Counter starts. The current
    // WarpToTarget/DodgeLand hand pose can point behind the character, so using
    // its socket makes the same valid endpoint fail for different entry frames.
    // Keep the authored reach/radius and require a real enemy collision hit.
    const FVector Start = Pawn->GetActorLocation();
    const FVector Direction = (Target->GetActorLocation() - Start).GetSafeNormal2D();
    TArray<FHitResult> Hits;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ReelParryReach), false, Pawn);
    if (const auto* Party = Member.IsValid() ? Member->GetParty() : nullptr)
    {
        for (const auto& Other : Party->Members)
        {
            if (Other && IsValid(Other->Avatar) && Other->Avatar != Pawn)
                Query.AddIgnoredActor(Other->Avatar);
        }
    }
    GetWorld()->SweepMultiByObjectType(Hits, Start, Start + Direction * Data->TraceReach,
        FQuat::Identity, FCollisionObjectQueryParams(ECC_Pawn), FCollisionShape::MakeSphere(Data->TraceRadius), Query);
    if (!Hits.ContainsByPredicate([Target](const FHitResult& Hit) { return Hit.GetActor() == Target; })) return false;
    Query.AddIgnoredActor(Target);
    FHitResult Wall;
    return !GetWorld()->LineTraceSingleByChannel(Wall, Pawn->GetActorLocation(), Target->GetActorLocation(), ECC_Visibility, Query);
}

void UReelPartyActionAbility::BeginParryEntry(AActor* Source, uint32 IncomingAttackId)
{
    if (!IsActive() || !HasAuthority(&CurrentActivationInfo) || !bWaitingForEntry || ParryTarget.IsValid() || GetKind() != EReelPartyAction::DefensiveAssist) return;
    auto* Pawn = Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo());
    const auto* Combat = Pawn ? Pawn->FindComponentByClass<UReelCombatComponent>() : nullptr;
    const auto* Data = Combat ? Combat->GetCombatData() : nullptr;
    const auto* TargetCharacter = Cast<ACharacter>(Source);
    if (!Pawn || !TargetCharacter || !Data || !IncomingAttackId || !Member.IsValid() ||
        !Member->IsControlled() || Member->Avatar != Pawn || Pawn->GetAction() != this)
    {
        Interrupted();
        return;
    }
    ParryTarget = Source;
    ReservedAttackId = IncomingAttackId;
    Pawn->StopActionRecovery(.08f);
    FaceDirection((Source->GetActorLocation()-Pawn->GetActorLocation()).Rotation().Yaw,0.f,0.f,TEXT("支援接近"));
    const float Stop = FReelAssistGeometry::StopDistance(Pawn->GetCapsuleComponent()->GetScaledCapsuleRadius(),
        TargetCharacter->GetCapsuleComponent()->GetScaledCapsuleRadius(), Data->TraceReach);
    // A swept trace can touch the enemy well before arrival. Let the existing
    // movement task close the remaining gap, reserving room for the first pose.
    if (FVector::Dist2D(Pawn->GetActorLocation(),Source->GetActorLocation()) <= Stop+15.f && CanReachParryTarget())
    {
        CompleteParryApproach();
        return;
    }
    const float Duration = FReelAssistGeometry::TravelSeconds(FVector::Dist2D(Pawn->GetActorLocation(), Source->GetActorLocation()),
        Stop, Pawn->AssistApproachSpeed);
    ParryElapsed = 0.f;
    ParryTravelLimit = Duration + .35f;
    Pawn->SetAssistApproaching(true);
    // These handles belong only to the approach. No hit, parry, or invulnerability is granted in transit.
    StateEffects.Add(ApplyState(ReelPartyTags::State_AttackDirectionOnly, ParryTravelLimit));
    StateEffects.Add(ApplyState(ReelTags::State_Attacking, ParryTravelLimit));
    const float HeightOffset = Pawn->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() -
        TargetCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    ParryTravel = UAbilityTask_ApplyRootMotionMoveToActorForce::ApplyRootMotionMoveToActorForce(this,
        TEXT("ParryApproach"), Source, FVector(Stop, 0, HeightOffset),
        ERootMotionMoveToActorTargetOffsetType::AlignFromTargetToSource, Duration, nullptr, nullptr,
        false, MOVE_Walking, true, nullptr, nullptr, ERootMotionFinishVelocityMode::ClampVelocity,
        FVector::ZeroVector, 0.f, false, 5.f);
    ParryTravel->OnFinished.AddDynamic(this, &ThisClass::ParryTravelFinished);
    ParryTravel->ReadyForActivation();
    ++PhaseToken;
    ClockTask = UReelPartyActionClock::Start(this, PhaseToken);
    ClockTask->ReadyForActivation();
}

void UReelPartyActionAbility::UpdateParryApproach(float DeltaTime)
{
    if (!HasAuthority(&CurrentActivationInfo)) return;
    auto* Pawn = Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo());
    auto* Target = ParryTarget.Get();
    const auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
    const auto* Party = Member.IsValid() ? Member->GetParty() : nullptr;
    // Unlike the Counter animation clock, root-motion task lifetime and timed
    // approach tags use world time. Hit stop must not extend the retry budget.
    ParryElapsed += GetWorld()->GetDeltaSeconds();
    if (!Pawn || !Target || !ASC || ASC->HasMatchingGameplayTag(ReelTags::State_Dead) ||
        !Party || !Member->IsControlled() || !Member->IsAlive() || Member->Avatar != Pawn ||
        Pawn->GetAction() != this || ParryElapsed > ParryTravelLimit)
    {
        Interrupted();
        return;
    }
    // Pursuit eligibility was reserved before the rear entry spawn. Rechecking
    // it against that new position rejects a valid boundary press. Travel stays
    // collision constrained and has the same finite budget even if the target moves.
    FaceDirection((Target->GetActorLocation()-Pawn->GetActorLocation()).Rotation().Yaw,0.f,0.f,TEXT("支援接近"));
    if (CanReachParryTarget())
    {
        const auto* Enemy = Cast<ACharacter>(Target);
        const auto* Combat = Pawn->FindComponentByClass<UReelCombatComponent>();
        if (!Enemy || !Combat || !Combat->GetCombatData()) return;
        const float Stop = FReelAssistGeometry::StopDistance(Pawn->GetCapsuleComponent()->GetScaledCapsuleRadius(),
            Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius(), Combat->GetCombatData()->TraceReach);
        if (FVector::Dist2D(Pawn->GetActorLocation(),Target->GetActorLocation())<=Stop+15.f ||
            ParryElapsed>=ParryTravelLimit-.35f) CompleteParryApproach();
    }
}

void UReelPartyActionAbility::ParryTravelFinished(bool bReached, bool bTimedOut, FVector Location)
{
    if (!IsActive() || !bWaitingForEntry || !HasAuthority(&CurrentActivationInfo)) return;
    if (CanReachParryTarget())
    {
        CompleteParryApproach();
        return;
    }
    auto* Pawn = Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo());
    auto* Target = Cast<ACharacter>(ParryTarget.Get());
    const auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
    const auto* Combat = Pawn ? Pawn->FindComponentByClass<UReelCombatComponent>() : nullptr;
    const auto* Data = Combat ? Combat->GetCombatData() : nullptr;
    if (!Pawn || !Target || !ASC || !Data || !Member.IsValid() || !Member->IsAlive() ||
        !Member->IsControlled() || Member->Avatar != Pawn || Pawn->GetAction() != this ||
        ASC->HasMatchingGameplayTag(ReelTags::State_Dead))
    {
        Interrupted();
        return;
    }
    const float Stop = FReelAssistGeometry::StopDistance(Pawn->GetCapsuleComponent()->GetScaledCapsuleRadius(),
        Target->GetCapsuleComponent()->GetScaledCapsuleRadius(), Data->TraceReach);
    const float Duration = FReelAssistGeometry::CorrectionSeconds(ParryElapsed, ParryTravelLimit,
        FVector::Dist2D(Pawn->GetActorLocation(), Target->GetActorLocation()), Stop, Pawn->AssistApproachSpeed);
    if (Duration <= KINDA_SMALL_NUMBER)
    {
        Interrupted();
        return;
    }
    // Task completion means its estimated endpoint/time expired, not that the
    // combat trace reached this moving enemy. Retire only this task, then spend
    // the already reserved grace period catching up; never teleport or confirm early.
    if (ParryTravel)
    {
        ParryTravel->EndTask();
        ParryTravel = nullptr;
    }
    const float HeightOffset = Pawn->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() -
        Target->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    ParryTravel = UAbilityTask_ApplyRootMotionMoveToActorForce::ApplyRootMotionMoveToActorForce(this,
        TEXT("ParryApproachCorrection"), Target, FVector(Stop, 0, HeightOffset),
        ERootMotionMoveToActorTargetOffsetType::AlignFromTargetToSource, Duration, nullptr, nullptr,
        false, MOVE_Walking, true, nullptr, nullptr, ERootMotionFinishVelocityMode::ClampVelocity,
        FVector::ZeroVector, 0.f, false, 5.f);
    ParryTravel->OnFinished.AddDynamic(this, &ThisClass::ParryTravelFinished);
    ParryTravel->ReadyForActivation();
}

void UReelPartyActionAbility::CompleteParryApproach()
{
    if (!HasAuthority(&CurrentActivationInfo) || !bWaitingForEntry || !Member.IsValid() || !CanReachParryTarget()) return;
    auto* Pawn = Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo());
    auto* Target = ParryTarget.Get();
    auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
    if (!Pawn || !ASC || !Member->IsAlive() || !Member->IsControlled() || Member->Avatar != Pawn ||
        Pawn->GetAction() != this || ASC->HasMatchingGameplayTag(ReelTags::State_Dead))
    {
        Interrupted();
        return;
    }
    bWaitingForEntry = false;
    Pawn->SetAssistApproaching(false);
    if (ParryTravel) { ParryTravel->EndTask(); ParryTravel = nullptr; }
    if (ClockTask) { ClockTask->EndTask(); ClockTask = nullptr; }
    Pawn->GetCharacterMovement()->StopMovementImmediately();
    for (const auto Handle : StateEffects) Member->GetASC()->RemoveActiveGameplayEffect(Handle);
    StateEffects.Reset();
    // A valid press reserves the source attack. Never cancel a newer unrelated attack after travel.
    FGameplayEventData Parried;
    Parried.EventTag = ReelPartyTags::Event_AttackParried;
    Parried.Instigator = Pawn;
    Parried.Target = Target;
    Parried.ContextHandle = Member->GetASC()->MakeEffectContext();
    if (auto* Context = Parried.ContextHandle.Get(); Context && Context->GetScriptStruct() == FReelCombatEffectContext::StaticStruct())
        static_cast<FReelCombatEffectContext*>(Context)->ActionInstance = ReservedAttackId;
    UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(Target, Parried.EventTag, Parried);
    // Gameplay-event listeners run synchronously and may end abilities or
    // change possession. Never publish a success or start a phase after that.
    if (!IsActive() || bEnding) return;
    if (!Member.IsValid() || !Member->IsAlive() || !Member->IsControlled() ||
        Member->Avatar != Pawn || Pawn->GetAction() != this || !IsValid(Target))
    {
        Interrupted();
        return;
    }
    if (auto* Daze = Target->FindComponentByClass<UReelDazeComponent>())
        Daze->AddDaze(Member->GetASC(), Member->Definition->DefensiveAssistDaze);
    // Start follow-up availability at confirmed contact, never at the remote
    // switch press. Early input can buffer through Counter's unchanged recovery.
    const auto* Party = Member->GetParty();
    const float LostTime = Member->BeginDefenseTime(Target);
    Member->OpenFollowUp((Party && Party->Definition ? Party->Definition->AssistFollowUpSeconds : 1.5f) + LostTime);
    const FVector TowardTarget = (Target->GetActorLocation()-Pawn->GetActorLocation()).GetSafeNormal2D();
    const float ContactOffset = FMath::Clamp(FVector::Dist2D(Target->GetActorLocation(),Pawn->GetActorLocation())*.5f,40.f,150.f);
    Pawn->PlayDeflectSuccess(Pawn->GetActorLocation()+TowardTarget*ContactOffset+FVector(0,0,35.f));
    FReelCombatFeedbackMessage Feedback;
    Feedback.Source = Pawn;
    Feedback.Target = Target;
    Feedback.Player = Member->GetPartyPlayerState() ? Member->GetPartyPlayerState()->GetPlayerController() : nullptr;
    Feedback.Kind = EReelCombatFeedback::Parry;
    Feedback.ContactYaw = TowardTarget.IsNearlyZero() ? Pawn->GetActorRotation().Yaw : TowardTarget.Rotation().Yaw;
    Feedback.Action = ActionInstance;
    Member->ConfirmAssistFeedback(Feedback);
    Member->ConfirmEntry(CurrentSpecHandle,CurrentActivationInfo.GetActivationPredictionKey());
    // The initial Counter phase consumes this exact confirmed target before the
    // approach releases its reference. Hit collection keeps its own weak target.
    StartActionPhases();
    ParryTarget.Reset();
}

void UReelPartyActionAbility::CompleteCameraEntry()
{
    if (!IsActive() || !HasAuthority(&CurrentActivationInfo) || !bWaitingForEntry ||
        GetKind() == EReelPartyAction::DefensiveAssist || !Member.IsValid()) return;
    bWaitingForEntry = false;
    Member->ConfirmEntry(CurrentSpecHandle,CurrentActivationInfo.GetActivationPredictionKey());
    StartActionPhases();
}


