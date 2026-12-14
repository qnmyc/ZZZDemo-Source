#include "AI/ReelRWBYAIController.h"
#include "PartyCombat/ReelPartyTags.h"
#include "AI/ReelRWBYBehaviorData.h"
#include "AI/ReelRWBYAttackAbility.h"
#include "PartyCombat/ReelTrainingEnemy.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyPlayerState.h"
#include "PartyCombat/ReelPartyCombatGameMode.h"
#include "PartyCombat/ReelDazeComponent.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "NavigationSystem.h"
#include "Components/CapsuleComponent.h"
#include "NavigationPath.h"
#include "Navigation/PathFollowingComponent.h"
#include "Combat/ReelAttackRange.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"

AReelRWBYAIController::AReelRWBYAIController()
{
    Blackboard = CreateDefaultSubobject<UBlackboardComponent>(TEXT("Blackboard"));
    Tree = CreateDefaultSubobject<UBehaviorTreeComponent>(TEXT("BehaviorTree"));
    bWantsPlayerState = false;
}
bool AReelRWBYAIController::IsLivingPartyTarget(const AActor* Actor)
{
    const auto* Pawn = Cast<AReelPartyCharacter>(Actor);
    const auto* Member = Pawn ? Pawn->GetMember() : nullptr;
    // Eligibility belongs to the arriving player, not the currently selected fighter.
    // A second client loading in must not pause combat for an already active player.
    const auto* Player = Member ? Member->GetPartyPlayerState() : nullptr;
    const auto* PC = Player ? Cast<AReelPartyPlayerController>(Player->GetOwner()) : nullptr;
    if (PC && PC->IsWaitingForBattleEntry()) return false;
    return IsValid(Pawn) && !Pawn->IsActorBeingDestroyed() && Member && Member->Avatar == Pawn && Member->IsAlive() &&
        (Member->Presence == EReelMemberPresence::Controlled || Member->Presence == EReelMemberPresence::Outgoing);
}
void AReelRWBYAIController::OnPossess(APawn* InPawn)
{
    Super::OnPossess(InPawn);
    auto* Enemy = Cast<AReelTrainingEnemy>(InPawn);
    if (!HasAuthority() || !Enemy || Enemy->IsPassiveTraining() || !Enemy->Definition) return;
    Data = Enemy->Definition->Behavior;
    ASC = Enemy->GetAbilitySystemComponent();
    if (!Data || !ASC.IsValid()) return;
    Home = InPawn->GetActorLocation();
    Enemy->GetCharacterMovement()->MaxWalkSpeed = Data->MoveSpeed;
    Enemy->GetCharacterMovement()->SetAvoidanceEnabled(true);
    if (auto* Anim = Enemy->GetMesh()->GetAnimInstance())
        Anim->SetRootMotionMode(ERootMotionMode::RootMotionFromMontagesOnly);
    HitHandle = ASC->GenericGameplayEventCallbacks.FindOrAdd(ReelTags::Event_Hit).AddUObject(this, &ThisClass::ReceivedHit);
    TSet<UReelRWBYAttackData*> Actions;
    for (UReelRWBYAttackData* Action : Data->Actions) Actions.Add(Action);
    Actions.Add(Data->CloseRangeAction);
    for (const auto& Pattern : Data->Patterns)
    {
        Actions.Add(Pattern.ResetAction);
        for (UReelRWBYAttackData* Action : Pattern.Transition.Actions) Actions.Add(Action);
        for (const auto& Chain : Pattern.Chains)
            for (UReelRWBYAttackData* Action : Chain.Actions) Actions.Add(Action);
    }
    for (auto* Action : Actions)
    {
        if (!Action || Action->Phases.IsEmpty()) continue;
        const auto Class = Action->AbilityClass ? Action->AbilityClass.Get() : UReelRWBYAttackAbility::StaticClass();
        FGameplayAbilitySpec Spec(Class, 1, INDEX_NONE, Action);
        GrantedAttacks.Add(Action, ASC->GiveAbility(Spec));
    }
    NextAttackAt = GetWorld()->GetTimeSeconds() + 1.;
    if (!Data->BehaviorTree || !RunBehaviorTree(Data->BehaviorTree))
        UE_LOG(LogTemp,Warning,TEXT("ReelAI tree failed pawn=%s asset=%s"),*GetNameSafe(InPawn),*GetNameSafe(Data->BehaviorTree.Get()));
}
void AReelRWBYAIController::ReleaseBindings()
{
    if (Tree) Tree->StopTree(EBTStopMode::Forced);
    StopMovement();
    ClearFocus(EAIFocusPriority::Gameplay);
    if (ASC.IsValid())
    {
        ASC->GenericGameplayEventCallbacks.FindOrAdd(ReelTags::Event_Hit).Remove(HitHandle);
        // Only the grants owned by this possession are revoked.
        for (const auto& Pair : GrantedAttacks)
        {
            ASC->CancelAbilityHandle(Pair.Value);
            ASC->ClearAbility(Pair.Value);
        }
    }
    GrantedAttacks.Reset();
    PendingChain.Reset();
    Aggro.Reset();
    ASC.Reset();
    Target.Reset();
    PursuedPlayer.Reset();
    ResetPursuit();
    CandidateAction=nullptr;
    PursuitTarget.Reset();
    PursuitAcceptanceRadius = -1.f;
    SelectedAction = nullptr;
    Data = nullptr;
    PatternIndex = INDEX_NONE;
}
void AReelRWBYAIController::OnUnPossess()
{
    ReleaseBindings();
    Super::OnUnPossess();
}
void AReelRWBYAIController::EndPlay(const EEndPlayReason::Type Reason)
{
    ReleaseBindings();
    Super::EndPlay(Reason);
}
void AReelRWBYAIController::ReceivedHit(const FGameplayEventData* Event)
{
    if (!Event || !Event->Instigator) return;
    auto* SourceASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(const_cast<AActor*>(Event->Instigator.Get()));
    AActor* Attacker = SourceASC ? SourceASC->GetAvatarActor() : const_cast<AActor*>(Event->Instigator.Get());
    if (IsLivingPartyTarget(Attacker)) Aggro.FindOrAdd(Attacker) += FMath::Max(0.f, Event->EventMagnitude);
}
void AReelRWBYAIController::SetDecision(FName State)
{
    if (DecisionState == State) return;
    DecisionState = State;
    OnDecisionChanged(State);
}
bool AReelRWBYAIController::MoveToReachable(const FVector& Point)
{
    PursuitTarget.Reset();
    auto* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
    FNavLocation Projected;
    if (!Nav || !GetPawn() || !Nav->ProjectPointToNavigation(Point, Projected, FVector(180,180,400))) return false;
    FAIMoveRequest Request(Projected.Location);
    Request.SetAcceptanceRadius(45.f);
    Request.SetAllowPartialPath(false);
    Request.SetUsePathfinding(true);
    return MoveTo(Request).Code != EPathFollowingRequestResult::Failed;
}
void AReelRWBYAIController::ResetPursuit()
{
    PursuitTarget.Reset();
    ProgressTime=-1.;
    DetourUntil=0.;
    PursuitAcceptanceRadius=-1.f;
}

bool AReelRWBYAIController::RecoverPursuit()
{
    // A short sidestep avoids repeatedly asking for the same congested corridor.
    // Return to a live actor goal as soon as the detour clears.
    auto* Body=Cast<ACharacter>(GetPawn());
    if (!Body || !Target.IsValid()) return false;
    const FVector Here=Body->GetActorLocation();
    const FVector ToTarget=(Target->GetActorLocation()-Here).GetSafeNormal2D();
    const float Radius=Body->GetCapsuleComponent()->GetScaledCapsuleRadius();
    const float Offset=FMath::Max(160.f,2.f*Radius+60.f);
    bTryRight=!bTryRight;
    for (const float Side : {1.f,-1.f})
    {
        const FVector Goal=Here+ToTarget.RotateAngleAxis((bTryRight ? 1.f : -1.f)*Side*75.f,FVector::UpVector)*Offset;
        FNavLocation Projected;
        auto* Nav=UNavigationSystemV1::GetCurrent(GetWorld());
        if (!Nav || !Nav->ProjectPointToNavigation(Goal,Projected,FVector(55,55,600))) continue;
        const FVector End(Projected.Location.X,Projected.Location.Y,Here.Z);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(ReelEnemyDetour),false,Body);
        if (GetWorld()->SweepTestByChannel(Here,End,FQuat::Identity,ECC_Pawn,
            FCollisionShape::MakeSphere(Radius),Query)) continue;
        if (MoveToReachable(Projected.Location))
        {
            DetourUntil=GetWorld()->GetTimeSeconds()+.55;
            return true;
        }
    }
    return false;
}

bool AReelRWBYAIController::FollowCombatTarget(float AcceptanceRadius)
{
    if (!Target.IsValid() || !GetPawn()) return false;
    const double Now=GetWorld()->GetTimeSeconds();
    const FVector Here=GetPawn()->GetActorLocation();
    if (PursuitTarget!=Target)
    {
        ResetPursuit();
        PursuitTarget=Target;
    }
    // Source attack cancel may leave a stationary montage tail. That montage
    // still overrides navigation velocity until pursuit explicitly releases it.
    if (auto* EnemyPawn=Cast<ACharacter>(GetPawn()); EnemyPawn && ASC.IsValid() &&
        !ASC->HasMatchingGameplayTag(ReelTags::State_Attacking) &&
        !ASC->HasMatchingGameplayTag(ReelPartyTags::State_EnemyHitReaction))
        if (auto* Anim=EnemyPawn->GetMesh()->GetAnimInstance())
            if (auto* Montage=Anim->GetCurrentActiveMontage(); Montage && !Anim->Montage_GetIsStopped(Montage))
            {
                if (ASC->GetCurrentMontage()==Montage) ASC->CurrentMontageStop(.12f);
                else Anim->Montage_Stop(.12f,Montage);
            }
    const auto Status=GetMoveStatus();
    const bool bActive=Status==EPathFollowingStatus::Moving || Status==EPathFollowingStatus::Waiting;
    if (bActive && Now<DetourUntil) return true;
    const bool bTracking=PursuitTarget==Target && FMath::IsNearlyEqual(PursuitAcceptanceRadius,AcceptanceRadius);
    if (!bTracking || ProgressTime<0. || FVector::DistSquared2D(Here,ProgressLocation)>FMath::Square(12.f))
    {
        ProgressLocation=Here;
        ProgressTime=Now;
    }
    const bool bStalled=Now-ProgressTime>.65 && GetPawn()->CustomTimeDilation>=.9f;
    if (bStalled)
    {
        StopMovement();
        ProgressTime=Now;
        if (RecoverPursuit())
        {
            PursuitTarget=Target;
            PursuitAcceptanceRadius=AcceptanceRadius;
            return true;
        }
    }
    else if (bTracking && bActive && GetPathFollowingComponent()->GetMoveGoal()==Target.Get()) return true;

    DetourUntil=0.;
    auto Request=MakePursuitRequest(Target.Get(),AcceptanceRadius);
    auto Result=MoveTo(Request).Code;
    if (Result==EPathFollowingRequestResult::Failed && Data && Data->bPursueAcrossArena && LineOfSightTo(Target.Get()))
    {
        // During dynamic navmesh generation, direct path following is safe only on
        // the open training floor. CharacterMovement retains collision and braking.
        const FVector End(Target->GetActorLocation().X,Target->GetActorLocation().Y,Here.Z);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(ReelArenaDirectPath),false,GetPawn());
        Query.AddIgnoredActor(Target.Get());
        if (GetWorld()->GetMapName().Contains(TEXT("PartyCombatYard")) &&
            !GetWorld()->SweepTestByChannel(Here,End,FQuat::Identity,ECC_WorldStatic,
                FCollisionShape::MakeSphere(GetPawn()->GetSimpleCollisionRadius()),Query))
        {
            Request.SetUsePathfinding(false);
            Request.SetProjectGoalLocation(false);
            Result=MoveTo(Request).Code;
        }
    }
    PursuitTarget=Target;
    PursuitAcceptanceRadius=AcceptanceRadius;
    if (Result==EPathFollowingRequestResult::RequestSuccessful) return true;
    if (Result==EPathFollowingRequestResult::Failed && Now-LastFailureLog>=1.)
    {
        LastFailureLog=Now;
        UE_LOG(LogTemp,Display,TEXT("ReelAI move failed pawn=%s target=%s range=%.1f nav=%d"),
            *GetNameSafe(GetPawn()),*GetNameSafe(Target.Get()),AcceptanceRadius,UNavigationSystemV1::GetCurrent(GetWorld())!=nullptr);
    }
    return false;
}
FAIMoveRequest AReelRWBYAIController::MakePursuitRequest(AActor* Goal, float AcceptanceRadius)
{
    FAIMoveRequest Request(Goal);
    Request.SetAcceptanceRadius(AcceptanceRadius);
    // UE adaptation: use the authored threshold as the sole planar tolerance.
    // Do not silently increase it with Unreal's agent/goal capsule radii.
    Request.SetReachTestIncludesAgentRadius(false);
    Request.SetReachTestIncludesGoalRadius(false);
    Request.SetAllowPartialPath(true);
    Request.SetUsePathfinding(true);
    return Request;
}
UReelRWBYAttackData* AReelRWBYAIController::SelectAction()
{
    if (SelectedAction) return SelectedAction;
    if (!Data->Patterns.IsEmpty())
    {
        const float Maximum = ASC->GetNumericAttribute(UReelAttributeSet::GetMaxHealthAttribute());
        const float Health = ASC->GetNumericAttribute(UReelAttributeSet::GetCurrentHealthAttribute()) / FMath::Max(1.f, Maximum);
        int32 NewPattern = Data->Patterns.Num() - 1;
        for (int32 Index = 0; Index < Data->Patterns.Num(); ++Index)
            if (Health > Data->Patterns[Index].MinHealth) { NewPattern = Index; break; }
        if (NewPattern != PatternIndex)
        {
            PendingChain.Reset();
            if (Data->Patterns.IsValidIndex(PatternIndex))
                PendingChain = Data->Patterns[PatternIndex].Transition.Actions;
            PatternIndex = NewPattern;
            FallbackAt = GetWorld()->GetTimeSeconds() + Data->Patterns[PatternIndex].FallbackSeconds;
        }
        const auto& Pattern = Data->Patterns[PatternIndex];
        if (PendingChain.IsEmpty() && !Pattern.Chains.IsEmpty())
        {
            const auto& Chain = Pattern.Chains[FMath::RandHelper(Pattern.Chains.Num())];
            PendingChain = Chain.Actions;
            ChainCooldown = Chain.Cooldown;
        }
        if (!PendingChain.IsEmpty())
        {
            SelectedAction = PendingChain[0];
            PendingChain.RemoveAt(0);
        }
    }
    else if (!Data->Actions.IsEmpty()) SelectedAction = Data->Actions[FMath::RandHelper(Data->Actions.Num())];
    return SelectedAction;
}
bool AReelRWBYAIController::IsAttackReady(UReelRWBYAttackData* Action,double Now) const
{
    if (!Action || !GetPawn() || !IsLivingPartyTarget(Target.Get()) || !ASC.IsValid() || Now<NextAttackAt ||
        !GrantedAttacks.Contains(Action) || GetPawn()->CustomTimeDilation<.05f ||
        ASC->HasMatchingGameplayTag(ReelTags::State_Stunned) || ASC->HasMatchingGameplayTag(ReelPartyTags::State_Dazed) ||
        ASC->HasMatchingGameplayTag(ReelPartyTags::State_EnemyHitReaction) || ASC->HasMatchingGameplayTag(ReelTags::State_Dead) ||
        ASC->HasMatchingGameplayTag(ReelTags::State_Attacking)) return false;
    const FVector Delta=Target->GetActorLocation()-GetPawn()->GetActorLocation();
    const float Distance=Delta.Size2D();
    return Distance>=Action->MinRange && Distance<=Action->MaxRange &&
        (Distance<1.f || FVector::DotProduct(GetPawn()->GetActorForwardVector(),Delta.GetSafeNormal2D())>.92f) &&
        LineOfSightTo(Target.Get());
}
bool AReelRWBYAIController::HasEngagementTurn() const
{
    const double Now = GetWorld()->GetTimeSeconds();
    for (TActorIterator<AReelRWBYAIController> It(GetWorld()); It; ++It)
    {
        if (*It == this || It->Target != Target || !It->Data || !It->GetPawn()) continue;
        if (Now - It->LastAttackAt < Data->EngagementInterval) return false;
        // The least recently attacking eligible aggressor wins, as in EngagementManager.
        if (It->LastAttackAt < LastAttackAt && It->IsAttackReady(It->CandidateAction,Now)) return false;
    }
    return true;
}
bool AReelRWBYAIController::StartAttack(UReelRWBYAttackData* Action)
{
    const auto* Handle = GrantedAttacks.Find(Action);
    if (!Handle || !ASC.IsValid() || !ASC->TryActivateAbility(*Handle)) return false;
    // GAS can report a successful attempt even when CommitAbility immediately ends it.
    const auto* Spec=ASC->FindAbilitySpecFromHandle(*Handle);
    if (!Spec || !Spec->IsActive()) return false;
    LastAttackAt = GetWorld()->GetTimeSeconds();
    NextAttackAt = LastAttackAt + (Data->Patterns.IsEmpty() ? Data->AttackInterval : ChainCooldown);
    if (Data->Patterns.IsValidIndex(PatternIndex))
        FallbackAt = LastAttackAt + Data->Patterns[PatternIndex].FallbackSeconds;
    SelectedAction = nullptr;
    return true;
}
bool AReelRWBYAIController::PreviewAttack(UReelRWBYAttackData* Action, AActor* InTarget)
{
#if WITH_EDITOR
    UWorld* World = GetWorld();
    if (!World || World->WorldType != EWorldType::PIE || World->GetNetMode() != NM_Standalone ||
        !HasAuthority() || !IsValid(Action) || !IsValid(InTarget) || !GetPawn() || !Data || !ASC.IsValid() ||
        InTarget->GetWorld() != World || !IsLivingPartyTarget(InTarget) || !GrantedAttacks.Contains(Action)) return false;
    const auto* Daze = GetPawn()->FindComponentByClass<UReelDazeComponent>();
    if (ASC->HasMatchingGameplayTag(ReelTags::State_Attacking) || ASC->HasMatchingGameplayTag(ReelTags::State_Dead) ||
        ASC->HasMatchingGameplayTag(ReelTags::State_Stunned) || ASC->HasMatchingGameplayTag(ReelPartyTags::State_Dazed) ||
        ASC->HasMatchingGameplayTag(ReelPartyTags::State_EnemyHitReaction) || (Daze && Daze->IsStunned())) return false;
    // The fixture pauses the behavior tree. The granted ability still owns all source
    // timing, warning cues, assist opportunities and combat results.
    StopMovement();
    PursuitTarget.Reset();
    PursuitAcceptanceRadius = -1.f;
    Target = InTarget;
    return StartAttack(Action);
#else
    return false;
#endif
}
void AReelRWBYAIController::RefreshBlackboard(float DeltaSeconds)
{
    if (!HasAuthority() || !Data || !ASC.IsValid() || !GetPawn() || !Blackboard) return;
    const double Now=GetWorld()->GetTimeSeconds();
    const float HeldTime=DeltaSeconds*(1.f-FMath::Clamp(GetPawn()->CustomTimeDilation,0.f,1.f));
    NextAttackAt+=HeldTime; FallbackAt+=HeldTime;
    const auto* Daze=GetPawn()->FindComponentByClass<UReelDazeComponent>();
    const bool bDisabled=ASC->HasMatchingGameplayTag(ReelTags::State_Dead) ||
        ASC->HasMatchingGameplayTag(ReelTags::State_Stunned) || ASC->HasMatchingGameplayTag(ReelPartyTags::State_EnemyHitReaction) ||
        (Daze && Daze->IsStunned()) || GetPawn()->CustomTimeDilation<.05f;
    const bool bAttacking=ASC->HasMatchingGameplayTag(ReelTags::State_Attacking);
    if (bWasAttacking && !bAttacking && Data->Patterns.IsValidIndex(PatternIndex))
    {
        NextAttackAt=Now+ChainCooldown;
        FallbackAt=Now+Data->Patterns[PatternIndex].FallbackSeconds;
    }
    bWasAttacking=bAttacking;
    const FVector Location=GetPawn()->GetActorLocation();
    if (!Data->bPursueAcrossArena && FVector::DistSquared2D(Location,Home)>FMath::Square(Data->LeashRadius)) bReturningHome=true;
    if (Data->bPursueAcrossArena) bReturningHome=false;
    if (bReturningHome && FVector::DistSquared2D(Location,Home)<FMath::Square(150.f)) bReturningHome=false;
    if (bReturningHome) Target.Reset();
    else if (!bDisabled && !bAttacking && (!IsLivingPartyTarget(Target.Get()) ||
        !CastChecked<AReelPartyCharacter>(Target.Get())->GetMember()->IsControlled() || Now>=TargetLockedUntil))
    {
        AActor* Best=IsLivingPartyTarget(Target.Get()) && CastChecked<AReelPartyCharacter>(Target.Get())->GetMember()->IsControlled() ? Target.Get() : nullptr;
        if (!Best && !PursuedPlayer.IsValid() && Data->bStartEngagedWithArenaPlayers)
        {
            float Nearest=FLT_MAX;
            for (TActorIterator<AReelPartyCharacter> It(GetWorld());It;++It)
                if (IsLivingPartyTarget(*It) && It->GetMember()->IsControlled())
                {
                    const float Range=FVector::DistSquared2D(Location,It->GetActorLocation());
                    if (Range<Nearest) {Nearest=Range;Best=*It;}
                }
        }
        if (Best) PursuedPlayer=CastChecked<AReelPartyCharacter>(Best)->GetMember()->GetPartyPlayerState();
        float BestScore=Best ? Aggro.FindRef(Best)*10000.f-FVector::Dist2D(Location,Best->GetActorLocation()) : -FLT_MAX;
        for (auto It=Aggro.CreateIterator();It;++It) if (!It.Key().IsValid()) It.RemoveCurrent();
        for (TActorIterator<AReelPartyCharacter> It(GetWorld());It;++It)
        {
            if (!IsLivingPartyTarget(*It) || !It->GetMember()->IsControlled()) continue;
            const float Distance=FVector::Dist2D(Location,It->GetActorLocation());
            const bool bEngaged=(*It==Target.Get()) || Aggro.FindRef(*It)>0.f ||
                (Data->bPursueAcrossArena && PursuedPlayer.IsValid() && It->GetMember()->GetPartyPlayerState()==PursuedPlayer.Get());
            if (!bEngaged && (Distance>Data->DetectionRadius || !LineOfSightTo(*It))) continue;
            if (!bEngaged && !Data->CanInitiallyDetect(
                FReelAttackRangeQuery::FeetFrame(GetPawn()),FReelAttackRangeQuery::FeetFrame(*It).GetLocation())) continue;
            const float Score=Aggro.FindRef(*It)*10000.f-Distance;
            if (Score>BestScore) {Best=*It;BestScore=Score;}
        }
        Target=Best;TargetLockedUntil=Now+5.;
        if (Best) PursuedPlayer=CastChecked<AReelPartyCharacter>(Best)->GetMember()->GetPartyPlayerState();
    }
    const bool bHasTarget=IsLivingPartyTarget(Target.Get());
    const float Distance=bHasTarget ? FVector::Dist2D(Location,Target->GetActorLocation()) : 0.f;
    const bool bVisible=bHasTarget && LineOfSightTo(Target.Get());
    CandidateAction=!bDisabled && !bAttacking && bHasTarget ? SelectAction() : nullptr;
    if (CandidateAction && Distance<CandidateAction->MinRange && Data->CloseRangeAction) CandidateAction=Data->CloseRangeAction;
    const float ApproachRange=CandidateAction ? CandidateAction->MaxRange : 200.f;
    const bool bChase=bHasTarget && !bDisabled && !bAttacking && (Distance>ApproachRange || !bVisible);
    const bool bRetreat=CandidateAction && !bChase && Distance<CandidateAction->MinRange;
    if (CandidateAction && !GrantedAttacks.Contains(CandidateAction))
    {
        SelectedAction=nullptr;
        CandidateAction=nullptr;
    }
    // This service reports facts. Selector/decorators choose the behavior; it never moves or attacks.
    Blackboard->SetValueAsObject(TEXT("TargetActor"),bHasTarget ? Target.Get() : nullptr);
    Blackboard->SetValueAsObject(TEXT("SelectedAction"),CandidateAction);
    Blackboard->SetValueAsVector(TEXT("HomeLocation"),Home);
    Blackboard->SetValueAsBool(TEXT("Disabled"),bDisabled);
    Blackboard->SetValueAsBool(TEXT("Attacking"),bAttacking);
    Blackboard->SetValueAsBool(TEXT("ReturningHome"),bReturningHome);
    Blackboard->SetValueAsBool(TEXT("HasTarget"),bHasTarget);
    Blackboard->SetValueAsBool(TEXT("NeedsChase"),bChase);
    Blackboard->SetValueAsBool(TEXT("TooClose"),bRetreat);
    Blackboard->SetValueAsBool(TEXT("CanAttack"),!bChase && !bRetreat && IsAttackReady(CandidateAction,Now) && HasEngagementTurn());
    if (!bAttacking && Data->Patterns.IsValidIndex(PatternIndex) && Now>FallbackAt)
    {
        PendingChain.Reset(); SelectedAction=Data->Patterns[PatternIndex].ResetAction;
        FallbackAt=Now+Data->Patterns[PatternIndex].FallbackSeconds;
    }
}
void AReelRWBYAIController::ExecuteBranch(EReelEnemyTask Branch)
{
    if (!HasAuthority() || !GetPawn() || !Data || !ASC.IsValid()) return;
    // Services and latent tasks have independent clocks. A stale branch must
    // not restart movement or cancel a new action while its abort is pending.
    if (Branch!=EReelEnemyTask::Chase) ResetPursuit();
    if (Branch!=EReelEnemyTask::Disabled && Branch!=EReelEnemyTask::AttackActive &&
        (Blackboard->GetValueAsBool(TEXT("Disabled")) || ASC->HasMatchingGameplayTag(ReelTags::State_Attacking))) return;
    if (Branch==EReelEnemyTask::Chase && !Blackboard->GetValueAsBool(TEXT("NeedsChase"))) return;
    if (auto* EnemyPawn=Cast<ACharacter>(GetPawn()))
    {
        EnemyPawn->bUseControllerRotationYaw=false;
        auto* Movement=EnemyPawn->GetCharacterMovement();
        Movement->bOrientRotationToMovement=Branch==EReelEnemyTask::Chase || Branch==EReelEnemyTask::ReturnHome;
        // Ready faces the target in UpdateControlRotation, including at zero velocity.
        Movement->bUseControllerDesiredRotation=Branch==EReelEnemyTask::Retreat;
    }
    switch (Branch)
    {
    case EReelEnemyTask::Disabled:
        StopMovement();ClearFocus(EAIFocusPriority::Gameplay);SetDecision(TEXT("Disabled"));break;
    case EReelEnemyTask::AttackActive:
        SetDecision(TEXT("Attack"));break;
    case EReelEnemyTask::ReturnHome:
        ClearFocus(EAIFocusPriority::Gameplay);
        if (GetMoveStatus()!=EPathFollowingStatus::Moving) MoveToReachable(Home);
        SetDecision(TEXT("ReturnHome"));break;
    case EReelEnemyTask::Idle:
        StopMovement();ClearFocus(EAIFocusPriority::Gameplay);SetDecision(TEXT("Idle"));break;
    case EReelEnemyTask::Chase:
        if (IsLivingPartyTarget(Target.Get()))
        {
            SetFocus(Target.Get());
            const float Clearance=GetPawn()->GetSimpleCollisionRadius()+Target->GetSimpleCollisionRadius()+8.f;
            const float StopAt=LineOfSightTo(Target.Get()) ? FMath::Max(Clearance,(CandidateAction ? CandidateAction->MaxRange : 200.f)-30.f) : Clearance;
            if (FollowCombatTarget(StopAt)) { SetDecision(TEXT("Chase")); break; }
        }
        SetDecision(TEXT("Repath"));break;
    case EReelEnemyTask::Retreat:
        if (Target.IsValid())
        {
            SetFocus(Target.Get());
            if (GetMoveStatus()!=EPathFollowingStatus::Moving)
            {
                const FVector Away=(GetPawn()->GetActorLocation()-Target->GetActorLocation()).GetSafeNormal2D();
                for (float Angle : {0.f,45.f,-45.f,90.f,-90.f,135.f,-135.f,180.f})
                    if (MoveToReachable(GetPawn()->GetActorLocation()+Away.RotateAngleAxis(Angle,FVector::UpVector)*400.f)) break;
            }
        }
        SetDecision(TEXT("Retreat"));break;
    case EReelEnemyTask::Attack:
        StopMovement();
        if (Target.IsValid()) SetFocus(Target.Get());
        if (Blackboard->GetValueAsBool(TEXT("CanAttack")) && IsAttackReady(CandidateAction,GetWorld()->GetTimeSeconds()) && HasEngagementTurn())
        {
            if (StartAttack(CandidateAction))
            {
                bWasAttacking=true;
                Blackboard->SetValueAsBool(TEXT("Attacking"),true);
                SetDecision(TEXT("Attack"));
                break;
            }
            const double Now=GetWorld()->GetTimeSeconds();
            if (Now-LastFailureLog>=1.)
            {
                LastFailureLog=Now;
                UE_LOG(LogTemp,Display,TEXT("ReelAI activation failed pawn=%s action=%s target=%s"),
                    *GetNameSafe(GetPawn()),*GetNameSafe(CandidateAction),*GetNameSafe(Target.Get()));
            }
            NextAttackAt=Now+.2;
            SelectedAction=nullptr;
            CandidateAction=nullptr;
        }
        Blackboard->SetValueAsBool(TEXT("CanAttack"),false);
        SetDecision(TEXT("Ready"));break;
    case EReelEnemyTask::Ready:
        StopMovement();
        if (IsLivingPartyTarget(Target.Get())) SetFocus(Target.Get());
        SetDecision(TEXT("Ready"));break;
    }
}
void AReelRWBYAIController::UpdateControlRotation(float DeltaTime,bool bUpdatePawn)
{
    Super::UpdateControlRotation(DeltaTime,bUpdatePawn);
    // A fixed step in the behavior tree would visibly snap yaw at each service tick.
    if (!bUpdatePawn || DeltaTime<=0.f || !HasAuthority() || DecisionState!=TEXT("Ready") ||
        !IsLivingPartyTarget(Target.Get()) || !ASC.IsValid() || !Blackboard ||
        Blackboard->GetValueAsBool(TEXT("Disabled")) || ASC->HasMatchingGameplayTag(ReelTags::State_Attacking) ||
        ASC->HasMatchingGameplayTag(ReelPartyTags::State_EnemyHitReaction) ||
        ASC->HasMatchingGameplayTag(ReelTags::State_Dead) || ASC->HasMatchingGameplayTag(ReelTags::State_Stunned) ||
        ASC->HasMatchingGameplayTag(ReelPartyTags::State_Dazed)) return;
    auto* Body=Cast<ACharacter>(GetPawn());
    if (!Body || Body->CustomTimeDilation<.05f) return;
    const FVector Aim=Target->GetActorLocation()-Body->GetActorLocation();
    if (Aim.SizeSquared2D()<=1.) return;
    const float Rate=Body->GetCharacterMovement()->RotationRate.Yaw;
    const float Step=Rate<0.f ? 360.f : Rate*DeltaTime*Body->CustomTimeDilation;
    FRotator Facing=Body->GetActorRotation();
    Facing.Yaw=FMath::FixedTurn(Facing.Yaw,Aim.Rotation().Yaw,Step);
    Body->SetActorRotation(Facing);
}
UReelBTTask_RWBYCombat::UReelBTTask_RWBYCombat()
{
    NodeName=TEXT("Execute enemy behavior");bNotifyTick=true;bCreateNodeInstance=true;
}
EBTNodeResult::Type UReelBTTask_RWBYCombat::ExecuteTask(UBehaviorTreeComponent& Owner,uint8* Memory)
{
    if (auto* AI=Cast<AReelRWBYAIController>(Owner.GetAIOwner()))
    {SinceUpdate=0.f;AI->ExecuteBranch(Branch);return EBTNodeResult::InProgress;}
    return EBTNodeResult::Failed;
}
void UReelBTTask_RWBYCombat::TickTask(UBehaviorTreeComponent& Owner,uint8* Memory,float Delta)
{
    SinceUpdate+=Delta;
    if (SinceUpdate<.1f) return;
    SinceUpdate=0.f;
    if (auto* AI=Cast<AReelRWBYAIController>(Owner.GetAIOwner())) AI->ExecuteBranch(Branch);
    else FinishLatentTask(Owner,EBTNodeResult::Failed);
}
EBTNodeResult::Type UReelBTTask_RWBYCombat::AbortTask(UBehaviorTreeComponent& Owner,uint8* Memory)
{
    if (Branch==EReelEnemyTask::Chase || Branch==EReelEnemyTask::Retreat || Branch==EReelEnemyTask::ReturnHome)
        if (auto* AI=Owner.GetAIOwner()) AI->StopMovement();
    return EBTNodeResult::Aborted;
}
UReelBTService_EnemyState::UReelBTService_EnemyState()
{
    NodeName=TEXT("Source perception, combat state and attack eligibility");Interval=.1f;RandomDeviation=0.f;
    bCallTickOnSearchStart=true;
}
void UReelBTService_EnemyState::TickNode(UBehaviorTreeComponent& Owner,uint8* Memory,float Delta)
{
    Super::TickNode(Owner,Memory,Delta);
    if (auto* AI=Cast<AReelRWBYAIController>(Owner.GetAIOwner())) AI->RefreshBlackboard(Delta);
}
