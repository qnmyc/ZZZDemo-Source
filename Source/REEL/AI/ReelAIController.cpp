#include "AI/ReelAIController.h"

#include "AI/ReelEnemyAIData.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "Character/ReelEnemyCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Perception/AIPerceptionComponent.h"
#include "Perception/AISenseConfig_Sight.h"
#include "NavigationSystem.h"
#include "NavigationData.h"

AReelAIController::AReelAIController()
{
    Blackboard = CreateDefaultSubobject<UBlackboardComponent>(TEXT("Blackboard"));
    BrainComponent = CreateDefaultSubobject<UBehaviorTreeComponent>(TEXT("BehaviorTree"));
    auto* Senses = CreateDefaultSubobject<UAIPerceptionComponent>(TEXT("Perception"));
    SetPerceptionComponent(*Senses);
    SightConfig = CreateDefaultSubobject<UAISenseConfig_Sight>(TEXT("Sight"));
    SightConfig->SightRadius = 1600.f;
    SightConfig->LoseSightRadius = 1900.f;
    SightConfig->PeripheralVisionAngleDegrees = 100.f;
    SightConfig->SetMaxAge(2.f);
    SightConfig->DetectionByAffiliation.bDetectEnemies = true;
    SightConfig->DetectionByAffiliation.bDetectFriendlies = true;
    SightConfig->DetectionByAffiliation.bDetectNeutrals = true;
    Senses->ConfigureSense(*SightConfig);
    Senses->SetDominantSense(SightConfig->GetSenseImplementation());
    Senses->OnTargetPerceptionUpdated.AddDynamic(this, &ThisClass::PerceptionUpdated);
}

void AReelAIController::OnPossess(APawn* InPawn)
{
    Super::OnPossess(InPawn);
    auto* Enemy = Cast<AReelEnemyCharacter>(InPawn);
    AIData = Enemy ? Enemy->GetAIData() : nullptr;
    if (!HasAuthority() || !Enemy || Enemy->IsPassiveTraining() || Enemy->AllowsTrainingCommands() || !AIData || !AIData->BehaviorTree) return;

    SightConfig->SightRadius = AIData->SightRadius;
    SightConfig->LoseSightRadius = AIData->SightRadius + 300.f;
    GetPerceptionComponent()->ConfigureSense(*SightConfig);
    Enemy->GetCharacterMovement()->MaxWalkSpeed = AIData->WalkSpeed;
    BoundASC = Enemy->GetAbilitySystemComponent();
    if (auto* ASC = BoundASC.Get())
    {
        DeadHandle = ASC->RegisterGameplayTagEvent(ReelTags::State_Dead).AddUObject(this, &ThisClass::StateChanged);
        StunHandle = ASC->RegisterGameplayTagEvent(ReelTags::State_Stunned).AddUObject(this, &ThisClass::StateChanged);
    }
    UBlackboardComponent* BlackboardComponent = Blackboard;
    if (UseBlackboard(AIData->BehaviorTree->BlackboardAsset, BlackboardComponent)) RunBehaviorTree(AIData->BehaviorTree);
}

void AReelAIController::OnUnPossess()
{
    if (auto* ASC = BoundASC.Get())
    {
        ASC->RegisterGameplayTagEvent(ReelTags::State_Dead).Remove(DeadHandle);
        ASC->RegisterGameplayTagEvent(ReelTags::State_Stunned).Remove(StunHandle);
    }
    BoundASC.Reset();
    StopMovement();
    if (BrainComponent) BrainComponent->StopLogic(TEXT("Pawn detached"));
    Super::OnUnPossess();
}

void AReelAIController::StateChanged(FGameplayTag Tag, int32 Count)
{
    if (Count > 0)
    {
        StopMovement();
        if (Blackboard) Blackboard->SetValueAsBool(TEXT("Disabled"), true);
        if (Tag == ReelTags::State_Dead && BrainComponent) BrainComponent->StopLogic(TEXT("Dead"));
    }
}

AActor* AReelAIController::GetCombatTarget() const
{
    return Blackboard ? Cast<AActor>(Blackboard->GetValueAsObject(TEXT("TargetActor"))) : nullptr;
}

void AReelAIController::PerceptionUpdated(AActor* Actor, FAIStimulus Stimulus)
{
    RefreshCombatState();
}

void AReelAIController::RefreshCombatState()
{
    if (!HasAuthority() || !AIData || !GetPawn() || !Blackboard) return;
    auto* ASC = BoundASC.Get();
    const bool bDisabled = !ASC || ASC->HasMatchingGameplayTag(ReelTags::State_Dead) ||
        ASC->HasMatchingGameplayTag(ReelTags::State_Stunned) || ASC->HasMatchingGameplayTag(ReelTags::State_InputBlocked);
    Blackboard->SetValueAsBool(TEXT("Disabled"), bDisabled);
    if (bDisabled) { StopMovement(); return; }

    TArray<AActor*> Perceived;
    GetPerceptionComponent()->GetCurrentlyPerceivedActors(SightConfig->GetSenseImplementation(), Perceived);
    AActor* Target = nullptr;
    float BestDistance = FMath::Square(AIData->SightRadius + 300.f);
    for (AActor* Candidate : Perceived)
    {
        const auto* CandidatePawn = Cast<APawn>(Candidate);
        const auto* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Candidate);
        if (!CandidatePawn || !CandidatePawn->IsPlayerControlled() || !TargetASC || TargetASC->HasMatchingGameplayTag(ReelTags::State_Dead)) continue;
        const float Distance = FVector::DistSquared(CandidatePawn->GetActorLocation(), GetPawn()->GetActorLocation());
        if (Distance < BestDistance && LineOfSightTo(Candidate)) { Target = Candidate; BestDistance = Distance; }
    }
    Blackboard->SetValueAsObject(TEXT("TargetActor"), Target);
    Blackboard->SetValueAsBool(TEXT("InAttackRange"), Target && BestDistance <= FMath::Square(AIData->AttackRange));
    bool bRetreat = false;
    if (Target && AIData->bRanged && BestDistance < FMath::Square(AIData->RetreatDistance))
    {
        const FVector Away = (GetPawn()->GetActorLocation() - Target->GetActorLocation()).GetSafeNormal2D();
        if (auto* Nav = UNavigationSystemV1::GetCurrent(GetWorld()))
        {
            // Match AIController::BuildPathfindingQuery's feet-based origin.
            // Capsule-center projection can pick a different floor on stacked geometry.
            const FVector AgentLocation = GetNavAgentLocation();
            const auto* NavData = Nav->GetNavDataForProps(GetNavAgentPropertiesRef(), AgentLocation);
            const float CurrentDistance = FVector::Dist2D(AgentLocation, Target->GetActorLocation());
            const float RetreatStep = FMath::Max(200.f, AIData->RetreatDistance);
            for (const float Angle : {0.f, 45.f, -45.f, 90.f, -90.f})
            {
                if (!NavData) break;
                const FVector Direction = Away.RotateAngleAxis(Angle, FVector::UpVector);
                FNavLocation Point;
                if (!Nav->ProjectPointToNavigation(AgentLocation + Direction * RetreatStep, Point) ||
                    FVector::Dist2D(Point.Location, Target->GetActorLocation()) < CurrentDistance + 100.f) continue;
                FPathFindingQuery Query(this, *NavData, AgentLocation, Point.Location);
                Query.SetAllowPartialPaths(false);
                if (!Nav->TestPathSync(Query)) continue;
                Blackboard->SetValueAsVector(TEXT("RetreatLocation"), Point.Location);
                bRetreat = true;
                break;
            }
        }
    }
    Blackboard->SetValueAsBool(TEXT("TooClose"), bRetreat);
    const auto* TargetASC = Target ? UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Target) : nullptr;
    Blackboard->SetValueAsBool(TEXT("Threat"), TargetASC && AIData->bCanDefend && BestDistance < FMath::Square(250.f) &&
        TargetASC->HasMatchingGameplayTag(ReelTags::State_Attacking));
    if (Target) SetFocus(Target);
    else { ClearFocus(EAIFocusPriority::Gameplay); StopMovement(); }
}
