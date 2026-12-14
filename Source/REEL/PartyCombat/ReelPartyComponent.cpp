#include "PartyCombat/ReelPartyComponent.h"
#include "Camera/ReelCombatTimeSubsystem.h"
#include "Camera/ReelCombatFeedbackComponent.h"
#include "PartyCombat/ReelPartyPlayerState.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyActionAbility.h"
#include "PartyCombat/ReelDazeComponent.h"
#include "PartyCombat/ReelPartyClock.h"
#include "Combat/ReelTargetingComponent.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Progression/ReelProgressionComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "PartyCombat/ReelPartyPlacement.h"
#include "PartyCombat/ReelTrainingEnemy.h"
#include "PartyCombat/ReelAssistGeometry.h"
#include "AI/ReelRWBYBehaviorData.h"

UReelPartyComponent::UReelPartyComponent()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickInterval = .05f;
}
bool UReelPartyComponent::Initialize(UReelPartyDefinition* InDefinition)
{
    auto* Player = Cast<AReelPartyPlayerState>(GetOwner());
    if (!Player || !Player->HasAuthority() || !InDefinition || !Members.IsEmpty() ||
        InDefinition->Members.IsEmpty() || InDefinition->Members.Num() > 3) return false;
    TSet<FName> Ids;
    for (const UReelPartyMemberDefinition* Data : InDefinition->Members)
    {
        if (!Data || !Data->PawnClass || Data->MemberId.IsNone() || Ids.Contains(Data->MemberId)) return false;
        Ids.Add(Data->MemberId);
    }
    Definition = InDefinition;
    for (UReelPartyMemberDefinition* Data : InDefinition->Members)
    {
        FActorSpawnParameters Parameters;
        Parameters.Owner = Player;
        auto* Member = GetWorld()->SpawnActor<AReelPartyMemberState>(Parameters);
        if (!Member)
        {
            for (AReelPartyMemberState* Created : Members) if (Created) Created->Destroy();
            Members.Reset();
            Definition = nullptr;
            return false;
        }
        Members.Add(Member);
        Member->Initialize(Player, Data);
    }
    CurrentIndex = 0;
    AssistPoints = FMath::Clamp(Definition->MaxAssistPoints, 0, 6);
    Player->GetProgression()->Initialize(nullptr);
    OnRep_Party();
    return true;
}
AReelPartyMemberState* UReelPartyComponent::GetCurrentMember() const
{
    return Members.IsValidIndex(CurrentIndex) ? Members[CurrentIndex].Get() : nullptr;
}
int32 UReelPartyComponent::GetAliveMemberCount() const
{
    int32 Count = 0;
    for (const AReelPartyMemberState* Member : Members) if (Member && Member->IsAlive()) ++Count;
    return Count;
}
AReelPartyCharacter* UReelPartyComponent::PreparePawn(AReelPartyMemberState* Member, APlayerController* Controller, const FTransform& Transform, bool bPlacementValidated, bool bChainRecall)
{
    if (!Member || !Member->Definition || !Member->Definition->PawnClass || !Controller) return nullptr;
    if (bChainRecall && IsValid(Member->Avatar) && Member->Presence==EReelMemberPresence::Retiring)
        Member->Avatar->FinishRetiring();
    if (Member->Avatar) return IsValid(Member->Avatar) &&
        (Member->Avatar->CanReturnToControl() || (bChainRecall && Member->Presence==EReelMemberPresence::Outgoing)) ? Member->Avatar.Get() : nullptr;
    auto* Pawn = GetWorld()->SpawnActorDeferred<AReelPartyCharacter>(Member->Definition->PawnClass, Transform,
        Controller, nullptr, bPlacementValidated ? ESpawnActorCollisionHandlingMethod::AlwaysSpawn :
            ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButDontSpawnIfColliding);
    if (!Pawn) return nullptr;
    if (bPlacementValidated)
        for (const auto& Other : Members)
            if (Other && IsValid(Other->Avatar))
            {
                Pawn->GetCapsuleComponent()->IgnoreActorWhenMoving(Other->Avatar, true);
                Other->Avatar->GetCapsuleComponent()->IgnoreActorWhenMoving(Pawn, true);
            }
    Pawn->SetMember(Member);
    Member->AttachAvatar(Pawn);
    Pawn->FinishSpawning(Transform);
    Member->RefreshContext();
    Pawn->RefreshMemberBinding();
    if (!IsValid(Pawn) || Member->GetASC()->GetAvatarActor() != Pawn)
    {
        if (IsValid(Pawn)) Pawn->Destroy();
        return nullptr;
    }
    return Pawn;
}
bool UReelPartyComponent::FindSwitchPlacement(const AReelPartyCharacter* Previous, const AReelPartyMemberState* Next, FTransform& Transform) const
{
    const auto* Incoming = Next && Next->Definition && Next->Definition->PawnClass ?
        Next->Definition->PawnClass->GetDefaultObject<AReelPartyCharacter>() : nullptr;
    if (!Previous || !Incoming || !GetWorld()) return false;
    const auto* Capsule = Incoming->GetCapsuleComponent();
    const auto* Movement = Previous->GetCharacterMovement();
    const float Half = Capsule->GetScaledCapsuleHalfHeight();
    const float Radius = Capsule->GetScaledCapsuleRadius();
    const bool bGrounded = Movement->IsMovingOnGround();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ReelPartyEntry), false);
    for (const auto& Member : Members) if (Member && IsValid(Member->Avatar)) Query.AddIgnoredActor(Member->Avatar);
    const FCollisionResponseParams Responses(Capsule->GetCollisionResponseToChannels());
    const ECollisionChannel Channel = Capsule->GetCollisionObjectType();
    const FCollisionShape Shape = FCollisionShape::MakeCapsule(Radius, Half);
    const FVector SourceCenter = Previous->GetActorLocation() +
        FVector(0, 0, Half - Previous->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.f);
    return FReelPartyPlacement::Find(Previous->GetActorTransform(), Previous->GetCapsuleComponent()->GetScaledCapsuleHalfHeight(),
        Half, Radius, [&](FVector& Point)
        {
            if (Point.Z - Half <= GetWorld()->GetWorldSettings()->KillZ) return false;
            if (bGrounded)
            {
                FHitResult Floor;
                const FVector Feet = Point - FVector(0, 0, Half);
                if (!GetWorld()->LineTraceSingleByChannel(Floor, Feet + FVector(0, 0, Movement->MaxStepHeight + 5.f),
                    Feet - FVector(0, 0, Movement->MaxStepHeight + 5.f), Channel, Query, Responses) || !Movement->IsWalkable(Floor)) return false;
                Point.Z = Floor.ImpactPoint.Z + Half + 2.f;
            }
            if (GetWorld()->OverlapBlockingTestByChannel(Point, FQuat::Identity, Channel, Shape, Query, Responses)) return false;
            FHitResult Path;
            return !GetWorld()->SweepSingleByChannel(Path, SourceCenter, Point, FQuat::Identity, Channel, Shape, Query, Responses);
        }, Transform);
}
bool UReelPartyComponent::SpawnInitial(APlayerController* Controller, const FTransform& Transform)
{
    if (!GetOwner()->HasAuthority() || !Controller || Controller->GetPawn()) return false;
    auto* Member = GetCurrentMember();
    auto* Pawn = PreparePawn(Member, Controller, Transform);
    if (!Pawn) return false;
    Member->SetPresence(EReelMemberPresence::Controlled);
    Controller->Possess(Pawn);
    if (Controller->GetPawn() != Pawn)
    {
        Pawn->FinishRetiring();
        return false;
    }
    ++ControlRevision;
    if (auto* Player = Cast<AReelPartyPlayerState>(GetOwner())) Player->SetSelectedCharacter(CurrentIndex, Member->Definition->MemberId);
    OnRep_Party();
    return true;
}
bool UReelPartyComponent::SwitchTo(int32 Index, EReelPartySwitchReason Reason, uint32 OpportunityId)
{
    if (!GetOwner()->HasAuthority() || bSwitchInProgress || !Members.IsValidIndex(Index) || Index == CurrentIndex) return false;
    auto* Player = Cast<AReelPartyPlayerState>(GetOwner());
    auto* Controller = Player ? Cast<APlayerController>(Player->GetOwner()) : nullptr;
    auto* Previous = GetCurrentMember();
    auto* Next = Members[Index].Get();
    auto* PreviousPawn = Previous ? Previous->Avatar.Get() : nullptr;
    if (!Controller || !Next || !Next->IsAlive() || !PreviousPawn || Controller->GetPawn() != PreviousPawn) return false;
    // A confirmed chain/assist is a server-owned interruption. Requiring the old
    // attack's ordinary cancel window can deadlock a time-slowed chain selection.
    if (Previous->IsAlive() && !PreviousPawn->CanSwitchOut(Reason != EReelPartySwitchReason::Normal)) return false;
    if (ChainSession.bExecuting) return false;
    if (Reason == EReelPartySwitchReason::PerfectAssist || Reason == EReelPartySwitchReason::QuickAssist)
    {
        if (!IsAssistAvailableFor(Index, OpportunityId)) return false;
    }
    auto* Daze = ChainSession.Target ? ChainSession.Target->FindComponentByClass<UReelDazeComponent>() : nullptr;
    if (Reason == EReelPartySwitchReason::Chain && (!ChainSession.bSelecting || !Daze ||
        ReelPartyServerTime(GetWorld()) >= ChainSession.SelectionDeadline ||
        Daze->GetStunCycle() != ChainSession.StunCycle || !GetChainCandidates().Contains(Index))) return false;

    EReelPartyAction Incoming = EReelPartyAction::Basic;
    if (Reason == EReelPartySwitchReason::QuickAssist) Incoming = EReelPartyAction::QuickAssist;
    if (Reason == EReelPartySwitchReason::PerfectAssist)
        Incoming = Next->Definition->AssistType == EReelAssistType::Defensive ? EReelPartyAction::DefensiveAssist : EReelPartyAction::EvasiveAssist;
    if (Reason == EReelPartySwitchReason::Chain) Incoming = EReelPartyAction::Chain;
    if (Reason != EReelPartySwitchReason::Normal)
    {
        const auto* Action = Next->Definition->FindAction(Incoming);
        FString Error;
        if (!Action || !Action->Validate(Error) || !Next->FindActionSpec(Incoming).IsValid()) return false;
    }

    TGuardValue<bool> Guard(bSwitchInProgress, true);
    const bool bCreated = Next->Avatar == nullptr || (Reason==EReelPartySwitchReason::Chain && Next->Presence==EReelMemberPresence::Retiring);
    FTransform Transform;
    if (!FindSwitchPlacement(PreviousPawn, Next, Transform)) return false;
    const bool bWasFalling = PreviousPawn->GetCharacterMovement()->IsFalling();
    const bool bPresentHandoff = ReelUsesHandoffPresentation(Reason);
    const FRotator HandoffRotation = Controller->GetControlRotation();
    if (bPresentHandoff) Transform.SetRotation(FRotator(0.f, HandoffRotation.Yaw, 0.f).Quaternion());
    const FTransform EntryDestination = Transform;
    // Video 2 uses controller yaw, not the old character's facing. Keep the
    // destination on the original footprint so repeated switches cannot drift.
    FVector RearPoint = Transform.GetLocation();
    // Evasive assist must dodge at the threatened footprint immediately. A generic
    // 6 m rear-entry sprint used to consume the vision window before its pose began.
    // Chain's source SwitchIn_Attack already IS its entry attack. A generic
    // rear sprint adds a second entry and can cancel the attack on arrival error.
    const bool bHasRearEntry = Incoming != EReelPartyAction::Chain && Incoming != EReelPartyAction::EvasiveAssist && bPresentHandoff && !bWasFalling && Next->Definition->EntryDistance > 0.f &&
        PreviousPawn->FindHandoffPoint(EntryDestination.GetLocation(), HandoffRotation.Yaw,
            Next->Definition->EntryDistance, RearPoint, Next->Definition->PawnClass->GetDefaultObject<AReelPartyCharacter>());
    if (bHasRearEntry)
    {
        Transform.SetLocation(RearPoint);
    }
    const FVector PreviousVelocity = PreviousPawn->GetCharacterMovement()->Velocity;
    auto* NextPawn = PreparePawn(Next, Controller, Transform, true, Reason==EReelPartySwitchReason::Chain);
    if (!NextPawn) return false;
    const FTransform OldNextTransform = NextPawn->GetActorTransform();
    const FVector OldNextVelocity = NextPawn->GetCharacterMovement()->Velocity;
    const EMovementMode OldNextMode = NextPawn->GetCharacterMovement()->MovementMode;
    if (!bCreated && !NextPawn->SetActorTransform(Transform, false, nullptr, ETeleportType::TeleportPhysics)) return false;
    const int32 OldIndex = CurrentIndex;
    const EReelMemberPresence OldNextPresence = Next->Presence;
    Previous->GetASC()->ClearInput();
    Next->GetASC()->ClearInput();
    CurrentIndex = Index;
    Next->SetPresence(EReelMemberPresence::Controlled);
    NextPawn->SetCameraEntry(bHasRearEntry && Incoming != EReelPartyAction::DefensiveAssist, EntryDestination.GetLocation());
    Controller->Possess(NextPawn);
    Controller->SetControlRotation(HandoffRotation);
    Controller->ClientSetRotation(HandoffRotation, true);
    bool bActivated = Controller->GetPawn() == NextPawn;
    if (bActivated)
    {
        // Cancel the reusable outgoing action only after possession protects this Pawn
        // from its old retirement callback. Its movement tasks must not drive new control.
        if (auto* Action = NextPawn->GetAction()) Action->CancelAbility(Action->GetCurrentAbilitySpecHandle(),
            Action->GetCurrentActorInfo(), Action->GetCurrentActivationInfo(), true);
        NextPawn->RefreshMemberBinding();
        NextPawn->ClearBufferedCombatInput();
        NextPawn->ConsumeMovementInputVector();
        auto* Movement = NextPawn->GetCharacterMovement();
        Movement->StopMovementImmediately();
        Movement->SetMovementMode(bWasFalling ? MOVE_Falling : MOVE_Walking);
        Movement->Velocity = bWasFalling || Reason==EReelPartySwitchReason::Normal ? PreviousVelocity : FVector::ZeroVector;
        if (PreviousPawn->IsInMainWorld()) NextPawn->SetCityRunning(PreviousPawn->IsCityRunning());
        NextPawn->ForceNetUpdate();
    }
    if (bActivated && Reason != EReelPartySwitchReason::Normal)
    {
        bActivated = Next->ActivateAction(Incoming, true);
        const auto* Spec = Next->GetASC()->FindAbilitySpecFromHandle(Next->FindActionSpec(Incoming));
        bActivated = bActivated && Spec && Spec->IsActive();
    }
    if (!bActivated)
    {
        CurrentIndex = OldIndex;
        NextPawn->SetCameraEntry(false, NextPawn->GetActorLocation());
        Next->GetASC()->CancelAllAbilities();
        Next->SetPresence(OldNextPresence);
        Controller->Possess(PreviousPawn);
        Previous->SetPresence(EReelMemberPresence::Controlled);
        if (bCreated) NextPawn->FinishRetiring();
        else
        {
            NextPawn->SetActorTransform(OldNextTransform, false, nullptr, ETeleportType::TeleportPhysics);
            NextPawn->GetCharacterMovement()->SetMovementMode(OldNextMode);
            NextPawn->GetCharacterMovement()->Velocity = OldNextVelocity;
            if (!NextPawn->GetAction()) NextPawn->FinishRetiring();
        }
        OnRep_Party();
        return false;
    }

    // Nothing that can fail remains before resource/selection commit.
    ++ControlRevision;
    AActor* ParrySource = nullptr;
    uint32 ParryAttackId = 0;
    if (Reason == EReelPartySwitchReason::PerfectAssist)
    {
        AssistPoints -= GetAssistCost(Index);
        AActor* Attacker = AssistOpportunity.Source;
        auto* AttackerDaze = Attacker ? Attacker->FindComponentByClass<UReelDazeComponent>() : nullptr;
        if (Next->Definition->AssistType == EReelAssistType::Defensive)
        {
            // The request reserves this attack's window. Resolve only after actual arrival.
            ParrySource = Attacker;
            ParryAttackId = AssistOpportunity.AttackId;
        }
        else if (AttackerDaze)
        {
            // Target-local time dilation is replicated; never pause another player's world.
            // Player_AidAttackWitchTime.DurationTime from the fresh source config.
            AttackerDaze->ApplyExtremeVision(.2f, 2.5f);
            FReelCombatFeedbackMessage Feedback;
            Feedback.Player=Controller; Feedback.Source=NextPawn; Feedback.Target=Attacker;
            Feedback.Kind=EReelCombatFeedback::EvasiveAssist; Feedback.Action=ControlRevision;
            Feedback.AttackerHitStop=0.f; Feedback.VictimHitStop=0.f;
            Next->ConfirmAssistFeedback(Feedback);
        }
    }
    AssistOpportunity = FReelAssistOpportunity();
    if (Reason == EReelPartySwitchReason::Chain)
    {
        Daze->ConsumeStep(Next, GetAliveMemberCount());
        UE_LOG(LogTemp,Display,TEXT("Chain selection committed: member=%s genericRearEntry=%d"),*GetNameSafe(Next),bHasRearEntry);
        ChainSession.bSelecting = false;
        ChainSession.bExecuting = true;
        bChainHitConfirmed = false;
    }
    Player->SetSelectedCharacter(CurrentIndex, Next->Definition->MemberId);
    PreviousPawn->GetCapsuleComponent()->IgnoreActorWhenMoving(NextPawn, true);
    NextPawn->GetCapsuleComponent()->IgnoreActorWhenMoving(PreviousPawn, true);
    // Lock follows the player across possession. Never resurrect an old reserve lock.
    if (auto* IncomingTargeting=NextPawn->FindComponentByClass<UReelTargetingComponent>())
    {
        const auto* OldTargeting=PreviousPawn->FindComponentByClass<UReelTargetingComponent>();
        IncomingTargeting->ServerSetTarget(OldTargeting ? OldTargeting->GetTarget() : nullptr);
    }
    if (Previous->IsAlive()) PreviousPawn->BeginOutgoing(HandoffRotation.Yaw,!PreviousPawn->IsInMainWorld());
    else PreviousPawn->FinishRetiring();
    NextPawn->RefreshMemberBinding();
    if (Reason==EReelPartySwitchReason::Normal) NextPawn->StartNormalEntryPresentation();
    OnRep_Party();
    if (ParrySource)
        if (auto* Action = NextPawn->GetAction()) Action->BeginParryEntry(ParrySource, ParryAttackId);
    if (!ParrySource)
    {
        if (!bHasRearEntry || !Next->StartHandoff(EntryDestination, false))
        {
            // A blocked rear path never rejects an otherwise valid switch.
            // Both endpoints were validated before possession; no attack is
            // allowed to remain indefinitely waiting for an entry signal.
            if (bHasRearEntry) NextPawn->SetActorTransform(EntryDestination, false, nullptr, ETeleportType::TeleportPhysics);
            NextPawn->FinishCameraEntry(false);
        }
    }
    return true;
}
int32 UReelPartyComponent::FindRelativeMember(int32 Direction) const
{
    if (Members.Num() < 2) return INDEX_NONE;
    const auto Candidates = ChainSession.bSelecting ? GetChainCandidates() : TArray<int32>();
    for (int32 Offset = 1; Offset < Members.Num(); ++Offset)
    {
        const int32 Index = (CurrentIndex + (Direction < 0 ? -Offset : Offset) + Members.Num()) % Members.Num();
        if (Members[Index] && Members[Index]->IsAlive() && (!ChainSession.bSelecting || Candidates.Contains(Index))) return Index;
    }
    return INDEX_NONE;
}
void UReelPartyComponent::RequestSwitch(int32 Direction)
{
    const int32 Index = FindRelativeMember(Direction);
    if (Index != INDEX_NONE) ServerRequestSwitch(Index, ControlRevision, ++NextRequestId, AssistOpportunity.Id, ChainSession.Id);
}
void UReelPartyComponent::RequestChainChoice(bool bRight)
{
    if (ChainSession.bSelecting) ServerChainChoice(bRight, ChainSession.Id, ControlRevision);
}
void UReelPartyComponent::ServerChainChoice_Implementation(bool bRight, uint32 SessionId, uint32 ExpectedRevision)
{
    if (!ChainSession.bSelecting || SessionId != ChainSession.Id || ExpectedRevision != ControlRevision ||
        ReelPartyServerTime(GetWorld()) >= ChainSession.SelectionDeadline) return;
    const int32 Index = bRight ? ChainSession.RightCandidate : ChainSession.LeftCandidate;
    if (Index != INDEX_NONE) SwitchTo(Index, EReelPartySwitchReason::Chain);
}
void UReelPartyComponent::ServerRequestSwitch_Implementation(int32 Index, uint32 ExpectedRevision, uint32 RequestId, uint32 OpportunityId, uint32 SessionId)
{
    if (static_cast<int32>(RequestId - LastServerRequestId) <= 0) return;
    LastServerRequestId = RequestId;
    if (ExpectedRevision != ControlRevision) return;
    EReelPartySwitchReason Reason = EReelPartySwitchReason::Normal;
    if (ChainSession.bSelecting)
    {
        if (SessionId != ChainSession.Id) return;
        Reason = EReelPartySwitchReason::Chain;
    }
    else if (IsAssistAvailableFor(Index, OpportunityId))
    {
        Reason = AssistOpportunity.bPerfect ? EReelPartySwitchReason::PerfectAssist : EReelPartySwitchReason::QuickAssist;
    }
    SwitchTo(Index, Reason, OpportunityId);
}
void UReelPartyComponent::RequestCancelChain() { ServerCancelChain(ChainSession.Id); }
void UReelPartyComponent::ServerCancelChain_Implementation(uint32 SessionId)
{
    if (ChainSession.bSelecting && ChainSession.Id == SessionId) EndChain();
}
void UReelPartyComponent::AddAssistPoints(int32 Amount)
{
    if (!GetOwner()->HasAuthority() || !Definition) return;
    AssistPoints = FMath::Clamp(AssistPoints + Amount, 0, FMath::Clamp(Definition->MaxAssistPoints, 0, 6));
    OnRep_Party();
}
bool UReelPartyComponent::OpenAssistOpportunity(AActor* Source, uint32 AttackId, float Seconds, bool bPerfect, bool bParryable, int32 Cost)
{
    if (!GetOwner()->HasAuthority() || !IsValid(Source) || !GetCurrentMember() || !GetCurrentMember()->IsAlive() || Seconds <= 0.f) return false;
    if (bPerfect && bParryable && !IsWithinAssistPursuit(Source)) return false;
    if (GetCurrentMember()->Avatar && GetCurrentMember()->Avatar->GetAction() &&
        GetCurrentMember()->Avatar->GetAction()->GetKind() == EReelPartyAction::DefensiveAssist) return false;
    if (bPerfect && AssistOpportunity.bPerfect && IsValid(AssistOpportunity.Source) &&
        AssistOpportunity.Source != Source && AssistOpportunity.ControlRevision == ControlRevision &&
        AssistOpportunity.ExpiresAt > ReelPartyServerTime(GetWorld()) && IsWithinAssistPursuit(AssistOpportunity.Source))
    {
        // Keep one offered attack stable while multiple enemies refresh their windows.
        return false;
    }
    if (AssistOpportunity.Source == Source && AssistOpportunity.AttackId == AttackId &&
        AssistOpportunity.ControlRevision == ControlRevision && AssistOpportunity.bPerfect == bPerfect &&
        AssistOpportunity.bParryable == bParryable)
    {
        // Refreshing range eligibility must not invalidate a request already in transit to the server.
        AssistOpportunity.ExpiresAt = ReelPartyServerTime(GetWorld()) + Seconds;
        return true;
    }
    AssistOpportunity.Id = ++NextOpportunityId;
    AssistOpportunity.Source = Source;
    AssistOpportunity.AttackId = AttackId;
    AssistOpportunity.ExpiresAt = ReelPartyServerTime(GetWorld()) + Seconds;
    AssistOpportunity.Cost = FMath::Clamp(Cost, 1, 6);
    AssistOpportunity.bPerfect = bPerfect;
    AssistOpportunity.bParryable = bParryable;
    AssistOpportunity.ControlRevision = ControlRevision;
    OnRep_Party();
    return true;
}
bool UReelPartyComponent::IsAssistAvailableFor(int32 Index, uint32 Id) const
{
    if (!Id || Id != AssistOpportunity.Id || AssistOpportunity.ControlRevision != ControlRevision ||
        !IsValid(AssistOpportunity.Source) || AssistOpportunity.ExpiresAt <= ReelPartyServerTime(GetWorld()) ||
        !Members.IsValidIndex(Index) || Index == CurrentIndex || !Members[Index] || !Members[Index]->IsAlive()) return false;
    if (!AssistOpportunity.bPerfect) return true;
    if (AssistPoints < GetAssistCost(Index) || !Members[Index]->Definition) return false;
    return Members[Index]->Definition->AssistType == EReelAssistType::Evasive ||
        (AssistOpportunity.bParryable && IsWithinAssistPursuit(AssistOpportunity.Source));
}
bool UReelPartyComponent::IsWithinAssistPursuit(const AActor* Source) const
{
    const auto* Enemy = Cast<AReelTrainingEnemy>(Source);
    const auto* Behavior = Enemy && Enemy->Definition ? Enemy->Definition->Behavior.Get() : nullptr;
    const auto* Current = GetCurrentMember();
    const auto* Pawn = Current ? Current->Avatar.Get() : nullptr;
    return Behavior && Pawn && FReelAssistGeometry::IsWithinPursuit(
        FVector::DistSquared2D(Pawn->GetActorLocation(), Source->GetActorLocation()), Behavior->DetectionRadius);
}
void UReelPartyComponent::CloseAssistOpportunity(const AActor* Source, uint32 AttackId)
{
    if (!GetOwner()->HasAuthority() || AssistOpportunity.Source != Source || AssistOpportunity.AttackId != AttackId) return;
    AssistOpportunity = FReelAssistOpportunity();
    OnRep_Party();
}
int32 UReelPartyComponent::GetAssistCost(int32 Index) const
{
    const auto* Member = Members.IsValidIndex(Index) ? Members[Index].Get() : nullptr;
    const float Multiplier = Member && Member->Definition ? Member->Definition->AssistCostMultiplier : 1.f;
    return FMath::Clamp(FMath::CeilToInt(AssistOpportunity.Cost * Multiplier), 1, 6);
}
bool UReelPartyComponent::TryStartChain(UReelDazeComponent* Target, AReelPartyMemberState* TriggerMember, uint32 TriggerAction)
{
    if (!GetOwner()->HasAuthority() || !Target || ChainSession.bSelecting || ChainSession.bExecuting ||
        !TriggerMember || TriggerMember->GetParty() != this || !Target->TryReserve(this, TriggerMember, TriggerAction)) return false;
    ChainSession.Id = ++NextSessionId;
    ChainSession.Target = Target->GetOwner();
    ChainSession.StunCycle = Target->GetStunCycle();
    bChainHitConfirmed = false;
    OpenChainSelection();
    return ChainSession.bSelecting;
}
TArray<int32> UReelPartyComponent::GetChainCandidates() const
{
    TArray<int32> Result;
    const auto* Daze = IsValid(ChainSession.Target) ? ChainSession.Target->FindComponentByClass<UReelDazeComponent>() : nullptr;
    if (!Daze || Daze->GetStunCycle() != ChainSession.StunCycle) return Result;
    for (int32 Index = 0; Index < Members.Num(); ++Index)
    {
        const auto* Member = Members[Index].Get();
        // A living reserve may still be finishing its exit presentation. Chain
        // recall owns that interruption; a cosmetic retirement is not eligibility.
        if (Index != CurrentIndex && Daze->CanUseMember(Member, GetAliveMemberCount()) &&
            Member->Definition->FindAction(EReelPartyAction::Chain)) Result.Add(Index);
    }
    return Result;
}
void UReelPartyComponent::OpenChainSelection()
{
    // Every prompt has its own token, so a delayed double-click cannot select in a later prompt.
    ChainSession.Id = ++NextSessionId;
    ChainSession.bExecuting = false;
    ChainSession.bSelecting = true;
    ChainSession.SelectionDuration = FMath::Max(.1f, Definition ? Definition->ChainSelectionSeconds : 3.f);
    ChainSession.SelectionDeadline = ReelPartyServerTime(GetWorld()) + ChainSession.SelectionDuration;
    const auto Candidates = GetChainCandidates();
    ChainSession.LeftCandidate = Candidates.IsValidIndex(0) ? Candidates[0] : INDEX_NONE;
    ChainSession.RightCandidate = Candidates.IsValidIndex(1) ? Candidates[1] : INDEX_NONE;
    if (Candidates.IsEmpty()) EndChain();
    else OnRep_Party();
}
void UReelPartyComponent::ConfirmChainHit(UReelDazeComponent* Target, AReelPartyMemberState* Member, uint32 ActionId)
{
    if (!GetOwner()->HasAuthority() || !ChainSession.bExecuting || GetCurrentMember() != Member || !Target ||
        ChainSession.Target != Target->GetOwner() || ChainSession.StunCycle != Target->GetStunCycle()) return;
    const auto* Action = Member->Avatar ? Member->Avatar->GetAction() : nullptr;
    if (Action && Action->GetKind() == EReelPartyAction::Chain && Action->GetActionInstance() == ActionId)
        bChainHitConfirmed = true;
}
void UReelPartyComponent::OnChainActionFinished(AReelPartyMemberState* Member)
{
    if (!GetOwner()->HasAuthority() || bSwitchInProgress || !ChainSession.bExecuting || GetCurrentMember() != Member) return;
    AddAssistPoints(1);
    const bool bContinue = bChainHitConfirmed;
    bChainHitConfirmed = false;
    if (bContinue) OpenChainSelection();
    else EndChain();
}
void UReelPartyComponent::EndChain()
{
    if (!GetOwner()->HasAuthority()) return;
    if (auto* Target = IsValid(ChainSession.Target) ? ChainSession.Target->FindComponentByClass<UReelDazeComponent>() : nullptr) Target->Release(this);
    ChainSession = FReelChainSession();
    bChainHitConfirmed = false;
    OnRep_Party();
}
void UReelPartyComponent::MemberDied(AReelPartyMemberState* Member)
{
    if (!GetOwner()->HasAuthority()) return;
    AssistOpportunity = FReelAssistOpportunity();
    EndChain();
    if (GetCurrentMember() == Member)
    {
        GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
        {
            const int32 Next = FindRelativeMember(1);
            if (Next != INDEX_NONE) SwitchTo(Next, EReelPartySwitchReason::Normal);
        }));
    }
    OnRep_Party();
}
void UReelPartyComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* Tick)
{
    Super::TickComponent(DeltaTime, TickType, Tick);
    if (!GetOwner()->HasAuthority()) return;
    const float Now = ReelPartyServerTime(GetWorld());
    if (AssistOpportunity.Id && (Now >= AssistOpportunity.ExpiresAt || !IsValid(AssistOpportunity.Source)))
    {
        AssistOpportunity = FReelAssistOpportunity();
        OnRep_Party();
    }
    if ((ChainSession.bSelecting || ChainSession.bExecuting) && !IsValid(ChainSession.Target)) EndChain();
    if (ChainSession.bSelecting && (Now >= ChainSession.SelectionDeadline || GetChainCandidates().IsEmpty())) EndChain();
}
void UReelPartyComponent::OnRep_Party()
{
    if (GetWorld() && GetWorld()->IsGameWorld())
        GetWorld()->GetSubsystem<UReelCombatTimeSubsystem>()->SetSelection(this, ChainSession.bSelecting,
            IsValid(ChainSession.Target) ? ChainSession.Target->GetActorLocation() : FVector::ZeroVector);
    if (auto* Member = GetCurrentMember()) Member->RefreshContext();
    OnPartyChanged.Broadcast();
    if (auto* Player = Cast<AReelPartyPlayerState>(GetOwner())) Player->OnCharacterChanged.Broadcast();
    if (GetOwner()->HasAuthority()) GetOwner()->ForceNetUpdate();
}
void UReelPartyComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass, Definition);
    DOREPLIFETIME(ThisClass, Members);
    DOREPLIFETIME(ThisClass, CurrentIndex);
    DOREPLIFETIME(ThisClass, AssistPoints);
    DOREPLIFETIME(ThisClass, HitCount);
    DOREPLIFETIME(ThisClass, LastHitTime);
    DOREPLIFETIME(ThisClass, ControlRevision);
    DOREPLIFETIME(ThisClass, AssistOpportunity);
    DOREPLIFETIME(ThisClass, ChainSession);
}
void UReelPartyComponent::RegisterConfirmedHit()
{
    if (!GetOwner()->HasAuthority()) return;
    const double Now = ReelPartyServerTime(GetWorld());
    HitCount = Now - LastHitTime > 3. ? 1 : HitCount + 1;
    LastHitTime = Now;
    GetOwner()->ForceNetUpdate();
}
void UReelPartyComponent::ResetForWorldTravel()
{
    if (!GetOwner()->HasAuthority()) return;
    EndChain();
    for (AReelPartyMemberState* Member : Members) if (IsValid(Member)) Member->Destroy();
    Members.Reset();
    Definition = nullptr;
    CurrentIndex = INDEX_NONE;
    AssistPoints = 6;
    HitCount = 0;
    LastHitTime = -100.;
    AssistOpportunity = FReelAssistOpportunity();
    ++ControlRevision;
    bSwitchInProgress = false;
}

void UReelPartyComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (GetOwner()->HasAuthority())
    {
        EndChain();
        for (AReelPartyMemberState* Member : Members) if (IsValid(Member)) Member->Destroy();
        Members.Reset();
    }
    Super::EndPlay(Reason);
}
