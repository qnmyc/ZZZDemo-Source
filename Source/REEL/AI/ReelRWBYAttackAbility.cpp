#include "AI/ReelRWBYAttackAbility.h"
#include "AI/ReelRWBYBehaviorData.h"
#include "AI/ReelRWBYAIController.h"
#include "AI/ReelEnemyProjectile.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimMontage.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystem/ReelDamageExecution.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyComponent.h"
#include "PartyCombat/ReelCombatEffectContext.h"
#include "PartyCombat/ReelDazeComponent.h"
#include "PartyCombat/ReelTrainingEnemy.h"
#include "PartyCombat/ReelPartyTags.h"
#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "Abilities/Tasks/AbilityTask_WaitGameplayEvent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "Engine/World.h"
#include "EngineUtils.h"

UReelEnemyActionClock::UReelEnemyActionClock() { bTickingTask = true; }
UReelEnemyActionClock* UReelEnemyActionClock::Start(UReelRWBYAttackAbility* Ability)
{
    return NewAbilityTask<UReelEnemyActionClock>(Ability);
}
void UReelEnemyActionClock::TickTask(float DeltaTime)
{
    Super::TickTask(DeltaTime);
    if (auto* Action = Cast<UReelRWBYAttackAbility>(Ability)) Action->Advance(DeltaTime); // Enemy ASC component already receives its owning Pawn time scale.
}
UReelRWBYAttackAbility::UReelRWBYAttackAbility()
{
    NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
    SetAssetTags(FGameplayTagContainer(ReelTags::Ability_Attack_Light));
    ActivationOwnedTags.AddTag(ReelTags::State_Attacking);
    ActivationBlockedTags.AddTag(ReelTags::State_Attacking);
    ActivationBlockedTags.AddTag(ReelTags::State_Dead);
    ActivationBlockedTags.AddTag(ReelTags::State_Stunned);
    ActivationBlockedTags.AddTag(ReelPartyTags::State_EnemyHitReaction);
}
void UReelRWBYAttackAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
    const auto* Spec = Info->AbilitySystemComponent->FindAbilitySpecFromHandle(Handle);
    Data = Spec ? Cast<UReelRWBYAttackData>(Spec->SourceObject.Get()) : nullptr;
    auto* Pawn = Cast<APawn>(GetAvatarActorFromActorInfo());
    auto* AI = Pawn ? Cast<AReelRWBYAIController>(Pawn->GetController()) : nullptr;
    Target = AI ? AI->GetCombatTarget() : nullptr;
    if (!Data || Data->Phases.IsEmpty() || !Target.IsValid() || !CommitAbility(Handle, Info, Activation))
    {
        EndAbility(Handle, Info, Activation, true, true);
        return;
    }
    // Per-ability serial combined with source actor identity; never zero for perfect dodge matching.
    AttackId = CastChecked<AReelTrainingEnemy>(Pawn)->NextAttackSerial();
    auto* ParryEvent = UAbilityTask_WaitGameplayEvent::WaitGameplayEvent(this, ReelPartyTags::Event_AttackParried, nullptr, false, true);
    ParryEvent->EventReceived.AddDynamic(this, &ThisClass::OnParried);
    ParryEvent->ReadyForActivation();
    PhaseIndex = 0;
    AI->StopMovement();
    AI->ClearFocus(EAIFocusPriority::Gameplay);
    Pawn->SetActorRotation((Target->GetActorLocation() - Pawn->GetActorLocation()).GetSafeNormal2D().Rotation());
    TargetPoint = Target->GetActorLocation();
    StartPhase();
    if (IsActive()) UReelEnemyActionClock::Start(this)->ReadyForActivation();
}
void UReelRWBYAttackAbility::OnParried(FGameplayEventData Event)
{
    const auto* Context = Event.ContextHandle.Get();
    if (!IsActive() || !HasAuthority(&CurrentActivationInfo) || Event.Target != GetAvatarActorFromActorInfo() ||
        !Context || Context->GetScriptStruct() != FReelCombatEffectContext::StaticStruct()) return;
    // A delayed assist must never interrupt a newer attack from the same enemy.
    if (static_cast<const FReelCombatEffectContext*>(Context)->ActionInstance != AttackId) return;
    CancelAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true);
}
void UReelRWBYAttackAbility::StartPhase()
{
    SetParryWindow(false);
    if (!Data->Phases.IsValidIndex(PhaseIndex))
    {
        EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
        return;
    }
    if (MoveTask) { MoveTask->EndTask(); MoveTask = nullptr; }
    auto* ASC = GetAbilitySystemComponentFromActorInfo();
    if (bAppliedInvulnerability)
    {
        ASC->RemoveLooseGameplayTag(ReelTags::State_Invulnerable, 1, EGameplayTagReplicationState::TagOnly);
        bAppliedInvulnerability = false;
    }
    const auto& Phase = Data->Phases[PhaseIndex];
    Elapsed = 0.f;
    ContinuousContacts.Reset();SourceAnchors.Reset();
    bParryWindowClosedByContact = false;
    PhaseStartPosition = GetAvatarActorFromActorInfo()->GetActorLocation();
    // REEL permits parries throughout pursuit range, including the source's near branch.
    // Keep the authored timing/contact window, but no source minimum-distance gate.
    if (auto* Enemy = Cast<AReelTrainingEnemy>(GetAvatarActorFromActorInfo())) Enemy->SetBurrowed(Phase.bBurrow);
    NextHit = 0;
    if (Phase.Montage) ASC->PlayMontage(this, CurrentActivationInfo, Phase.Montage, FMath::Max(.1f,Phase.PlayRate));
    if (Phase.bBurrow)
    {
        ASC->AddLooseGameplayTag(ReelTags::State_Invulnerable, 1, EGameplayTagReplicationState::TagOnly);
        bAppliedInvulnerability = true;
    }
    if (Phase.bTelegraph && Phase.ParryWindow.X < 0. && Phase.SourceParryWindows.IsEmpty())
    {
        // Only the threatened player's party receives an opportunity; other players continue normally.
        auto* Pawn = Cast<AReelPartyCharacter>(Target.Get());
        if (auto* Member = Pawn ? Pawn->GetMember() : nullptr)
            if (auto* Party = Member->GetParty())
                Party->OpenAssistOpportunity(GetAvatarActorFromActorInfo(), AttackId,
                    FMath::Max(.05f, Phase.HitTimes.IsEmpty() ? Phase.Duration : Phase.HitTimes[0]), true, false, 1);
    }
    if (!FMath::IsNearlyZero(Phase.MoveSpeed) && (!Phase.Montage || !Phase.Montage->HasRootMotion()))
    {
        MoveTask = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(this, TEXT("EnemyTravel"),
            GetAvatarActorFromActorInfo()->GetActorForwardVector(), Phase.MoveSpeed,
            FMath::Max(.01f, Phase.MoveSeconds), false, nullptr,
            ERootMotionFinishVelocityMode::ClampVelocity, FVector::ZeroVector, 0.f, true);
        MoveTask->ReadyForActivation();
    }
    UpdateParryWindow();
    OnEnemyPhaseStarted(PhaseIndex);
}
void UReelRWBYAttackAbility::SetParryWindow(bool bOpen)
{
    if (bParryWindowOpen == bOpen) return;
    bParryWindowOpen = bOpen;
    if (auto* ASC = GetAbilitySystemComponentFromActorInfo())
    {
        if (bOpen) ASC->AddLooseGameplayTag(ReelPartyTags::State_EnemyParryWindow, 1, EGameplayTagReplicationState::TagOnly);
        else ASC->RemoveLooseGameplayTag(ReelPartyTags::State_EnemyParryWindow, 1, EGameplayTagReplicationState::TagOnly);
    }
    RefreshParryRecipients();
    if (auto* Avatar = GetAvatarActorFromActorInfo()) Avatar->ForceNetUpdate();
}
void UReelRWBYAttackAbility::UpdateParryWindow()
{
    const auto& Phase = Data->Phases[PhaseIndex];
    if (Phase.bParryEndsOnContact && Phase.IsParryWindowOpen(Elapsed))
    {
        auto* Avatar = GetAvatarActorFromActorInfo();
        TArray<FHitResult> TerrainHits;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(ReelParryTerrain), false, Avatar);
        GetWorld()->SweepMultiByObjectType(TerrainHits, Avatar->GetActorLocation(),
            Avatar->GetActorLocation() + Avatar->GetActorForwardVector() * 100.f, FQuat::Identity,
            FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(75.f), Query);
        // Unity's cast does not report its initial overlaps. In UE ignore the floor
        // already touching the cast sphere, while still stopping at a wall ahead.
        const bool bWall = TerrainHits.ContainsByPredicate([](const FHitResult& Hit)
        {
            return !Hit.bStartPenetrating && Hit.bBlockingHit && Hit.ImpactNormal.Z < .7f;
        });
        const bool bOvershot = FVector::Dist2D(PhaseStartPosition, Avatar->GetActorLocation()) >
            FVector::Dist2D(PhaseStartPosition, TargetPoint) + 1000.f;
        bParryWindowClosedByContact |= bWall || bOvershot;
    }
    SetParryWindow(!bParryWindowClosedByContact && Phase.IsParryWindowOpen(Elapsed));
    if (bParryWindowOpen) RefreshParryRecipients();
}
void UReelRWBYAttackAbility::RefreshParryRecipients()
{
    for (TActorIterator<AReelPartyCharacter> It(GetWorld()); It; ++It)
    {
        auto* Member = It->GetMember();
        auto* Party = Member ? Member->GetParty() : nullptr;
        if (!Party || Member->Avatar != *It || !Member->IsControlled()) continue;
        if (bParryWindowOpen && Party->IsWithinAssistPursuit(GetAvatarActorFromActorInfo()))
            Party->OpenAssistOpportunity(GetAvatarActorFromActorInfo(), AttackId,
                FMath::Max(.001f, (Data->Phases[PhaseIndex].GetParryWindowEnd(Elapsed) - Elapsed)/FMath::Max(.1f,Data->Phases[PhaseIndex].PlayRate)), true, true, 1);
        else
            Party->CloseAssistOpportunity(GetAvatarActorFromActorInfo(), AttackId);
    }
}
void UReelRWBYAttackAbility::Advance(float DeltaTime)
{
    if (!IsActive() || !Data || !Data->Phases.IsValidIndex(PhaseIndex)) return;
    const auto* ASC = GetAbilitySystemComponentFromActorInfo();
    const auto* Daze = GetAvatarActorFromActorInfo()->FindComponentByClass<UReelDazeComponent>();
    if (ASC->HasMatchingGameplayTag(ReelTags::State_Dead) || ASC->HasMatchingGameplayTag(ReelTags::State_Stunned) || (Daze && Daze->IsStunned()))
    {
        EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
        return;
    }
    const auto& Phase = Data->Phases[PhaseIndex];
    const float PreviousTime=Elapsed;
    Elapsed += DeltaTime*FMath::Max(.1f,Phase.PlayRate);
    UpdateParryWindow();
    const int32 HitCount=Phase.SourceHits.IsEmpty() ? Phase.HitTimes.Num() : Phase.SourceHits.Num();
    while (IsActive() && NextHit < HitCount && Elapsed >= (Phase.SourceHits.IsEmpty() ? Phase.HitTimes[NextHit] : Phase.SourceHits[NextHit].Time))
    {
        const int32 Index=NextHit++;
        if(Phase.SourceHits.IsEmpty() || Phase.SourceHits[Index].ActiveUntil<=Phase.SourceHits[Index].Time)Hit(Index);
    }
    for(int32 Index=0;IsActive() && Index<Phase.SourceHits.Num();++Index)
        if(Phase.SourceHits[Index].ActiveUntil>Phase.SourceHits[Index].Time && Elapsed>=Phase.SourceHits[Index].Time && PreviousTime<Phase.SourceHits[Index].ActiveUntil)Hit(Index);
    if (IsActive() && Elapsed >= FMath::Max(.01f, Phase.Duration))
    {
        ++PhaseIndex;
        StartPhase();
    }
}
void UReelRWBYAttackAbility::Hit(int32 HitIndex)
{
    auto* Avatar = GetAvatarActorFromActorInfo();
    if (!Avatar || !Avatar->HasAuthority()) return;
    const auto& Phase = Data->Phases[PhaseIndex];
    if (Phase.bSpawnMinions && HitIndex == 0)
        if (auto* Enemy = Cast<AReelTrainingEnemy>(Avatar)) Enemy->SpawnMinions();
    if (Phase.Shape == EReelEnemyHitShape::None) return;
    auto* ASC = GetAbilitySystemComponentFromActorInfo();
    auto Spec = MakeOutgoingGameplayEffectSpec(UReelDamageEffect::StaticClass(), 1.f);
    if (!Spec.IsValid()) return;
    const FReelPartyHitEvent* SourceHit=Phase.SourceHits.IsValidIndex(HitIndex) ? &Phase.SourceHits[HitIndex] : nullptr;
    Spec.Data->SetSetByCallerMagnitude(ReelTags::Data_Damage_Base, Phase.Damage);
    if(SourceHit)Spec.Data->SetSetByCallerMagnitude(ReelTags::Data_Damage_Scale,SourceHit->DamageScale);
    if (!Phase.bParryable) Spec.Data->AddDynamicAssetTag(ReelTags::Attack_Unblockable);
    auto* Context = static_cast<FReelCombatEffectContext*>(Spec.Data->GetContext().Get());
    Context->ActionInstance = AttackId;
    Context->HitId = PhaseIndex * 1000 + HitIndex;
    Context->bOpensQuickAssist = true;
    Context->KnockUpSpeed = SourceHit ? SourceHit->KnockUpSpeed : 0.f;
    Context->HitGravityAcceleration = SourceHit ? SourceHit->HitGravityAcceleration : 0.f;
    Context->HitFlightDuration = SourceHit ? SourceHit->HitFlightDuration : 0.f;
    Context->bSmashTarget = SourceHit && SourceHit->bSmashTarget;
    Context->bHeavyImpact = SourceHit && SourceHit->bHeavyImpact;
    if(SourceHit)
    {
        const bool Continuous=SourceHit->ActiveUntil>SourceHit->Time;
        const float SampleTime=Continuous ? FMath::Min(Elapsed,SourceHit->ActiveUntil-KINDA_SMALL_NUMBER) : Elapsed;
        for(const auto& Range:SourceHit->Ranges)
            if(!Range.Anchor.IsNone() && !SourceAnchors.Contains(Range.Anchor))SourceAnchors.Add(Range.Anchor,FReelAttackRangeQuery::FeetFrame(Avatar));
        TArray<AActor*> Targets;
        FReelAttackRangeQuery::GatherTargets(GetWorld(),FReelAttackRangeQuery::FeetFrame(Avatar),SourceHit->Ranges,
            SampleTime,Target.Get(),Targets,AReelRWBYAIController::IsLivingPartyTarget,&SourceAnchors,Avatar);
        for(AActor* Victim:Targets)
        {
            if(!IsActive())break;
            FHitResult Block;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(ReelSourceEnemyHit),false,Avatar);Query.AddIgnoredActor(Victim);
            if(GetWorld()->LineTraceSingleByChannel(Block,Avatar->GetActorLocation(),Victim->GetActorLocation(),ECC_Visibility,Query))continue;
            auto& Contact=ContinuousContacts.FindOrAdd(HitIndex).FindOrAdd(Victim);
            if(Continuous && ((SourceHit->MaxHitsPerTarget>0 && Contact.Count>=SourceHit->MaxHitsPerTarget) ||
                (Contact.Count>0 && (SourceHit->HitInterval<=0.f || SampleTime<Contact.NextTime))))continue;
            if(auto* VictimASC=UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Victim))
            {
                Context->HitId=HashCombine(PhaseIndex*1000+HitIndex,Contact.Count);
                // Record before callbacks, which may parry/cancel and reset this phase's state.
                ++Contact.Count;Contact.NextTime=SampleTime+SourceHit->HitInterval;
                ASC->ApplyGameplayEffectSpecToTarget(*Spec.Data,VictimASC);
            }
        }
        return;
    }
    if (Phase.Shape == EReelEnemyHitShape::Projectile)
    {
        const auto* Character = Cast<ACharacter>(Avatar);
        const float Offset = Character ? Character->GetCapsuleComponent()->GetScaledCapsuleRadius() + 25.f : 80.f;
        const FVector Start = Avatar->GetActorLocation() + Avatar->GetActorForwardVector() * Offset;
        const FVector Aim = Target.IsValid() ? Target->GetActorLocation() : TargetPoint;
        const FTransform Transform((Aim - Start).Rotation(), Start);
        auto* Projectile = GetWorld()->SpawnActorDeferred<AReelEnemyProjectile>(AReelEnemyProjectile::StaticClass(),
            Transform, Avatar, Cast<APawn>(Avatar), ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if (Projectile)
        {
            Projectile->InitializeDamage(ASC, Spec);
            Projectile->FinishSpawning(Transform);
        }
        return;
    }
    // Each configured hit is one damage segment. TActorIterator has one entry per actor,
    // avoiding per-component overlap duplicates while allowing legitimate later hits.
    for (TActorIterator<AReelPartyCharacter> It(GetWorld()); It; ++It)
    {
        if (!AReelRWBYAIController::IsLivingPartyTarget(*It)) continue;
        const FVector Center = Phase.Shape == EReelEnemyHitShape::TargetArea ? TargetPoint : Avatar->GetActorLocation();
        const FVector Delta = It->GetActorLocation() - Center;
        const float Radius = It->GetCapsuleComponent()->GetScaledCapsuleRadius();
        if (FMath::Abs(Delta.Z) > 180.f || Delta.Size2D() > Phase.Reach + Radius) continue;
        if (Phase.Shape == EReelEnemyHitShape::Melee && FVector::DotProduct(Delta.GetSafeNormal2D(), Avatar->GetActorForwardVector()) < .2f) continue;
        FHitResult Block;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(RWBYEnemyHit), false, Avatar);
        Query.AddIgnoredActor(*It);
        if (GetWorld()->LineTraceSingleByChannel(Block, Center, It->GetActorLocation(), ECC_Visibility, Query)) continue;
        if (auto* TargetASC = It->GetAbilitySystemComponent())
        {
            ASC->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), TargetASC);
            if (Phase.bParryEndsOnContact)
            {
                bParryWindowClosedByContact = true;
                SetParryWindow(false);
            }
        }
    }
}
void UReelRWBYAttackAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation, bool Replicate, bool Cancelled)
{
    SetParryWindow(false);
    if (MoveTask) { MoveTask->EndTask(); MoveTask = nullptr; }
    if (auto* ASC = GetAbilitySystemComponentFromActorInfo())
    {
        if (bAppliedInvulnerability) ASC->RemoveLooseGameplayTag(ReelTags::State_Invulnerable, 1, EGameplayTagReplicationState::TagOnly);
        // Source Cancel releases the action without stopping its remaining attack pose.
        // A following montage replaces it; interruption must still stop our own playback.
        if (Cancelled && ASC->GetAnimatingAbility() == this) ASC->CurrentMontageStop(.12f);
    }
    bAppliedInvulnerability = false;
    if (auto* Pawn = Cast<AReelPartyCharacter>(Target.Get()))
        if (auto* Member = Pawn->GetMember())
            if (auto* Party = Member->GetParty()) Party->CloseAssistOpportunity(GetAvatarActorFromActorInfo(), AttackId);
    if (auto* Enemy = Cast<AReelTrainingEnemy>(GetAvatarActorFromActorInfo())) Enemy->SetBurrowed(false);
    OnEnemyActionEnded(Cancelled);
    Super::EndAbility(Handle, Info, Activation, Replicate, Cancelled);
}
