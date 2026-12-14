#include "AI/ReelBehaviorNodes.h"
#include "AI/ReelAIController.h"
#include "AI/ReelEnemyAIData.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/ReelAdvancedAbilities.h"
#include "BehaviorTree/BehaviorTreeComponent.h"
#include "GameFramework/Pawn.h"

UReelBTService_CombatState::UReelBTService_CombatState()
{
    NodeName = TEXT("Update perception and GAS combat state");
    Interval = .1f;
    RandomDeviation = 0.f;
}
void UReelBTService_CombatState::TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
    Super::TickNode(OwnerComp, NodeMemory, DeltaSeconds);
    if (auto* AI = Cast<AReelAIController>(OwnerComp.GetAIOwner())) AI->RefreshCombatState();
}

UReelBTTask_CombatAction::UReelBTTask_CombatAction()
{
    NodeName = TEXT("Activate GAS combat action");
    bNotifyTick = true;
    bCreateNodeInstance = true;
}
EBTNodeResult::Type UReelBTTask_CombatAction::ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    auto* AI = Cast<AReelAIController>(OwnerComp.GetAIOwner());
    APawn* Pawn = AI ? AI->GetPawn() : nullptr;
    auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Pawn);
    AActor* Target = AI ? AI->GetCombatTarget() : nullptr;
    if (!Pawn || !ASC || !Target || ASC->HasMatchingGameplayTag(ReelTags::State_Dead) || ASC->HasMatchingGameplayTag(ReelTags::State_Stunned)) return EBTNodeResult::Failed;
    Pawn->SetActorRotation(FRotator(0.f, (Target->GetActorLocation() - Pawn->GetActorLocation()).Rotation().Yaw, 0.f));
    AI->StopMovement();
    Elapsed = 0.f;
    bool bActivated;
    if (bDefend)
    {
        bActivated = ASC->TryActivateAbilitiesByTag(FGameplayTagContainer(ReelTags::Ability_Dodge));
        if (!bActivated)
            if (auto* Spec = ASC->FindAbilitySpecFromClass(UReelBlockAbility::StaticClass()))
            {
                // The shared block ability waits for input release. AI owns that
                // simulated hold until this behavior task finishes or is aborted.
                Spec->InputPressed = true;
                bActivated = ASC->TryActivateAbility(Spec->Handle);
                if (!bActivated) Spec->InputPressed = false;
            }
    }
    else
    {
        const FGameplayTag Tag = AI->GetAIData()->bRanged ? ReelTags::Ability_Attack_Ranged : ReelTags::Ability_Attack_Light;
        bActivated = ASC->TryActivateAbilitiesByTag(FGameplayTagContainer(Tag));
    }
    return bActivated ? EBTNodeResult::InProgress : EBTNodeResult::Failed;
}
void UReelBTTask_CombatAction::TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds)
{
    Elapsed += DeltaSeconds;
    auto* AI = OwnerComp.GetAIOwner();
    auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(AI ? AI->GetPawn() : nullptr);
    if (!ASC || ASC->HasMatchingGameplayTag(ReelTags::State_Dead) || ASC->HasMatchingGameplayTag(ReelTags::State_Stunned))
    {
        CancelAction(OwnerComp);
        FinishLatentTask(OwnerComp, EBTNodeResult::Failed);
    }
    else if ((bDefend && Elapsed >= .45f) || (!bDefend && !ASC->HasMatchingGameplayTag(ReelTags::State_Attacking)))
    {
        if (bDefend) CancelAction(OwnerComp);
        FinishLatentTask(OwnerComp, EBTNodeResult::Succeeded);
    }
}
void UReelBTTask_CombatAction::CancelAction(UBehaviorTreeComponent& OwnerComp)
{
    auto* AI = OwnerComp.GetAIOwner();
    if (auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(AI ? AI->GetPawn() : nullptr))
    {
        FGameplayTagContainer Cancel;
        Cancel.AddTag(bDefend ? ReelTags::Ability_Block : ReelTags::Ability_Attack);
        if (bDefend) Cancel.AddTag(ReelTags::Ability_Dodge);
        ASC->CancelAbilities(&Cancel);
        if (bDefend)
            if (auto* Spec = ASC->FindAbilitySpecFromClass(UReelBlockAbility::StaticClass())) Spec->InputPressed = false;
    }
}
EBTNodeResult::Type UReelBTTask_CombatAction::AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory)
{
    CancelAction(OwnerComp);
    return EBTNodeResult::Aborted;
}

void UReelBTDecorator_CombatFlag::Configure(FName KeyName, bool bExpected)
{
    BlackboardKey.SelectedKeyName = KeyName;
    OperationType = uint8(bExpected ? EBasicKeyOperation::Set : EBasicKeyOperation::NotSet);
#if WITH_EDITORONLY_DATA
    BasicOperation = bExpected ? EBasicKeyOperation::Set : EBasicKeyOperation::NotSet;
#endif
    FlowAbortMode = EBTFlowAbortMode::Both;
}

UReelBTTask_Chase::UReelBTTask_Chase()
{
    NodeName = TEXT("Chase perceived player");
    BlackboardKey.SelectedKeyName = TEXT("TargetActor");
    AcceptableRadius = FValueOrBBKey_Float(80.f);
    bObserveBlackboardValue = true;
}
UReelBTTask_Retreat::UReelBTTask_Retreat()
{
    NodeName = TEXT("Maintain ranged combat distance");
    BlackboardKey.SelectedKeyName = TEXT("RetreatLocation");
    AcceptableRadius = 40.f;
    bObserveBlackboardValue = true;
}
