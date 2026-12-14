#pragma once
#include "AbilitySystem/ReelGameplayAbility.h"
#include "Abilities/Tasks/AbilityTask.h"
#include "ReelRWBYAttackAbility.generated.h"

class UReelRWBYAttackData;
class UReelRWBYAttackAbility;
class UAbilityTask_ApplyRootMotionConstantForce;

UCLASS()
class UReelEnemyActionClock : public UAbilityTask
{
    GENERATED_BODY()
public:
    UReelEnemyActionClock();
    static UReelEnemyActionClock* Start(UReelRWBYAttackAbility* Ability);
    virtual void TickTask(float DeltaTime) override;
};

/** Server-only decisions/hits; GAS replicates the montage to all viewers. */
UCLASS(Blueprintable)
class REEL_API UReelRWBYAttackAbility : public UReelGameplayAbility
{
    GENERATED_BODY()
public:
    UReelRWBYAttackAbility();
    virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event) override;
    virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled) override;
    void Advance(float DeltaTime);
    uint32 GetAttackId() const { return AttackId; }
protected:
    UFUNCTION(BlueprintImplementableEvent, Category="REEL|Enemy") void OnEnemyPhaseStarted(int32 Index);
    UFUNCTION(BlueprintImplementableEvent, Category="REEL|Enemy") void OnEnemyActionEnded(bool Cancelled);
private:
    UFUNCTION() void OnParried(FGameplayEventData Event);
    void StartPhase();
    void Hit(int32 HitIndex);
    void UpdateParryWindow();
    void SetParryWindow(bool bOpen);
    void RefreshParryRecipients();
    UPROPERTY() TObjectPtr<const UReelRWBYAttackData> Data;
    UPROPERTY() TObjectPtr<UAbilityTask_ApplyRootMotionConstantForce> MoveTask;
    TWeakObjectPtr<AActor> Target;
    FVector TargetPoint = FVector::ZeroVector;
    float Elapsed = 0.f;
    int32 PhaseIndex = 0;
    int32 NextHit = 0;
    uint32 AttackId = 0;
    bool bAppliedInvulnerability = false;
    bool bParryWindowOpen = false;
    bool bParryWindowClosedByContact = false;
    FVector PhaseStartPosition = FVector::ZeroVector;
    struct FContinuousContact { int32 Count=0; float NextTime=0.f; };
    TMap<int32,TMap<TWeakObjectPtr<AActor>,FContinuousContact>> ContinuousContacts;
    TMap<FName,FTransform> SourceAnchors;
};
