#include "PartyCombat/ReelPartyActionAbility.h"
#include "PartyCombat/ReelAssistGeometry.h"
#include "Camera/ReelCameraComponent.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyClock.h"
#include "PartyCombat/ReelPartyComponent.h"
#include "PartyCombat/ReelFighterAttributeSet.h"
#include "PartyCombat/ReelPartyEffects.h"
#include "PartyCombat/ReelPartyTags.h"
#include "PartyCombat/ReelCombatEffectContext.h"
#include "PartyCombat/ReelDazeComponent.h"
#include "PartyCombat/ReelPartyEcho.h"
#include "PartyCombat/ReelPartyRangedAttack.h"
#include "PartyCombat/ReelPartyHitResolver.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelDamageExecution.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Combat/ReelCombatComponent.h"
#include "Combat/ReelTargetingComponent.h"
#include "Data/ReelMeleeData.h"
#include "Abilities/Tasks/AbilityTask_PlayMontageAndWait.h"
#include "Abilities/Tasks/AbilityTask_WaitInputPress.h"
#include "Abilities/Tasks/AbilityTask_WaitInputRelease.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionMoveToActorForce.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "TimerManager.h"

UReelPartyActionClock::UReelPartyActionClock() { bTickingTask = true; }
UReelPartyActionClock* UReelPartyActionClock::Start(UReelPartyActionAbility* OwnerAbility, uint32 Token)
{
    auto* Task = NewAbilityTask<UReelPartyActionClock>(OwnerAbility);
    Task->PhaseToken = Token;
    return Task;
}
void UReelPartyActionClock::TickTask(float DeltaTime)
{
    Super::TickTask(DeltaTime);
    if (auto* Action = Cast<UReelPartyActionAbility>(Ability)) Action->UpdatePhase(DeltaTime * (Action->GetAvatarActorFromActorInfo() ? Action->GetAvatarActorFromActorInfo()->CustomTimeDilation : 1.f), PhaseToken);
}
UReelPartyActionAbility::UReelPartyActionAbility()
{
    ActivationGroup = EReelAbilityActivationGroup::ExclusiveReplaceable;
    SetAssetTags(FGameplayTagContainer(ReelTags::Ability_Attack));
}
UReelPartyEntryAbility::UReelPartyEntryAbility()
{
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerInitiated;
    NetSecurityPolicy = EGameplayAbilityNetSecurityPolicy::ServerOnly;
}
const UReelCombatActionData* UReelPartyActionAbility::DataFor(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info)
{
    const auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
    const auto* Spec = ASC ? ASC->FindAbilitySpecFromHandle(Handle) : nullptr;
    return Spec ? Cast<UReelCombatActionData>(Spec->SourceObject.Get()) : nullptr;
}
bool UReelPartyActionAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    const FGameplayTagContainer* Source, const FGameplayTagContainer* Target, FGameplayTagContainer* Relevant) const
{
    const auto* Data = DataFor(Handle, Info);
    const auto* Pawn = Info ? Cast<AReelPartyCharacter>(Info->AvatarActor.Get()) : nullptr;
    const auto* State = Pawn ? Pawn->GetMember() : nullptr;
    if (!Data || !State || Pawn->IsInMainWorld() || Data->Steps.IsEmpty()) return false;
    const auto* Existing = Pawn->GetAction();
    const bool bAfterParry = Existing && Existing->GetKind() == EReelPartyAction::DefensiveAssist;
    if (!State->CanStartAction(Data->Kind))
    {
        if (bAfterParry || Data->Kind == EReelPartyAction::AssistFollowUp)
            UE_LOG(LogTemp, Log, TEXT("ParryInput rejected by member action=%s authority=%d followUp=%d"),
                *GetNameSafe(Data), Pawn->HasAuthority(), State->HasFollowUp());
        return false;
    }
    // ZZZDemo has ground basic attacks. Authored skill launches retain their own motion lifecycle.
    if (Data->Kind == EReelPartyAction::Basic && Pawn->GetCharacterMovement()->IsFalling()) return false;
    if ((Data->Kind == EReelPartyAction::Dodge || Data->Kind == EReelPartyAction::DashAttack) &&
        Pawn->GetAction() && Pawn->GetAction()->IsInAuthoredLift()) return false;
    if (Data->Kind == EReelPartyAction::DashAttack && Pawn->GetCharacterMovement()->IsFalling()) return false;
    if (Existing && Existing != this && !Existing->CanYieldTo(Data->Kind))
    {
        if (bAfterParry)
            UE_LOG(LogTemp, Log, TEXT("ParryInput outside window action=%s authority=%d phase=%d elapsed=%.3f"),
                *GetNameSafe(Data), Pawn->HasAuthority(), Existing->PhaseIndex, Existing->PhaseElapsed);
        return false;
    }
    if (!Pawn->GetMesh()->GetAnimInstance()) return false;
    const bool bAllowed = Super::CanActivateAbility(Handle, Info, Source, Target, Relevant);
    if (bAfterParry)
        UE_LOG(LogTemp, Log, TEXT("ParryInput GAS action=%s authority=%d allowed=%d"),
            *GetNameSafe(Data), Pawn->HasAuthority(), bAllowed);
    return bAllowed;
}
bool UReelPartyActionAbility::CheckCost(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info, FGameplayTagContainer* Relevant) const
{
    const auto* Data = DataFor(Handle, Info);
    const auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
    return Data && ASC && ASC->GetNumericAttribute(UReelFighterAttributeSet::GetEnergyAttribute()) >= Data->EnergyCost &&
        ASC->GetNumericAttribute(UReelFighterAttributeSet::GetDecibelsAttribute()) >= Data->DecibelCost && Super::CheckCost(Handle, Info, Relevant);
}
void UReelPartyActionAbility::ApplyCost(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info, FGameplayAbilityActivationInfo Activation) const
{
    const auto* Data = DataFor(Handle, Info);
    if (!Data || (Data->EnergyCost <= 0.f && Data->DecibelCost <= 0.f)) return;
    auto Spec = MakeOutgoingGameplayEffectSpec(Handle, Info, Activation, UReelPartyResourceEffect::StaticClass(), 1.f);
    if (!Spec.IsValid()) return;
    Spec.Data->SetSetByCallerMagnitude(ReelPartyTags::Data_Energy, -Data->EnergyCost);
    Spec.Data->SetSetByCallerMagnitude(ReelPartyTags::Data_Decibels, -Data->DecibelCost);
    ApplyGameplayEffectSpecToOwner(Handle, Info, Activation, Spec);
}
bool UReelPartyActionAbility::CheckCooldown(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info, FGameplayTagContainer* Relevant) const
{
    const auto* Data = DataFor(Handle, Info);
    return Data && Info && Info->AbilitySystemComponent.IsValid() &&
        !Info->AbilitySystemComponent->HasMatchingGameplayTag(ReelPartyTags::CooldownTag(static_cast<uint8>(Data->Kind)));
}
void UReelPartyActionAbility::ApplyCooldown(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info, FGameplayAbilityActivationInfo Activation) const
{
    const auto* Data = DataFor(Handle, Info);
    if (!Data || Data->Cooldown <= 0.f) return;
    auto Spec = MakeOutgoingGameplayEffectSpec(Handle, Info, Activation, UReelPartyTimedEffect::StaticClass(), 1.f);
    if (!Spec.IsValid()) return;
    Spec.Data->SetSetByCallerMagnitude(ReelPartyTags::Data_Duration, Data->Cooldown);
    Spec.Data->DynamicGrantedTags.AddTag(ReelPartyTags::CooldownTag(static_cast<uint8>(Data->Kind)));
    ApplyGameplayEffectSpecToOwner(Handle, Info, Activation, Spec);
}
FActiveGameplayEffectHandle UReelPartyActionAbility::ApplyState(FGameplayTag Tag, float Duration)
{
    auto Spec = MakeOutgoingGameplayEffectSpec(Duration < 0.f ? UReelPartyActiveEffect::StaticClass() : UReelPartyTimedEffect::StaticClass(), 1.f);
    if (!Spec.IsValid()) return FActiveGameplayEffectHandle();
    Spec.Data->SetSetByCallerMagnitude(ReelPartyTags::Data_Duration, FMath::Max(.01f, Duration));
    Spec.Data->DynamicGrantedTags.AddTag(Tag);
    return ApplyGameplayEffectSpecToOwner(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, Spec);
}
void UReelPartyActionAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
    ActionData = DataFor(Handle, Info);
    auto* Pawn = Info ? Cast<AReelPartyCharacter>(Info->AvatarActor.Get()) : nullptr;
    Member = Info && Info->AbilitySystemComponent.IsValid() ? Cast<AReelPartyMemberState>(Info->AbilitySystemComponent->GetOwner()) : nullptr;
    bEnding = false;
    if (!HasAuthority(&Activation) && NetExecutionPolicy == EGameplayAbilityNetExecutionPolicy::ServerInitiated &&
        ActionData && Member.IsValid() && (!Pawn || !Pawn->GetMesh()->GetAnimInstance() || !Member->IsControlled() ||
            Member->Avatar != Pawn || Pawn->GetMember() != Member.Get() || !Pawn->IsLocallyControlled()))
    {
        // Member ASC already exists before the newly spawned Pawn's channel. GAS queues missing specs,
        // but does not queue an existing spec for a missing Avatar; wait for the replicated binding.
        EntryBindingDeadline = GetWorld()->GetTimeSeconds() + 8.f;
        GetWorld()->GetTimerManager().SetTimer(EntryBindingTimer, this, &ThisClass::ResumeDeferredEntry, .01f, true);
        return;
    }
    const bool bPresentationOnly = !HasAuthority(&Activation) && NetExecutionPolicy == EGameplayAbilityNetExecutionPolicy::ServerInitiated;
    if (!ActionData || !Member.IsValid() || !Pawn || (!bPresentationOnly && !CommitAbility(Handle, Info, Activation)))
    {
        EndAbility(Handle, Info, Activation, true, true);
        return;
    }
    if (auto* Existing = Pawn->GetAction(); Existing && Existing != this)
        Existing->CancelAbility(Existing->GetCurrentAbilitySpecHandle(), Existing->GetCurrentActorInfo(), Existing->GetCurrentActivationInfo(), true);
    Pawn->SetAction(this);
    ActionInstance = Member->NextActionInstance();
    // Like Lyra's ability camera request, store this on the Pawn's local camera.
    // Entry abilities can arrive before possession replication; the view target
    // decides which Pawn's camera is evaluated, without replicating framing state.
    if (auto* Camera = UReelCameraComponent::FindCameraComponent(Pawn))
    {
        Camera->RequestActionFraming(this, ActionInstance, GetKind());
    }
    PhaseIndex = 0;
    ActionProgress.Reset();
    const FVector Input=ActionData->Kind==EReelPartyAction::Dodge
        ? Pawn->GetCharacterMovement()->GetCurrentAcceleration().GetSafeNormal2D()
        : Pawn->GetLastMovementInputVector();
    bool bMoving=!Input.IsNearlyZero() || Pawn->GetVelocity().SizeSquared2D()>=100.f;
    float Heading=Input.IsNearlyZero() ? Pawn->GetActorRotation().Yaw : Input.Rotation().Yaw;
    if (ActionData->Kind==EReelPartyAction::Dodge && Event && Event->EventTag==ReelPartyTags::Input_Dodge)
        FReelDodgeIntent::Decode(Event->EventMagnitude,Heading,bMoving);
    if(!ActionData->StationaryEntryPhase.IsNone() && !bMoving)
    {
        const int32 Entry=ActionData->FindPhaseIndex(ActionData->StationaryEntryPhase);
        if(Entry!=INDEX_NONE)PhaseIndex=Entry;
    }
    if(const int32 Entry=ActionData->FindPhaseIndex(PendingSourceEntry);Entry!=INDEX_NONE)PhaseIndex=Entry;
    PendingSourceEntry=NAME_None;
    Motion.Finish(Pawn);
    Motion.SetDodgeIntent(Heading,bMoving);
    bBuffered = bFinishingOutgoing = false;
    bInputHeld = true;
    LastInputRealTime=GetWorld()->GetRealTimeSeconds();
    ReleaseTask = nullptr;
    PerfectDodgedAttacks.Reset();
    StateEffects.Reset();
    bWaitingForEntry = NetExecutionPolicy == EGameplayAbilityNetExecutionPolicy::ServerInitiated;
    ParryTarget.Reset();
    SourceAttackTarget.Reset();
    bNeedsInitialTarget=true;
    ReservedAttackId = 0;
    // The coordinator releases entry only after rear travel (or a confirmed
    // defensive approach). No attack/hit/invulnerability timer starts in transit.
    // Autonomous clients wait for the GAS server signal: stock montage replication skips owners.
    if (bWaitingForEntry)
    {
        if (!bPresentationOnly)
            GetWorld()->GetTimerManager().SetTimer(EntryDeadlineTimer,this,&ThisClass::EntryTimedOut,8.f,false);
        if (bPresentationOnly)
        {
            // A retained decision can arrive before possession/ability activation.
            // Generic GAS events can be consumed during that activation teardown.
            EntryConfirmationDeadline=GetWorld()->GetTimeSeconds()+8.f;
            GetWorld()->GetTimerManager().SetTimer(EntryConfirmationTimer,this,&ThisClass::PollEntryConfirmation,.01f,true);
            PollEntryConfirmation();
        }
        return;
    }
    StartActionPhases();
}
void UReelPartyActionAbility::StartActionPhases()
{
    if (!IsActive() || bEnding) return;
    GetWorld()->GetTimerManager().ClearTimer(EntryDeadlineTimer);
    auto* Pawn = Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo());
    if (!Pawn || !ActionData || !Member.IsValid()) { Interrupted(); return; }
    if (GetKind()==EReelPartyAction::Chain)
        UE_LOG(LogTemp,Display,TEXT("Chain phases started: authority=%d pawn=%s action=%s"),Pawn->HasAuthority(),*GetNameSafe(Pawn),*GetNameSafe(ActionData));
    Pawn->StopAssistApproachPresentation();
    const bool bPresentationOnly = !HasAuthority(&CurrentActivationInfo) && NetExecutionPolicy == EGameplayAbilityNetExecutionPolicy::ServerInitiated;
    float Duration = 0.f;
    for (const auto& Step : ActionData->Steps)
    {
        const float Length = Step.Montage ? Step.Montage->GetPlayLength() : Step.SourceAnimation ? Step.SourceAnimation->GetPlayLength() : 0.f;
        Duration += Length / FMath::Max(.1f, Step.PlayRate);
        if (Step.bRecoveryStartsOnLanding) Duration += 10.f;
    }
    if (!bPresentationOnly && ActionData->bInvulnerable)
        StateEffects.Add(ApplyState(ReelTags::State_Invulnerable, GetKind() == EReelPartyAction::Dodge ? FMath::Min(Duration, .28f) : Duration));
    if (!bPresentationOnly && ActionData->bSuperArmor) StateEffects.Add(ApplyState(ReelTags::State_SuperArmor, -1.f));
    if (!bPresentationOnly && (GetKind() == EReelPartyAction::Basic || GetKind() == EReelPartyAction::DashAttack))
        StateEffects.Add(ApplyState(ReelPartyTags::State_AttackDirectionOnly, -1.f));
    if (!bPresentationOnly)
        StateEffects.Add(ApplyState(GetKind() == EReelPartyAction::Dodge ? ReelTags::State_Dodging : ReelTags::State_Attacking, -1.f));
    if (GetKind() == EReelPartyAction::AssistFollowUp) Member->ConsumeFollowUp();
    if (GetKind() == EReelPartyAction::DodgeCounter) Member->ConsumeDodgeCounter();
    if (HasAuthority(&CurrentActivationInfo))
    {
        auto* Hits = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, ReelTags::Event_MeleeHit);
        Hits->EventReceived.AddDynamic(this, &ThisClass::MeleeHit);
        Hits->ReadyForActivation();
    }
    PlayPhase();
    if (IsActive() && GetKind() == EReelPartyAction::DefensiveAssist)
    {
        // An input near contact can precede the entry confirmation on the owner.
        // Only carry a still-live press across that boundary, once per activation.
        auto& Input = Pawn->GetCharacterControl()->GetInputBuffer();
        const float Now = ReelPartyServerTime(GetWorld());
        if (Input.Pending.IsValid() && Input.Until >= Now &&
            (Input.PendingKind == EReelPartyAction::AssistFollowUp || Input.PendingKind == EReelPartyAction::Special ||
             Input.PendingKind == EReelPartyAction::SpecialEX))
            Input.Until = Now + GetInputBufferSeconds(Input.PendingKind);
    }
    if (IsActive() && IsInputCombo()) ListenForCombo();
    if (IsActive() && (ActionData->bUseNamedPhaseGraph || ActionData->Steps.ContainsByPredicate([](const FReelPartyActionStep& Step){return !Step.HeldNextPhase.IsNone();}))) ListenForRelease();
}
void UReelPartyActionAbility::ResumeDeferredEntry()
{
    if (!IsActive()) { GetWorld()->GetTimerManager().ClearTimer(EntryBindingTimer); return; }
    auto* Pawn = Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo());
    if (Pawn && Pawn->GetMesh()->GetAnimInstance() && Member.IsValid() && Member->IsControlled() &&
        Member->Avatar == Pawn && Pawn->GetMember() == Member.Get() && Pawn->IsLocallyControlled())
    {
        GetWorld()->GetTimerManager().ClearTimer(EntryBindingTimer);
        ActivateAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, nullptr);
    }
    else if (GetWorld()->GetTimeSeconds() >= EntryBindingDeadline)
    {
        GetWorld()->GetTimerManager().ClearTimer(EntryBindingTimer);
        EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, false, true);
    }
}
void UReelPartyActionAbility::PollEntryConfirmation()
{
    if (!IsActive() || !bWaitingForEntry)
    {
        GetWorld()->GetTimerManager().ClearTimer(EntryConfirmationTimer);
        return;
    }
    const auto* Pawn=Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo());
    if (Member.IsValid() && Member->IsEntryConfirmed(CurrentSpecHandle,CurrentActivationInfo.GetActivationPredictionKey(),Pawn))
    {
        GetWorld()->GetTimerManager().ClearTimer(EntryConfirmationTimer);
        bWaitingForEntry=false;
        StartActionPhases();
    }
    else if (GetWorld()->GetTimeSeconds()>EntryConfirmationDeadline)
    {
        UE_LOG(LogTemp,Warning,TEXT("Entry confirmation timeout: member=%s action=%s"),*GetNameSafe(Member.Get()),*GetNameSafe(ActionData));
        EndAbility(CurrentSpecHandle,CurrentActorInfo,CurrentActivationInfo,false,true);
    }
}
void UReelPartyActionAbility::EntryTimedOut()
{
    if (!IsActive() || !bWaitingForEntry) return;
    UE_LOG(LogTemp,Warning,TEXT("Entry transaction timed out: member=%s action=%s"),*GetNameSafe(Member.Get()),*GetNameSafe(ActionData));
    if (auto* Pawn=Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo()); Pawn && Pawn->HasAuthority())
        Pawn->SetCameraEntry(false,Pawn->GetActorLocation());
    EndAbility(CurrentSpecHandle,CurrentActorInfo,CurrentActivationInfo,true,true);
}
void UReelPartyActionAbility::ListenForCombo()
{
    auto* Task = UAbilityTask_WaitInputPress::WaitInputPress(this, false);
    Task->OnPress.AddDynamic(this, &ThisClass::ComboPressed);
    Task->ReadyForActivation();
}
void UReelPartyActionAbility::ComboPressed(float Waited)
{
    if (bFinishingOutgoing || !IsActive()) return;
    bInputHeld = true;
    LastInputRealTime=GetWorld()->GetRealTimeSeconds();
    if (ActionData->bUseNamedPhaseGraph || ActionData->Steps.ContainsByPredicate([](const FReelPartyActionStep& Step){return !Step.HeldNextPhase.IsNone();})) ListenForRelease();
    bBuffered = true;
    BufferedAt = GetWorld()->GetTimeSeconds();
    TryCombo();
    if (IsActive()) ListenForCombo();
}
void UReelPartyActionAbility::ListenForRelease()
{
    if (ReleaseTask || !IsActive()) return;
    ReleaseTask=UAbilityTask_WaitInputRelease::WaitInputRelease(this,true);
    ReleaseTask->OnRelease.AddDynamic(this,&ThisClass::HeldInputReleased);
    ReleaseTask->ReadyForActivation();
}
void UReelPartyActionAbility::HeldInputReleased(float Waited)
{
    bInputHeld=false;
    ReleaseTask=nullptr;
}
void UReelPartyActionAbility::ClearPhaseStates()
{
    if (auto* ASC=GetAbilitySystemComponentFromActorInfo())
        for (const auto& Pair:PhaseStateEffects)
            if (const auto* Effect=ASC->GetActiveGameplayEffect(Pair.Value);
                Effect && (HasAuthority(&CurrentActivationInfo) || Effect->PredictionKey.IsLocalClientKey()))
                ASC->RemoveActiveGameplayEffect(Pair.Value);
    PhaseStateEffects.Reset();
}
void UReelPartyActionAbility::UpdatePhaseStates()
{
    if (!ActionData || !ActionData->Steps.IsValidIndex(PhaseIndex) ||
        (!HasAuthority(&CurrentActivationInfo) && NetExecutionPolicy==EGameplayAbilityNetExecutionPolicy::ServerInitiated)) return;
    auto* ASC=GetAbilitySystemComponentFromActorInfo();
    if (!ASC) return;
    const auto& Step=ActionData->Steps[PhaseIndex];
    const float Time=PhaseElapsed*FMath::Max(.1f,Step.PlayRate)+Step.MontageStartTime;
    for(int32 Index=0;Index<Step.StateWindows.Num();++Index)
    {
        const auto& Window=Step.StateWindows[Index];
        const bool Active=Time>=Window.FromTime && Time<Window.UntilTime;
        if(Active && !PhaseStateEffects.Contains(Index))PhaseStateEffects.Add(Index,ApplyState(Window.State,-1.f));
        else if(!Active && PhaseStateEffects.Contains(Index))
        {
            const auto Handle=PhaseStateEffects.FindChecked(Index);
            if(const auto* Effect=ASC->GetActiveGameplayEffect(Handle);
                Effect && (HasAuthority(&CurrentActivationInfo) || Effect->PredictionKey.IsLocalClientKey())) ASC->RemoveActiveGameplayEffect(Handle);
            PhaseStateEffects.Remove(Index);
        }
    }
}
void UReelPartyActionAbility::UpdatePhaseAnchors()
{
    if(!ActionData || !ActionData->Steps.IsValidIndex(PhaseIndex))return;
    const auto* Pawn=Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo());
    if(!Pawn)return;
    const auto& Step=ActionData->Steps[PhaseIndex];
    const float Time=PhaseElapsed*FMath::Max(.1f,Step.PlayRate)+Step.MontageStartTime;
    for(const auto& Anchor:Step.WorldAnchors)
        if(Time>=Anchor.Time && !PhaseAnchors.Contains(Anchor.Name))
        {
            FTransform Frame=FReelAttackRangeQuery::FeetFrame(Pawn);
            Frame.SetLocation(Frame.TransformPosition(Anchor.FeetOffset));
            PhaseAnchors.Add(Anchor.Name,Frame);
        }
}
FVector UReelPartyActionAbility::ChainApproachVelocity(const FVector& RootDelta, float Seconds) const
{
    // Only supplement the last part of the authored forward lunge. Feeding CMC
    // velocity keeps its normal floor, wall, prediction and root rotation paths.
    if (bWaitingForEntry || bEnding || !Member.IsValid() || !Member->Definition ||
        Member->Definition->AssistType!=EReelAssistType::Defensive || PhaseIndex!=0 ||
        !ActionData || ActionData->Steps.IsEmpty() || !ActiveMontage) return FVector::ZeroVector;
    const auto* Party = Member->GetParty();
    const auto* Target = Cast<ACharacter>(SourceAttackTarget.Get());
    const auto* Pawn = Member->Avatar.Get();
    if (!Party || !Party->ChainSession.bExecuting || !Target || Target!=Party->ChainSession.Target ||
        !Pawn || Pawn->GetAction()!=this) return FVector::ZeroVector;
    const auto& Step = ActionData->Steps[0];
    if (Seconds<=0.f || Step.HitEvents.IsEmpty() || Step.AttackTravelSpeed || Step.TravelDistance!=0.f)
        return FVector::ZeroVector;
    const float End = Step.HitEvents[0].Time;
    float Previous, Time;
    if (const auto* Replay = Pawn->GetCharacterMovement()->GetCurrentReplayedSavedMove())
    {
        if (Replay->RootMotionMontage.Get()!=ActiveMontage) return FVector::ZeroVector;
        Previous = Replay->RootMotionPreviousTrackPosition;
        Time = Replay->RootMotionTrackPosition;
    }
    else
    {
        const auto* Instance = Pawn->GetRootMotionAnimMontageInstance();
        if (!Instance || Instance->Montage!=ActiveMontage) return FVector::ZeroVector;
        Previous = Instance->GetPreviousPosition();
        Time = Instance->GetPosition();
    }
    if (Previous>=End || Time<=End-.16f || Time<=Previous) return FVector::ZeroVector;
    const FVector Offset = Target->GetActorLocation()-Pawn->GetActorLocation();
    const FVector Dir = Offset.GetSafeNormal2D();
    if (FVector::DotProduct(Dir,Pawn->GetActorForwardVector())<.75 ||
        FVector::DotProduct(Dir,RootDelta)<=0.) return FVector::ZeroVector;
    const float Remaining = Time<End ? ActiveMontage->ExtractRootMotionFromTrackRange(Time,End,FAnimExtractContext()).GetTranslation().Size2D() : 0.f;
    const float Stop = Pawn->GetCapsuleComponent()->GetScaledCapsuleRadius()+Target->GetCapsuleComponent()->GetScaledCapsuleRadius()+25.f;
    const float Gap = Offset.Size2D()-Stop-Remaining-RootDelta.Size2D();
    const float Extra = FReelAssistGeometry::ChainCorrection(Previous,Time,End,Gap);
    if (Extra<=0.f) return FVector::ZeroVector;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ReelChainApproach),false,Pawn);
    Query.AddIgnoredActor(Target);
    for (const auto& Other : Party->Members)
        if (Other && IsValid(Other->Avatar)) Query.AddIgnoredActor(Other->Avatar);
    if (GetWorld()->LineTraceTestByChannel(Pawn->GetActorLocation(),Target->GetActorLocation(),ECC_Visibility,Query))
        return FVector::ZeroVector;
    return Dir*(Extra/Seconds);
}

void UReelPartyActionAbility::UpdateSourceTargeting(float DeltaTime)
{
    auto* Pawn=Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo());
    if(!Pawn || !ActionData || !ActionData->Steps.IsValidIndex(PhaseIndex) ||
        (!Pawn->HasAuthority() && !Pawn->IsLocallyControlled()))return;
    auto* Targeting=Pawn->FindComponentByClass<UReelTargetingComponent>();if(!Targeting)return;
    const auto& Step=ActionData->Steps[PhaseIndex];
    const float Time=PhaseElapsed*FMath::Max(.1f,Step.PlayRate)+Step.MontageStartTime;
    const auto Sample=SourceTargetingRuntime.Advance(Step.TargetingWindows,Time);
    const FReelTargetingWindow* Active=Step.TargetingWindows.IsValidIndex(Sample.ActiveWindow) ? &Step.TargetingWindows[Sample.ActiveWindow] : nullptr;
    for(const int32 I:Sample.EnteredWindows)
    {
        const auto& W=Step.TargetingWindows[I];
        if(W.bSelectOnEnter && !FReelSourceTargetingRuntime::RequiresConfirmedTarget(GetKind()))
            SourceAttackTarget=Targeting->SelectCombatTarget(W.Profile,SourceAttackTarget.Get(),W.bForceReselect);
    }
    Targeting->SetCombatTarget(SourceAttackTarget.Get(),Sample.bMuteCamera);
    if(auto* Combat=Pawn->FindComponentByClass<UReelCombatComponent>())Combat->SetSourceRanges(Step.AttackRanges,SourceAttackTarget.Get());
    // A source zero ratio explicitly disables this window's steering. Nonzero
    // ratios/steer enums are preserved, not guessed to mean degrees per second.
    if(!Active || Sample.bForbidRotation || Active->SourceRotateSpeedRatio==0.f || GetKind()==EReelPartyAction::Dodge ||
        !Targeting->IsValidCombatTarget(SourceAttackTarget.Get(),Active->Profile->Radius))return;
    const FVector Offset=SourceAttackTarget->GetActorLocation()-Pawn->GetActorLocation();
    if(Offset.SizeSquared2D()<1.f)return;
    const float Yaw=Offset.Rotation().Yaw;
    FaceDirection(Yaw,Active->Profile->TurnSpeed,DeltaTime,TEXT("原始索敌窗口"));
}
void UReelPartyActionAbility::FaceDirection(float Yaw,float Speed,float DeltaSeconds,FName Source)
{
    if (auto* Pawn=Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo()))
    {
        auto* Control=Pawn->GetCharacterControl();
        Control->BeginFacing(this,PhaseToken,Source);
        Control->ApplyFacing(this,PhaseToken,Yaw,Speed,DeltaSeconds);
    }
}
void UReelPartyActionAbility::UpdatePersistentHits(float PreviousSourceTime,float SourceTime)
{
    if(!HasAuthority(&CurrentActivationInfo) || !DamageSpec.IsValid())return;
    auto* Pawn=Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo());
    if(!Pawn)return;
    const auto& Step=ActionData->Steps[PhaseIndex];
    const uint32 Token=PhaseToken;
    for(int32 Index=0;Index<Step.HitEvents.Num();++Index)
    {
        const auto& Hit=Step.HitEvents[Index];
        if(Hit.ActiveUntil<=Hit.Time || SourceTime<Hit.Time || PreviousSourceTime>=Hit.ActiveUntil)continue;
        const float SampleTime=FMath::Min(SourceTime,Hit.ActiveUntil-KINDA_SMALL_NUMBER);
        TArray<AActor*> Targets;
        FReelAttackRangeQuery::Gather(GetWorld(),FReelAttackRangeQuery::FeetFrame(Pawn),Hit.Ranges,SampleTime,
            SourceAttackTarget.Get(),Targets,&PhaseAnchors,Pawn);
        for(auto* Target:Targets)
        {
            auto& State=PersistentHits.FindOrAdd(Index).FindOrAdd(Target);
            // Catch up a previously tracked collider after a long frame; new entrants receive one hit.
            for(int32 CatchUp=0;CatchUp<32 && (State.Count==0 || (Hit.HitInterval>0.f && SampleTime>=State.NextTime));++CatchUp)
            {
                if(Hit.MaxHitsPerTarget>0 && State.Count>=Hit.MaxHitsPerTarget)break;
                const bool Applied=FReelPartyHitResolver::Apply(Member.Get(),ActionData,PhaseIndex,ActionInstance,Target,DamageSpec,nullptr,Index*16,State.Count);
                if(!IsActive() || bEnding || PhaseToken!=Token)return;
                if(!Applied)break;
                State.NextTime=State.Count==0 ? SampleTime+Hit.HitInterval : State.NextTime+Hit.HitInterval;
                ++State.Count;
            }
        }
    }
}
float UReelPartyActionAbility::GetPhaseFraction() const
{
    return FMath::Clamp(PhaseElapsed / FMath::Max(.01f, PhaseDuration), 0.f, 1.f);
}
bool UReelPartyActionAbility::IsInputCombo() const
{
    return GetKind() == EReelPartyAction::Basic || GetKind() == EReelPartyAction::Ranged ||
        (ActionData && ActionData->Steps.ContainsByPredicate([](const FReelPartyActionStep& Step){return !Step.InputBranches.IsEmpty();}));
}
void UReelPartyActionAbility::TryCombo()
{
    if (!IsActive() || !ActionData || bFinishingOutgoing || !IsInputCombo()) return;
    const auto& Step = ActionData->Steps[PhaseIndex];
    const bool Pressed=bBuffered && GetWorld()->GetTimeSeconds()-BufferedAt<=ActionData->InputBufferSeconds;
    const float SourceTime = PhaseElapsed * FMath::Max(.1f, Step.PlayRate) + Step.MontageStartTime;
    const auto* Pawn=Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo());
    const FVector Move=Pawn ? Pawn->GetActorRotation().UnrotateVector(Pawn->GetLastMovementInputVector()) : FVector::ZeroVector;
    const float MoveAngle=FRotator::ClampAxis(FMath::RadiansToDegrees(FMath::Atan2(Move.Y,Move.X)));
    for(const auto& Branch:Step.InputBranches)
        if(Branch.MatchesProgress(ActionProgress.FindRef(Branch.ProgressCounter)) &&
            (!Branch.bUseMoveDirection || (!Move.IsNearlyZero() && MoveAngle>=Branch.MoveDirectionFrom && MoveAngle<Branch.MoveDirectionUntil)) &&
            Branch.Matches(SourceTime,Pressed,bInputHeld,(Step.bContinueWhileClicking && bInputHeld) || GetWorld()->GetRealTimeSeconds()-LastInputRealTime<=ActionData->RecentClickSeconds))
        {
            const int32 Destination=ActionData->FindPhaseIndex(Branch.NextPhase);
            if(Destination!=INDEX_NONE){PhaseIndex=Destination;bBuffered=false;PlayPhase();return;}
        }
    if(!bBuffered)return;
    const int32 Next=Step.ComboNextPhase.IsNone() ? (ActionData->bUseNamedPhaseGraph ? INDEX_NONE : PhaseIndex+1) : ActionData->FindPhaseIndex(Step.ComboNextPhase);
    if (!ActionData->Steps.IsValidIndex(Next)) return;
    if (GetWorld()->GetTimeSeconds() - BufferedAt > ActionData->InputBufferSeconds)
    {
        bBuffered = false;
        return;
    }
    if (Step.bContinueWithoutInput || !Step.HeldNextPhase.IsNone()) return;
    if (Step.CanAcceptComboInput(SourceTime, GetPhaseFraction()))
    {
        // The phase owns the input window and montage transition.
        PhaseIndex=Next;
        bBuffered = false;
        PlayPhase();
    }
}
void UReelPartyActionAbility::DetachPhaseMontageTask()
{
    if (!MontageTask) return;
    // EndTask alone leaves the instance delegates bound. UE checks Ability::IsActive,
    // not the task's finished state, so an old phase can interrupt a new phase/activation.
    MontageTask->OnCompleted.Clear();
    MontageTask->OnInterrupted.Clear();
    MontageTask->OnCancelled.Clear();
    auto* Anim=CurrentActorInfo ? CurrentActorInfo->GetAnimInstance() : nullptr;
    if (auto* Instance=Anim && ActiveMontage ? Anim->GetActiveInstanceForMontage(ActiveMontage) : nullptr)
    {
        if (Instance->OnMontageBlendedInEnded.IsBoundToObject(MontageTask)) Instance->OnMontageBlendedInEnded.Unbind();
        if (Instance->OnMontageBlendingOutStarted.IsBoundToObject(MontageTask)) Instance->OnMontageBlendingOutStarted.Unbind();
        if (Instance->OnMontageEnded.IsBoundToObject(MontageTask)) Instance->OnMontageEnded.Unbind();
    }
    MontageTask->EndTask();
    MontageTask=nullptr;
}
void UReelPartyActionAbility::PlayPhase()
{
    if (!IsActive() || !ActionData || !ActionData->Steps.IsValidIndex(PhaseIndex)) { Interrupted(); return; }
    auto* Pawn = Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo());
    auto* Combat = Pawn ? Pawn->FindComponentByClass<UReelCombatComponent>() : nullptr;
    if (!Combat || !Combat->GetCombatData()) { Interrupted(); return; }
    DetachPhaseMontageTask();
    if (ClockTask) { ClockTask->EndTask(); ClockTask = nullptr; }
    Combat->EndAttack();
    if (IsValid(Echo) && !bEchoIndependent) Echo->Destroy();
    Echo = nullptr;
    const FReelPartyActionStep& Step = ActionData->Steps[PhaseIndex];
    ClearPhaseStates();
    bEchoIndependent = Step.bIndependentEcho;
    bPhaseLanded = false;
    Motion.BeginPhase(Pawn, ActionData, Step);
    if (Step.bRecoveryStartsOnLanding && !Pawn->GetCharacterMovement()->IsFalling()) bPhaseLanded = true;
    PhaseElapsed = 0.f;
    NextProgressEvent = 0;
    PhaseAnchors.Reset();
    PersistentHits.Reset();
    SourceTargetingRuntime.Reset(Step.MontageStartTime);
    UpdatePhaseAnchors();
    bParryRecoilStarted = false;
    bParryPoseHeld = false;
    NextShotIndex = 0;
    UpdatePhaseStates();
    Pawn->GetCharacterControl()->ReleaseFacing(this,PhaseToken);
    ++PhaseToken;
    ActiveMontage = Step.Montage;
    if (!ActiveMontage && Step.SourceAnimation)
        ActiveMontage = UAnimMontage::CreateSlotAnimationAsDynamicMontage(Step.SourceAnimation, Combat->GetCombatData()->MontageSlot, .08f, .1f);
    if (!ActiveMontage) { Interrupted(); return; }
    PhaseDuration = (ActiveMontage->GetPlayLength() - Step.MontageStartTime) / FMath::Max(.1f, Step.PlayRate);
    DamageSpec = FGameplayEffectSpecHandle();
    if (HasAuthority(&CurrentActivationInfo) && Step.bDealsDamage)
    {
        DamageSpec = MakeOutgoingGameplayEffectSpec(UReelDamageEffect::StaticClass(), GetAbilityLevel());
        if (!DamageSpec.IsValid()) { Interrupted(); return; }
        DamageSpec.Data->SetSetByCallerMagnitude(ReelTags::Data_Damage_Base, Combat->GetCombatData()->BaseDamage);
        DamageSpec.Data->SetSetByCallerMagnitude(ReelTags::Data_Damage_Scale, Step.DamageScale);
        auto* Context = DamageSpec.Data->GetContext().Get();
        if (Context && Context->GetScriptStruct()->IsChildOf(FReelCombatEffectContext::StaticStruct()))
        {
            auto* Result = static_cast<FReelCombatEffectContext*>(Context);
            Result->ActionInstance = ActionInstance;
            Result->HitId = PhaseToken * 4096;
        }
    }
    if (!Combat->BeginAttack(Step.bRadial)) { Interrupted(); return; }
    if (bNeedsInitialTarget)
    {
        bNeedsInitialTarget=false;
        AActor* ConfirmedTarget=GetKind()==EReelPartyAction::DefensiveAssist ? ParryTarget.Get() : nullptr;
        if(const auto* Party=Member.IsValid() ? Member->GetParty() : nullptr; Party && GetKind()==EReelPartyAction::Chain)
            ConfirmedTarget=Party->ChainSession.Target.Get();
        SourceAttackTarget=FReelSourceTargetingRuntime::SelectInitialTarget(GetKind(),ConfirmedTarget,[&]() -> AActor*
        {
            const auto* Targeting=Pawn->FindComponentByClass<UReelTargetingComponent>();
            if(!Targeting)return nullptr;
            const UReelTargetingProfile* EntryProfile=nullptr;
            for(const auto& W:Step.TargetingWindows)
                if(W.Profile && W.FromTime<=Step.MontageStartTime && W.UntilTime>Step.MontageStartTime){EntryProfile=W.Profile;break;}
            return Targeting->SelectCombatTarget(EntryProfile,Targeting->GetCombatTarget());
        });
    }
    Combat->SetSourceRanges(Step.AttackRanges, SourceAttackTarget.Get());
    UpdateSourceTargeting(0.f);
    if (HasAuthority(&CurrentActivationInfo) && Step.EchoAnimation)
    {
        FActorSpawnParameters Parameters;
        Parameters.Owner = Pawn;
        Echo = GetWorld()->SpawnActor<AReelPartyEcho>(Parameters);
        if (Echo)
        {
            Echo->Initialize(Pawn->GetMesh(), Step.EchoAnimation, Step.EchoPresentation);
            if (Step.EchoHitTimes.IsEmpty()) Combat->SetTraceMesh(Echo->GetMesh());
            else Echo->InitializeDamage(Member.Get(), DamageSpec, ActionData, PhaseIndex, ActionInstance);
        }
    }
    MontageTask = UAbilityTask_PlayMontageAndWait::CreatePlayMontageAndWaitProxy(this, NAME_None, ActiveMontage,
        Step.PlayRate, NAME_None, true, 1.f, Step.MontageStartTime);
    MontageTask->OnCompleted.AddDynamic(this, &ThisClass::MontageCompleted);
    MontageTask->OnInterrupted.AddDynamic(this, &ThisClass::Interrupted);
    MontageTask->OnCancelled.AddDynamic(this, &ThisClass::Interrupted);
    MontageTask->ReadyForActivation();
    if (!IsActive()) return;
    ClockTask = UReelPartyActionClock::Start(this, PhaseToken);
    ClockTask->ReadyForActivation();
    Motion.StartTravel(this, Pawn, ActionData, Step, ActiveMontage);
    OnPhaseStarted(PhaseIndex);
}
void UReelPartyActionAbility::UpdatePhase(float DeltaTime, uint32 Token)
{
    if (!IsActive() || bEnding || Token != PhaseToken || !ActionData || !ActionData->Steps.IsValidIndex(PhaseIndex)) return;
    if (bWaitingForEntry)
    {
        if (GetKind() == EReelPartyAction::DefensiveAssist) UpdateParryApproach(DeltaTime);
        return;
    }
    auto* Pawn = Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo());
    if (!Pawn || Pawn->GetAction() != this) return;
    auto* Combat = Pawn->FindComponentByClass<UReelCombatComponent>();
    const auto& Step = ActionData->Steps[PhaseIndex];
    if (HasAuthority(&CurrentActivationInfo) && Pawn->CustomTimeDilation < 1.f)
    {
        const float HeldSeconds = FMath::Max(0.f, GetWorld()->GetDeltaSeconds()-DeltaTime);
        for (const auto Handle : StateEffects)
            if (GetAbilitySystemComponentFromActorInfo()->GetActiveGameplayEffect(Handle))
                GetAbilitySystemComponentFromActorInfo()->ModifyActiveEffectStartTime(Handle, HeldSeconds);
    }
    const float PreviousElapsed = PhaseElapsed;
    PhaseElapsed += DeltaTime;
    if (GetKind()==EReelPartyAction::DefensiveAssist && PhaseIndex==0 &&
        ((PreviousElapsed<.05f && PhaseElapsed>=.05f) || (PreviousElapsed<.20f && PhaseElapsed>=.20f) ||
         (PreviousElapsed<.64f && PhaseElapsed>=.64f)))
    {
        const auto* Anim = Pawn->GetMesh()->GetAnimInstance();
        UE_LOG(LogTemp, Log, TEXT("ParryPlayback pawn=%s authority=%d phase=%.3f montage=%.3f dilation=%.3f"),
            *GetNameSafe(Pawn), Pawn->HasAuthority(), PhaseElapsed,
            Anim && ActiveMontage ? Anim->Montage_GetPosition(ActiveMontage) : -1.f, Pawn->CustomTimeDilation);
    }
    const float ProgressTime=PhaseElapsed*FMath::Max(.1f,Step.PlayRate)+Step.MontageStartTime;
    while(Step.ProgressEvents.IsValidIndex(NextProgressEvent) && Step.ProgressEvents[NextProgressEvent].Time<=ProgressTime)
    {
        const auto& Event=Step.ProgressEvents[NextProgressEvent++];
        ActionProgress.FindOrAdd(Event.Counter)+=Event.Amount;
    }
    UpdatePhaseStates();
    UpdateSourceTargeting(DeltaTime);
    if (GetKind() == EReelPartyAction::Dodge && Step.LocomotionExitTime >= 0.f &&
        ProgressTime > Step.LocomotionExitTime && !Pawn->GetCharacterMovement()->IsFalling() &&
        Pawn->GetCharacterMovement()->GetCurrentAcceleration().SizeSquared2D()>1.f)
    {
        // Source moving exit releases the ability's motion and invulnerability together.
        // With no direction held the authored braking/standing tail still plays normally.
        EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
        return;
    }
    if (GetKind() == EReelPartyAction::DefensiveAssist && ActionData->ParryRecoilDistance > 0.f)
    {
        if (!bParryRecoilStarted && PhaseElapsed >= ActionData->ParryRecoilPoseTime)
        {
            bParryRecoilStarted = true;
            if (auto* Anim = Pawn->GetMesh()->GetAnimInstance(); Anim && Anim->Montage_IsActive(ActiveMontage))
            {
                Anim->Montage_SetPlayRate(ActiveMontage, 0.f);
                bParryPoseHeld = true;
            }
            Motion.StartParryRecoil(this, Pawn, ActionData);
        }
        if (bParryPoseHeld && PhaseElapsed >= ActionData->ParryRecoilPoseTime + ActionData->ParryRecoilSeconds)
            ReleaseParryPose();
    }
    if (Step.bRecoveryStartsOnLanding && !bPhaseLanded)
    {
        if (Combat) Combat->CloseHitWindow();
        if (PhaseElapsed > 10.f) Interrupted();
        return;
    }
    if (bPhaseLanded && !Step.bRecoveryStartsOnLanding)
    {
        // Landed runs before CharacterMovement switches back to walking. End the phase on
        // the next ability tick; an earlier accepted combo already owns a different phase.
        PhaseCompleted();
        return;
    }
    const float RecoveryEnd = Step.SourceRecoveryEndTime;
    const bool bCompleteAfterHits = (Step.AutoAdvanceTime > 0.f && PhaseElapsed >= Step.AutoAdvanceTime / FMath::Max(.1f, Step.PlayRate)) ||
        (Step.bUseSourceTiming && RecoveryEnd > 0.f && PhaseElapsed >= RecoveryEnd / FMath::Max(.1f, Step.PlayRate));
    const float Fraction = GetPhaseFraction();
    UpdatePhaseAnchors();
    while (Step.bDealsDamage && Step.UsesShotSchedule() && NextShotIndex < Step.GetShotCount() &&
        PhaseElapsed * FMath::Max(.1f, Step.PlayRate) + Step.MontageStartTime >= Step.GetShotTime(NextShotIndex))
    {
        // Process every crossed release once, including a low-frame-rate tick.
        const int32 ShotIndex = NextShotIndex++;
        if (HasAuthority(&CurrentActivationInfo) && (!Step.HitEvents.IsValidIndex(ShotIndex) || Step.HitEvents[ShotIndex].ActiveUntil<=Step.HitEvents[ShotIndex].Time))
            FReelPartyRangedAttack::Fire(Pawn, Member.Get(), ActionData, PhaseIndex, ActionInstance, DamageSpec, ShotIndex, &PhaseAnchors, SourceAttackTarget.Get());
        if (!IsActive() || bEnding || Token != PhaseToken) return;
    }
    UpdatePersistentHits(PreviousElapsed*FMath::Max(.1f,Step.PlayRate)+Step.MontageStartTime,PhaseElapsed*FMath::Max(.1f,Step.PlayRate)+Step.MontageStartTime);
    if (!IsActive() || bEnding || Token != PhaseToken) return;
    if (Combat)
    {
        // Configuration clock is owned by this ability phase, including dedicated-server poses.
        if (!Step.UsesShotSchedule() && Step.bDealsDamage && Step.EchoHitTimes.IsEmpty() &&
            Fraction >= Step.HitStart && PreviousElapsed / FMath::Max(.01f, PhaseDuration) <= Step.HitEnd)
        {
            Combat->SetSourceRangeTime(PhaseElapsed * Step.PlayRate + Step.MontageStartTime);
            Combat->OpenHitWindow();
            Combat->TraceHitWindow();
        }
        else Combat->CloseHitWindow();
        Combat->SetCancelWindow(CanYieldTo(EReelPartyAction::Special));
    }
    // A frame may cross both the last hit window and recovery. Settle the due window first;
    // otherwise a short TeamAttack final phase can lose its heavy hit at low frame rates.
    if (!IsActive() || bEnding || Token != PhaseToken) return;
    if (bCompleteAfterHits)
    {
        PhaseCompleted();
        return;
    }
    // A chain's terminal hit is the handoff beat. Do not wait through an idle
    // montage tail before opening the next prompt, or hold movement after the final chain.
    // Settle every scheduled/active hit first; the party retains the per-stun budget.
    if (GetKind()==EReelPartyAction::Chain && Step.HeldNextPhase.IsNone())
    {
        bool bFutureDamage=false;
        int32 Next=ActionData->FindPhaseIndex(Step.CompletionNextPhase);
        for (int32 Count=0;Next!=INDEX_NONE && Count<ActionData->Steps.Num();++Count)
        {
            const auto& Future=ActionData->Steps[Next];
            bFutureDamage |= Future.bDealsDamage;
            Next=ActionData->FindPhaseIndex(Future.CompletionNextPhase);
        }
        float LastHit = -1.f;
        for (const auto& Hit : Step.HitEvents) LastHit=FMath::Max(LastHit,FMath::Max(Hit.Time,Hit.ActiveUntil));
        const float SourceTime=PhaseElapsed*FMath::Max(.1f,Step.PlayRate)+Step.MontageStartTime;
        const auto* Party=Member.IsValid() ? Member->GetParty() : nullptr;
        if (!bFutureDamage && LastHit>=0.f && SourceTime>=LastHit+.08f && Party && Party->HasConfirmedChainHit())
        {
            EndAbility(CurrentSpecHandle,CurrentActorInfo,CurrentActivationInfo,true,false);
            return;
        }
    }
    TryCombo();
    if (Token == PhaseToken && IsActive()) Pawn->FlushBufferedInput();
    if (Token == PhaseToken && IsActive() && PhaseElapsed > PhaseDuration + 1.f) Interrupted();
}
float UReelPartyActionAbility::GetInputBufferSeconds(EReelPartyAction NextAction) const
{
    const float Default = ActionData ? ActionData->InputBufferSeconds : .25f;
    const bool bParry = GetKind()==EReelPartyAction::DefensiveAssist;
    const bool bCounter = GetKind()==EReelPartyAction::Dodge && NextAction==EReelPartyAction::DodgeCounter;
    if ((!bParry && !bCounter) || bWaitingForEntry || !ActionData || !ActionData->Steps.IsValidIndex(PhaseIndex)) return Default;
    const auto& Step = ActionData->Steps[PhaseIndex];
    const float Delay = Member.IsValid() ? Member->RemainingDefenseDelay() : 0.f;
    if (bParry) return Step.ParryBufferSeconds(NextAction, PhaseElapsed, Default, Delay);
    // Counter's source clock pauses during hit-stop; the input queue uses world
    // time. Keep an accepted follow-up through that pause and the remaining
    // recovery, plus a bounded scheduling allowance. CanYieldTo is unchanged.
    const float Remaining = (Step.SourceRecoveryEndTime-Step.MontageStartTime) / FMath::Max(.1f,Step.PlayRate) - PhaseElapsed;
    return FMath::Max(Default,FMath::Max(0.f,Remaining)+.15f) + Delay;
}
void UReelPartyActionAbility::CaptureSourceEntry(const UReelPartyActionAbility* Previous,const UReelCombatActionData* Next)
{
    PendingSourceEntry=NAME_None;
    if(!Previous || !Next)return;
    const FName Phase=Previous->GetSourceExitTo(Next->Kind);
    if(Next->FindPhaseIndex(Phase)!=INDEX_NONE)PendingSourceEntry=Phase;
}
FName UReelPartyActionAbility::GetSourceExitTo(EReelPartyAction Next) const
{
    if(!IsActive() || bWaitingForEntry || !ActionData || !ActionData->Steps.IsValidIndex(PhaseIndex) || !Member.IsValid())return NAME_None;
    const auto& Step=ActionData->Steps[PhaseIndex];
    const float Time=PhaseElapsed*FMath::Max(.1f,Step.PlayRate)+Step.MontageStartTime;
    for(const auto& Exit:Step.ActionExits)
        if(Exit.Action==Next && Time>=Exit.FromTime && Time<Exit.UntilTime)return Exit.NextPhase;
    return NAME_None;
}
bool UReelPartyActionAbility::CanYieldTo(EReelPartyAction Kind) const
{
    if (bWaitingForEntry) return false;
    if (IsInAuthoredLift() && (Kind == EReelPartyAction::Dodge || Kind == EReelPartyAction::DashAttack)) return false;
    if(!GetSourceExitTo(Kind).IsNone())return true;
    if (IsActive() && ActionData && ActionData->Steps.IsValidIndex(PhaseIndex))
    {
        const auto& Step = ActionData->Steps[PhaseIndex];
        if (Step.bRecoveryStartsOnLanding && !bPhaseLanded) return false;
        if (Step.bUseExplicitCancelWindows)
        {
            const float Time=PhaseElapsed*FMath::Max(.1f,Step.PlayRate)+Step.MontageStartTime;
            return Step.CancelWindows.ContainsByPredicate([Kind,Time](const FReelPartyCancelWindow& Window)
                {return Window.Action==Kind && Time>=Window.FromTime && Time<Window.UntilTime;});
        }
        if (Step.bUseSourceTiming)
        {
            const float SourceTime = PhaseElapsed * FMath::Max(.1f, Step.PlayRate);
            return SourceTime >= Step.SourceComboOpenTime &&
                (Step.SourceComboCloseTime <= Step.SourceComboOpenTime || SourceTime < Step.SourceComboCloseTime);
        }
    }
    return !IsActive() || (ActionData && ActionData->Steps.IsValidIndex(PhaseIndex) &&
        GetPhaseFraction() >= ActionData->Steps[PhaseIndex].CancelStart);
}
bool UReelPartyActionAbility::IsInAuthoredLift() const
{
    if (!IsActive() || !ActionData || !ActionData->Steps.IsValidIndex(PhaseIndex)) return false;
    const auto& Step = ActionData->Steps[PhaseIndex];
    const auto* Pawn = Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo());
    return Step.bLaunchFromGround && Pawn && Pawn->GetCharacterMovement()->IsFalling();
}
bool UReelPartyActionAbility::HasLocomotionConstraint(FGameplayTag Tag) const
{
    if (!IsActive() || bEnding || !ActionData || !ActionData->Steps.IsValidIndex(PhaseIndex)) return false;
    if (Tag==ReelPartyTags::State_AttackDirectionOnly)
    {
        if (bWaitingForEntry) return GetKind()==EReelPartyAction::DefensiveAssist;
        if (GetKind()==EReelPartyAction::Basic || GetKind()==EReelPartyAction::DashAttack) return true;
    }
    if (bWaitingForEntry) return false;
    const auto& Step=ActionData->Steps[PhaseIndex];
    const float Time=PhaseElapsed*FMath::Max(.1f,Step.PlayRate)+Step.MontageStartTime;
    return Step.StateWindows.ContainsByPredicate([Tag,Time](const auto& Window)
    { return Window.State==Tag && Time>=Window.FromTime && Time<Window.UntilTime; });
}
void UReelPartyActionAbility::Landed()
{
    if (IsActive() && ActionData && ActionData->Steps.IsValidIndex(PhaseIndex) && ActionData->Steps[PhaseIndex].bRecoveryStartsOnLanding)
    {
        Motion.StopVerticalTravel(Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo()));
        PhaseElapsed = 0.f;
        bPhaseLanded = true;
        return;
    }
    if (IsActive() && ActionData && ActionData->Steps.IsValidIndex(PhaseIndex) && ActionData->Steps[PhaseIndex].bCompleteOnLanding)
    {
        Motion.StopVerticalTravel(Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo()));
        bPhaseLanded = true;
        return;
    }
    if (IsInAuthoredLift()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
    else Motion.StopVerticalTravel(Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo()));
}
bool UReelPartyActionAbility::CanSwitchOut() const
{
    if (bWaitingForEntry) return false;
    if (IsActive() && ActionData && ActionData->Steps.IsValidIndex(PhaseIndex))
    {
        const auto& Step=ActionData->Steps[PhaseIndex];
        if (Step.SwitchOpenTime>=0.f)
            return PhaseElapsed*FMath::Max(.1f,Step.PlayRate)+Step.MontageStartTime>=Step.SwitchOpenTime;
    }
    return !IsActive() || (ActionData && (ActionData->bAllowSwitchDuringActive || CanYieldTo(EReelPartyAction::Basic)));
}
void UReelPartyActionAbility::SwitchedOut()
{
    bBuffered = false;
    if (!ActionData) return;
    if (ActionData->SwitchPolicy == EReelSwitchActionPolicy::Cancel) Interrupted();
    else bFinishingOutgoing = ActionData->SwitchPolicy == EReelSwitchActionPolicy::FinishCurrentStep;
}
bool UReelPartyActionAbility::ResolvePerfectDodge(const AActor* Source, uint32 IncomingAttackId)
{
    const FString Key = FString::Printf(TEXT("%s:%u"), *GetPathNameSafe(Source), IncomingAttackId);
    if (!IsActive() || !Member.IsValid() || !Member->HasAuthority() || GetKind() != EReelPartyAction::Dodge ||
        !ActionData || !ActionData->Steps.IsValidIndex(PhaseIndex) ||
        PhaseElapsed*FMath::Max(.1f,ActionData->Steps[PhaseIndex].PlayRate)>ActionData->Steps[PhaseIndex].PerfectDodgeSeconds ||
        !Source || !IncomingAttackId || PerfectDodgedAttacks.Contains(Key)) return false;
    PerfectDodgedAttacks.Add(Key);
    // One time envelope per dodge even when multiple attacks enter the same window.
    const float Delay = PerfectDodgedAttacks.Num()==1 ? Member->BeginDefenseTime(nullptr) : Member->RemainingDefenseDelay();
    Member->OpenDodgeCounter(2.f + Delay);
    return true;
}
void UReelPartyActionAbility::MeleeHit(FGameplayEventData Event)
{
    if (!HasAuthority(&CurrentActivationInfo) || !IsActive() || !Member.IsValid() || !DamageSpec.IsValid() ||
        Event.Instigator != GetAvatarActorFromActorInfo() || !ActionData->Steps.IsValidIndex(PhaseIndex)) return;
    auto* Target = const_cast<AActor*>(Event.Target.Get());
    auto* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target);
    auto* Combat = GetAvatarActorFromActorInfo()->FindComponentByClass<UReelCombatComponent>();
    if (!TargetASC || !Combat || !Combat->IsHitWindowOpen() || TargetASC->HasMatchingGameplayTag(ReelTags::State_Dead)) return;
    FReelPartyHitResolver::Apply(Member.Get(), ActionData, PhaseIndex, ActionInstance, Target,
        DamageSpec, Event.ContextHandle.GetHitResult());
}
void UReelPartyActionAbility::MontageCompleted()
{
    if (!IsActive() || !ActionData || !ActionData->Steps.IsValidIndex(PhaseIndex)) return;
    const auto& Step = ActionData->Steps[PhaseIndex];
    // Source-timed phases finish on their clock, after settling due hits. Montage completion
    // can run earlier in the same frame and must not bypass that ordering or landing recovery.
    if ((Step.bUseSourceTiming && Step.SourceRecoveryEndTime > 0.f) || Step.AutoAdvanceTime > 0.f) return;
    PhaseCompleted();
}
void UReelPartyActionAbility::PhaseCompleted()
{
    if (!IsActive() || bEnding) return;
    const auto& Step = ActionData->Steps[PhaseIndex];
    if (Step.bRecoveryStartsOnLanding && (!bPhaseLanded ||
        PhaseElapsed < Step.SourceRecoveryEndTime / FMath::Max(.1f, Step.PlayRate))) return;
    if (!bFinishingOutgoing && !Step.HeldNextPhase.IsNone())
    {
        const bool bContinue=Step.WantsHeldContinuation(bInputHeld,GetWorld()->GetRealTimeSeconds()-LastInputRealTime,ActionData->RecentClickSeconds);
        const int32 Next=ActionData->FindPhaseIndex(bContinue ? Step.HeldNextPhase : Step.ReleasedNextPhase);
        if (Next!=INDEX_NONE){PhaseIndex=Next;PlayPhase();return;}
    }
    if (!bFinishingOutgoing && !Step.CompletionNextPhase.IsNone())
    {
        const int32 Next=ActionData->FindPhaseIndex(Step.CompletionNextPhase);
        if (Next!=INDEX_NONE){PhaseIndex=Next;PlayPhase();return;}
    }
    if (!bFinishingOutgoing && !ActionData->bUseNamedPhaseGraph && (!IsInputCombo() || ActionData->Steps[PhaseIndex].bContinueWithoutInput) && ActionData->Steps.IsValidIndex(PhaseIndex + 1))
    {
        ++PhaseIndex;
        PlayPhase();
        return;
    }
    EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}
void UReelPartyActionAbility::Interrupted()
{
    if (IsActive() && !bEnding) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}
void UReelPartyActionAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled)
{
    if (bEnding || !IsActive()) return;
    bEnding = true;
    if (auto* Pawn=Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo()))
        Pawn->GetCharacterControl()->ReleaseFacing(this,PhaseToken);
    ClearPhaseStates();
    ReleaseParryPose();
    GetWorld()->GetTimerManager().ClearTimer(EntryBindingTimer);
    GetWorld()->GetTimerManager().ClearTimer(EntryConfirmationTimer);
    GetWorld()->GetTimerManager().ClearTimer(EntryDeadlineTimer);
    bWaitingForEntry = false;
    ParryTarget.Reset();
    SourceAttackTarget.Reset();
    SourceTargetingRuntime.Reset(0.f);
    if (ParryTravel) { ParryTravel->EndTask(); ParryTravel = nullptr; }
    const EReelPartyAction Kind = GetKind();
    if (Kind==EReelPartyAction::Chain)
        UE_LOG(LogTemp,Display,TEXT("Chain ability ended: authority=%d cancelled=%d phase=%d"),HasAuthority(&Activation),bCancelled,PhaseIndex);
    auto* State = Member.Get();
    if (auto* Pawn = Info ? Cast<AReelPartyCharacter>(Info->AvatarActor.Get()) : nullptr)
    {
        if (auto* Camera = UReelCameraComponent::FindCameraComponent(Pawn))
        {
            Camera->ReleaseActionFraming(this, ActionInstance);
        }
        if (Pawn->GetAction() == this)
        {
            if (bCancelled && Kind == EReelPartyAction::DefensiveAssist) Pawn->ClearBufferedCombatInput();
            Pawn->SetAssistApproaching(false);
            Pawn->StopAssistApproachPresentation();
            if (!bCancelled && Kind == EReelPartyAction::Dodge && !Pawn->GetCharacterMovement()->IsFalling()) Pawn->ArmDashAttack(Motion.ShouldSprintAfterDodge());
            if (auto* Combat = Pawn->FindComponentByClass<UReelCombatComponent>()) Combat->EndAttack();
            Pawn->ClearAction(this);
        }
    }
    Motion.Finish(Info ? Cast<AReelPartyCharacter>(Info->AvatarActor.Get()) : nullptr);
    if (Info && Info->AbilitySystemComponent.IsValid())
    {
        auto* ASC = Info->AbilitySystemComponent.Get();
        for (const auto Effect : StateEffects)
        {
            const auto* ActiveEffect = ASC->GetActiveGameplayEffect(Effect);
            // Confirmation may have already retired the predicted handle. A client cannot remove its authoritative replacement.
            if (ActiveEffect && (HasAuthority(&Activation) || ActiveEffect->PredictionKey.IsLocalClientKey()))
                ASC->RemoveActiveGameplayEffect(Effect);
        }
    }
    StateEffects.Reset();
    DamageSpec = FGameplayEffectSpecHandle();
    bBuffered = false;
    ++PhaseToken;
    bPhaseLanded = false;
    OnActionFinished(bCancelled);
    if (!bCancelled && MontageTask && ActiveMontage)
    {
        // RWBY Cancel releases control and Push without stopping the animation. EndTask(false)
        // keeps that visual tail while Super::EndAbility retires the gameplay tasks/effects on time.
        // The Pawn owns only the released montage instance, until locomotion or a new action takes over.
        if (auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
            ASC && ASC->GetAnimatingAbility() == this && ASC->GetCurrentMontage() == ActiveMontage)
        {
            auto* Anim = Info->GetAnimInstance();
            if (auto* Instance = Anim ? Anim->GetActiveInstanceForMontage(ActiveMontage) : nullptr)
            {
                // UE's EndTask removes only the cancellation multicast. Detach the three
                // instance callbacks too, before this instanced ability can be activated again.
                Instance->OnMontageBlendedInEnded.Unbind();
                Instance->OnMontageBlendingOutStarted.Unbind();
                Instance->OnMontageEnded.Unbind();
            }
        }
        DetachPhaseMontageTask();
        if (auto* Pawn = Info ? Cast<AReelPartyCharacter>(Info->AvatarActor.Get()) : nullptr)
            if (!Pawn->GetAction()) Pawn->BeginActionRecovery(ActiveMontage,
                Kind == EReelPartyAction::Dodge && !Pawn->GetCharacterMovement()->IsFalling(),
                ActionData->Steps[PhaseIndex].LocomotionExitTime, ActionData->Steps[PhaseIndex].LocomotionExitBlend);
    }
    Super::EndAbility(Handle, Info, Activation, bReplicate, bCancelled);
    MontageTask = nullptr;
    ClockTask = nullptr;
    ActiveMontage = nullptr;
    if (IsValid(Echo) && !bEchoIndependent) Echo->Destroy();
    Echo = nullptr;
    bEchoIndependent = false;
    if (State && State->HasAuthority())
    {
        if (!bCancelled && (Kind == EReelPartyAction::DefensiveAssist || Kind == EReelPartyAction::EvasiveAssist))
        {
            // Early availability permits buffering; normal completion retains
            // the original full post-recovery response window.
            const auto* Party = State->GetParty();
            State->OpenFollowUp(Party && Party->Definition ? Party->Definition->AssistFollowUpSeconds : 1.5f);
        }
        if (!bCancelled && Kind == EReelPartyAction::Ultimate)
            if (auto* Party = State->GetParty()) Party->AddAssistPoints(1);
        State->OnActionFinished(Kind, bCancelled);
    }
    bEnding = false;
}
void UReelPartyActionAbility::ReleaseParryPose()
{
    if (!bParryPoseHeld) return;
    bParryPoseHeld = false;
    const auto* Pawn = Cast<AReelPartyCharacter>(GetAvatarActorFromActorInfo());
    auto* Anim = Pawn && Pawn->GetMesh() ? Pawn->GetMesh()->GetAnimInstance() : nullptr;
    if (Anim && ActiveMontage && ActionData && ActionData->Steps.IsValidIndex(PhaseIndex))
        Anim->Montage_SetPlayRate(ActiveMontage, ActionData->Steps[PhaseIndex].PlayRate);
}

