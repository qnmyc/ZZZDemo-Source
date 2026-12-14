#pragma once

#include "BehaviorTree/BTService.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BehaviorTree/Decorators/BTDecorator_Blackboard.h"
#include "BehaviorTree/Tasks/BTTask_MoveTo.h"
#include "ReelBehaviorNodes.generated.h"

UCLASS()
class REEL_API UReelBTService_CombatState : public UBTService
{
    GENERATED_BODY()
public:
    UReelBTService_CombatState();
protected:
    virtual void TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
};

UCLASS()
class REEL_API UReelBTTask_CombatAction : public UBTTaskNode
{
    GENERATED_BODY()
public:
    UReelBTTask_CombatAction();
    UPROPERTY(EditAnywhere, Category="Combat") bool bDefend = false;
protected:
    virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
    virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
    virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
private:
    void CancelAction(UBehaviorTreeComponent& OwnerComp);
    float Elapsed = 0.f;
};

UCLASS()
class REEL_API UReelBTDecorator_CombatFlag : public UBTDecorator_Blackboard
{
    GENERATED_BODY()
public:
    void Configure(FName KeyName, bool bExpected);
};

UCLASS()
class REEL_API UReelBTTask_Chase : public UBTTask_MoveTo
{
    GENERATED_BODY()
public:
    UReelBTTask_Chase();
};

UCLASS()
class REEL_API UReelBTTask_Retreat : public UBTTask_MoveTo
{
    GENERATED_BODY()
public:
    UReelBTTask_Retreat();
};
