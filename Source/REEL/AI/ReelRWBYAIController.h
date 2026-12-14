#pragma once
#include "AIController.h"
#include "GameplayAbilitySpecHandle.h"
#include "BehaviorTree/BTTaskNode.h"
#include "BehaviorTree/BTService.h"
#include "ReelRWBYAIController.generated.h"

class AReelPartyPlayerState;

class UReelRWBYBehaviorData;
class UReelRWBYAttackData;
class UAbilitySystemComponent;
class UBehaviorTreeComponent;
struct FGameplayEventData;
UENUM()
enum class EReelEnemyTask : uint8 { Disabled, AttackActive, ReturnHome, Idle, Chase, Retreat, Attack, Ready };

UCLASS(Blueprintable)
class REEL_API AReelRWBYAIController : public AAIController
{
    GENERATED_BODY()
public:
    AReelRWBYAIController();
    virtual void UpdateControlRotation(float DeltaTime, bool bUpdatePawn=true) override;
    void RefreshBlackboard(float DeltaSeconds);
    void ExecuteBranch(EReelEnemyTask Branch);
    static bool IsLivingPartyTarget(const AActor* Actor);
    UFUNCTION(BlueprintPure) AActor* GetCombatTarget() const { return Target.Get(); }
    UFUNCTION(BlueprintPure) FName GetDecisionState() const { return DecisionState; }
    UFUNCTION(BlueprintPure, Category="REEL|AI|Debug") AActor* GetPursuitTarget() const { return PursuitTarget.Get(); }
    UFUNCTION(BlueprintPure, Category="REEL|AI|Debug") float GetLastPursuitAcceptanceRadius() const { return PursuitAcceptanceRadius; }
    UFUNCTION(BlueprintPure, Category="REEL|AI|Debug") int32 GetPursuitRequestId() const { return int32(GetCurrentMoveRequestID().GetID()); }
    /** Editor standalone PIE only; starts an already granted attack through its real ability. */
    UFUNCTION(BlueprintCallable, Category="REEL|AI|Debug") bool PreviewAttack(UReelRWBYAttackData* Action, AActor* InTarget);
    UFUNCTION(BlueprintImplementableEvent, Category="REEL|AI") void OnDecisionChanged(FName State);
protected:
    virtual void OnPossess(APawn* Pawn) override;
    virtual void OnUnPossess() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    friend class FReelEnemyPursuitTest;
    void ReceivedHit(const FGameplayEventData* Event);
    void SetDecision(FName State);
    void ReleaseBindings();
    UReelRWBYAttackData* SelectAction();
    bool StartAttack(UReelRWBYAttackData* Action);
    bool HasEngagementTurn() const;
    bool MoveToReachable(const FVector& Point);
    bool FollowCombatTarget(float AcceptanceRadius);
    bool RecoverPursuit();
    bool IsAttackReady(UReelRWBYAttackData* Action,double Now) const;
    void ResetPursuit();
    FVector ProgressLocation=FVector::ZeroVector;
    double ProgressTime=-1.;
    double DetourUntil=0.;
    double LastFailureLog=-10.;
    bool bTryRight=false;
    static FAIMoveRequest MakePursuitRequest(AActor* Goal, float AcceptanceRadius);
    UPROPERTY() TObjectPtr<UBehaviorTreeComponent> Tree;
    UPROPERTY() TObjectPtr<UReelRWBYBehaviorData> Data;
    UPROPERTY() TMap<TObjectPtr<UReelRWBYAttackData>, FGameplayAbilitySpecHandle> GrantedAttacks;
    TWeakObjectPtr<UAbilitySystemComponent> ASC;
    TWeakObjectPtr<AActor> Target;
    TWeakObjectPtr<AReelPartyPlayerState> PursuedPlayer;
    TMap<TWeakObjectPtr<AActor>, float> Aggro;
    TArray<TObjectPtr<UReelRWBYAttackData>> PendingChain;
    UPROPERTY() TObjectPtr<UReelRWBYAttackData> SelectedAction;
    FDelegateHandle HitHandle;
    FVector Home = FVector::ZeroVector;
    double NextAttackAt = 0.;
    double LastAttackAt = -100.;
    double TargetLockedUntil = 0.;
    double FallbackAt = 0.;
    float ChainCooldown = 1.f;
    int32 PatternIndex = INDEX_NONE;
    FName DecisionState;
    double NextDecisionAt = 0.;
    bool bReturningHome = false;
    bool bWasAttacking = false;
    UPROPERTY() TObjectPtr<UReelRWBYAttackData> CandidateAction;
    TWeakObjectPtr<AActor> PursuitTarget;
    float PursuitAcceptanceRadius = -1.f;
};

/** BT owns execution; the controller owns per-enemy state, never the shared tree asset. */
UCLASS()
class REEL_API UReelBTTask_RWBYCombat : public UBTTaskNode
{
    GENERATED_BODY()
public:
    UReelBTTask_RWBYCombat();
    UPROPERTY(EditAnywhere, Category="Combat") EReelEnemyTask Branch = EReelEnemyTask::Idle;
    virtual EBTNodeResult::Type ExecuteTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
    virtual void TickTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
    virtual EBTNodeResult::Type AbortTask(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory) override;
private:
    float SinceUpdate = 0.f;
};

UCLASS()
class REEL_API UReelBTService_EnemyState : public UBTService
{
    GENERATED_BODY()
public:
    UReelBTService_EnemyState();
    virtual void TickNode(UBehaviorTreeComponent& OwnerComp, uint8* NodeMemory, float DeltaSeconds) override;
};
