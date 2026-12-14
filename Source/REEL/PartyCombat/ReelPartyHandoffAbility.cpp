// Root-motion setup adapted from Epic's AbilityTask_ApplyRootMotionMoveToForce.
// Copyright Epic Games, Inc. All Rights Reserved.
#include "PartyCombat/ReelPartyHandoffAbility.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "PartyCombat/ReelPartyClock.h"
#include "PartyCombat/ReelPartyTags.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Abilities/GameplayAbilityTargetTypes.h"
#include "Animation/AnimMontage.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"

UReelPartyHandoffClock::UReelPartyHandoffClock() { bTickingTask = true; }
UReelPartyHandoffClock* UReelPartyHandoffClock::Start(UReelPartyHandoffAbility* Owner)
{
    return NewAbilityTask<UReelPartyHandoffClock>(Owner);
}
void UReelPartyHandoffClock::TickTask(float DeltaTime)
{
    Super::TickTask(DeltaTime);
    if (auto* Handoff = Cast<UReelPartyHandoffAbility>(Ability)) Handoff->Advance(DeltaTime);
}
UReelPartyHandoffAbility::UReelPartyHandoffAbility()
{
    ActivationGroup = EReelAbilityActivationGroup::Independent;
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerInitiated;
    NetSecurityPolicy = EGameplayAbilityNetSecurityPolicy::ServerOnly;
    // A quick-assist exit begins while the old member still has hit stun.
    // Incoming movement keeps the stun gate below; retirement is presentation.
    ActivationBlockedTags.RemoveTag(ReelTags::State_Stunned);
    for (const FGameplayTag Tag : {FGameplayTag(ReelPartyTags::Event_HandoffEntry), FGameplayTag(ReelPartyTags::Event_HandoffExit)})
    {
        FAbilityTriggerData Trigger;
        Trigger.TriggerTag = Tag;
        Trigger.TriggerSource = EGameplayAbilityTriggerSource::GameplayEvent;
        AbilityTriggers.Add(Trigger);
    }
}
bool UReelPartyHandoffAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle,const FGameplayAbilityActorInfo* Info,
    const FGameplayTagContainer* Source,const FGameplayTagContainer* Target,FGameplayTagContainer* Relevant) const
{
    const auto* Character=Info ? Cast<AReelPartyCharacter>(Info->AvatarActor.Get()) : nullptr;
    const auto* Member=Character ? Character->GetMember() : nullptr;
    if (!Member || (Member->Presence!=EReelMemberPresence::Retiring && Member->GetASC()->HasMatchingGameplayTag(ReelTags::State_Stunned))) return false;
    return Super::CanActivateAbility(Handle,Info,Source,Target,Relevant);
}
void UReelPartyHandoffAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
    Super::ActivateAbility(Handle, Info, Activation, Event);
    bEnding = bStarted = false;
    RootMotionId = 0;
    Pawn.Reset();
    Destination = FTransform::Identity;
    bRetreat = false;
    const auto* Spec = Info->AbilitySystemComponent->FindAbilitySpecFromHandle(Handle);
    Settings = Spec ? Cast<UReelPartyMemberDefinition>(Spec->SourceObject.Get()) : nullptr;
    const auto* Location = Event && Event->TargetData.Num() ? Event->TargetData.Get(0) : nullptr;
    if (!Settings || !Location || Location->GetScriptStruct() != FGameplayAbilityTargetData_LocationInfo::StaticStruct())
    {
        EndAbility(Handle, Info, Activation, true, true);
        return;
    }
    Destination = static_cast<const FGameplayAbilityTargetData_LocationInfo*>(Location)->TargetLocation.GetTargetingTransform();
    Pawn = Cast<AReelPartyCharacter>(const_cast<AActor*>(Event->Target.Get()));
    bRetreat = Event->EventTag == ReelPartyTags::Event_HandoffExit;
    ServerStartedAt = Event->EventMagnitude;
    BindingDeadline = GetWorld()->GetTimeSeconds()+1.f;
    if (Destination.ContainsNaN())
    {
        EndAbility(Handle, Info, Activation, true, true);
        return;
    }
    UReelPartyHandoffClock::Start(this)->ReadyForActivation();
    StartMovement();
}
bool UReelPartyHandoffAbility::StartMovement()
{
    auto* Character = Pawn.Get();
    if (!Character) Character = Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo());
    if (!Character || !Character->GetMember() || Character->GetMember()->Avatar != Character ||
        Character->GetMember()->Definition != Settings || GetAvatarActorFromActorInfo() != Character) return false;
    Pawn = Character;
    if (!Character->GetMember()->IsAlive()) return false;
    if (!bRetreat && !Character->GetMember()->IsControlled()) return false;
    if (bRetreat && Character->GetMember()->Presence != EReelMemberPresence::Retiring) return false;
    bStarted = true;
    Character->StopActionRecovery(.08f);
    Character->SetActorRotation(Destination.Rotator());
    Character->ConsumeMovementInputVector();
    auto* Move = Character->GetCharacterMovement();
    Move->StopMovementImmediately();
    if (!bRetreat && Character->HasAuthority()) Character->SetCameraEntry(true, Destination.GetLocation());
    else if (HasAuthority(&CurrentActivationInfo)) Character->StartRetreatPresentation();
    const float Duration = bRetreat && Character->SwitchOutMontage ? Character->SwitchOutMontage->GetPlayLength() : Settings->EntrySeconds;
    // Account for the initial replicated dispatch delay only. Thereafter the
    // clock runs on avatar time, like its montage and CharacterMovement.
    Remaining = FMath::Max(.01f, Duration-FMath::Max(0.f, ReelPartyServerTime(GetWorld())-ServerStartedAt));
    if (FVector::DistSquared(Character->GetActorLocation(), Destination.GetLocation()) > 1.f)
    {
        auto Motion = MakeShared<FRootMotionSource_MoveToForce>();
        Motion->InstanceName = bRetreat ? TEXT("PartyRetreat") : TEXT("PartyEntry");
        Motion->AccumulateMode = ERootMotionAccumulateMode::Override;
        Motion->Priority = 1100;
        Motion->StartLocation = Character->GetActorLocation();
        Motion->TargetLocation = Destination.GetLocation();
        Motion->Duration = Remaining;
        Motion->bRestrictSpeedToExpected = true;
        Motion->FinishVelocityParams.Mode = ERootMotionFinishVelocityMode::ClampVelocity;
        Motion->FinishVelocityParams.ClampVelocity = 0.f;
        RootMotionId = Move->ApplyRootMotionSource(Motion);
    }
    Character->ForceNetUpdate();
    return true;
}
void UReelPartyHandoffAbility::Advance(float DeltaSeconds)
{
    if (!IsActive() || bEnding) return;
    if (!bStarted)
    {
        if (!StartMovement() && GetWorld()->GetTimeSeconds() >= BindingDeadline)
            EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
        return;
    }
    auto* Character = Pawn.Get();
    const auto* Member = Character ? Character->GetMember() : nullptr;
    if (!Member || Member->Avatar != Character || !Member->IsAlive() ||
        // Quick assist deliberately switches away from a hit-stunned member.
        // That existing hit reaction must not immediately cancel its exit.
        // Incoming movement still yields to a newly received stun.
        (!bRetreat && Member->GetASC()->HasMatchingGameplayTag(ReelTags::State_Stunned)) ||
        (bRetreat ? Member->Presence != EReelMemberPresence::Retiring : !Member->IsControlled()))
    {
        EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
        return;
    }
    Remaining -= DeltaSeconds*Character->CustomTimeDilation;
    if (Remaining <= 0.f)
    {
        // Dynamic obstacles may enter an initially clear path. Do not teleport
        // through them or begin an entry attack from an invalid destination.
        const bool bBlockedEntry = !bRetreat && FVector::DistSquared2D(Character->GetActorLocation(),
            Destination.GetLocation()) > FMath::Square(50.f);
        EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, bBlockedEntry);
    }
}
void UReelPartyHandoffAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled)
{
    if (bEnding || !IsActive()) return;
    bEnding = true;
    TWeakObjectPtr<AReelPartyCharacter> FinishingPawn = Pawn;
    if (auto* Character = Pawn.Get())
    {
        if (RootMotionId) Character->GetCharacterMovement()->RemoveRootMotionSourceByID(RootMotionId);
        if (!bRetreat && Character->HasAuthority()) Character->SetCameraEntry(false, Destination.GetLocation());
    }
    RootMotionId = 0;
    Super::EndAbility(Handle, Info, Activation, bReplicate, bCancelled);
    // Finish GAS first: retirement detaches the avatar and cancels remaining
    // abilities. That teardown must not recursively end this same transition.
    if (auto* Character = FinishingPawn.Get(); Character && Character->HasAuthority() &&
        Character->GetMember() && Character->GetMember()->Avatar == Character && Character->GetMember()->Definition == Settings)
    {
        if (bRetreat) Character->FinishRetiring();
        else Character->FinishCameraEntry(bCancelled);
    }
}
