#pragma once
#include "AbilitySystem/ReelGameplayAbility.h"
#include "Abilities/Tasks/AbilityTask.h"
#include "PartyCombat/ReelPartyActionMotion.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "PartyCombat/ReelSourceTargetingRuntime.h"
#include "ReelPartyActionAbility.generated.h"

class UAbilityTask_PlayMontageAndWait;
class UAbilityTask_WaitInputRelease;
class AReelPartyMemberState;
class UReelPartyActionAbility;
class AReelPartyEcho;
class UAbilityTask_ApplyRootMotionMoveToActorForce;

/** The ability owns the phase token. A clock from an ended phase cannot close a later window. */
UCLASS()
class REEL_API UReelPartyActionClock : public UAbilityTask
{
    GENERATED_BODY()
public:
    UReelPartyActionClock();
    static UReelPartyActionClock* Start(UReelPartyActionAbility* Ability, uint32 Token);
    virtual void TickTask(float DeltaTime) override;
private:
    uint32 PhaseToken = 0;
};

UCLASS(Blueprintable)
class REEL_API UReelPartyActionAbility : public UReelGameplayAbility
{
    GENERATED_BODY()
public:
    UReelPartyActionAbility();
    virtual bool CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        const FGameplayTagContainer* Source = nullptr, const FGameplayTagContainer* Target = nullptr, FGameplayTagContainer* Relevant = nullptr) const override;
    virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event) override;
    virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
        FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled) override;
    virtual bool CheckCost(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info, FGameplayTagContainer* Relevant = nullptr) const override;
    virtual void ApplyCost(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info, FGameplayAbilityActivationInfo Activation) const override;
    virtual bool CheckCooldown(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info, FGameplayTagContainer* Relevant = nullptr) const override;
    virtual void ApplyCooldown(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info, FGameplayAbilityActivationInfo Activation) const override;
    void UpdatePhase(float DeltaTime, uint32 Token);
    void FaceDirection(float Yaw, float DegreesPerSecond, float DeltaSeconds, FName Source);
    bool CanYieldTo(EReelPartyAction Kind) const;
    float GetInputBufferSeconds(EReelPartyAction NextAction) const;
    bool HasInputContinuation() const { return IsInputCombo(); }
    void CaptureSourceEntry(const UReelPartyActionAbility* Previous,const UReelCombatActionData* Next);
    bool CanSwitchOut() const;
    void SwitchedOut();
    bool ResolvePerfectDodge(const AActor* Source, uint32 IncomingAttackId);
    void BeginParryEntry(AActor* Source, uint32 IncomingAttackId);
    void CompleteCameraEntry();
    FVector ChainApproachVelocity(const FVector& RootDelta, float Seconds) const;
    bool IsWaitingForCameraEntry() const { return bWaitingForEntry && GetKind() != EReelPartyAction::DefensiveAssist; }
    bool IsWaitingForParryEntry() const { return bWaitingForEntry && GetKind() == EReelPartyAction::DefensiveAssist; }
    EReelPartyAction GetKind() const { return ActionData ? ActionData->Kind : EReelPartyAction::Basic; }
    uint32 GetActionInstance() const { return ActionInstance; }
    float GetPhaseFraction() const;
    bool IsInAuthoredLift() const;
    bool HasLocomotionConstraint(FGameplayTag Tag) const;
    void Landed();
    UPROPERTY(BlueprintReadOnly) TObjectPtr<const UReelCombatActionData> ActionData;
    UPROPERTY(BlueprintReadOnly) int32 PhaseIndex = 0;
protected:
    UFUNCTION(BlueprintImplementableEvent, Category="REEL|Action") void OnPhaseStarted(int32 Index);
    UFUNCTION(BlueprintImplementableEvent, Category="REEL|Action") void OnActionFinished(bool bCancelled);
private:
    static const UReelCombatActionData* DataFor(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info);
    void PlayPhase();
    void StartActionPhases();
    void ReleaseParryPose();
    void UpdateParryApproach(float DeltaTime);
    bool CanReachParryTarget() const;
    void CompleteParryApproach();
    UFUNCTION() void ParryTravelFinished(bool bReached, bool bTimedOut, FVector Location);
    UPROPERTY() TObjectPtr<UAbilityTask_ApplyRootMotionMoveToActorForce> ParryTravel;
    TWeakObjectPtr<AActor> ParryTarget;
    TWeakObjectPtr<AActor> SourceAttackTarget;
    uint32 ReservedAttackId = 0;
    bool bWaitingForEntry = false;
    float ParryElapsed = 0.f;
    float ParryTravelLimit = 0.f;
    void ResumeDeferredEntry();
    void PollEntryConfirmation();
    void EntryTimedOut();
    FTimerHandle EntryDeadlineTimer;
    FTimerHandle EntryConfirmationTimer;
    double EntryConfirmationDeadline = 0.;
    FTimerHandle EntryBindingTimer;
    double EntryBindingDeadline = 0.;
    void ListenForCombo();
    void DetachPhaseMontageTask();
    void ListenForRelease();
    void UpdatePhaseStates();
    void UpdateSourceTargeting(float DeltaTime);
    FReelSourceTargetingRuntime SourceTargetingRuntime;
    void UpdatePhaseAnchors();
    void UpdatePersistentHits(float PreviousSourceTime,float SourceTime);
    void ClearPhaseStates();
    void TryCombo();
    bool IsInputCombo() const;
    FName GetSourceExitTo(EReelPartyAction Next) const;
    FActiveGameplayEffectHandle ApplyState(FGameplayTag Tag, float Duration);
    UFUNCTION() void ComboPressed(float Waited);
    UFUNCTION() void HeldInputReleased(float Waited);
    UFUNCTION() void MontageCompleted();
    UFUNCTION() void PhaseCompleted();
    UFUNCTION() void Interrupted();
    UFUNCTION() void MeleeHit(FGameplayEventData Event);
    UPROPERTY() TObjectPtr<UAbilityTask_PlayMontageAndWait> MontageTask;
    UPROPERTY() TObjectPtr<UAbilityTask_WaitInputRelease> ReleaseTask;
    UPROPERTY() TObjectPtr<UReelPartyActionClock> ClockTask;
    UPROPERTY() TObjectPtr<UAnimMontage> ActiveMontage;
    UPROPERTY() TObjectPtr<AReelPartyEcho> Echo;
    TWeakObjectPtr<AReelPartyMemberState> Member;
    FReelPartyActionMotion Motion;
    FGameplayEffectSpecHandle DamageSpec;
    TArray<FActiveGameplayEffectHandle> StateEffects;
    TMap<int32,FActiveGameplayEffectHandle> PhaseStateEffects;
    TMap<FName,FTransform> PhaseAnchors;
    TMap<FName,float> ActionProgress;
    int32 NextProgressEvent = 0;
    struct FPersistentTargetHit { int32 Count=0; float NextTime=0.f; };
    TMap<int32,TMap<TWeakObjectPtr<AActor>,FPersistentTargetHit>> PersistentHits;
    TSet<FString> PerfectDodgedAttacks;
    uint32 ActionInstance = 0;
    uint32 PhaseToken = 0;
    float PhaseElapsed = 0.f;
    float PhaseDuration = 1.f;
    float BufferedAt = -100.f;
    double LastInputRealTime = -100.;
    bool bBuffered = false;
    bool bInputHeld = false;
    bool bFinishingOutgoing = false;
    bool bEnding = false;
    int32 NextShotIndex = 0;
    bool bNeedsInitialTarget = true;
    FName PendingSourceEntry;
    bool bPhaseLanded = false;
    bool bEchoIndependent = false;
    bool bParryRecoilStarted = false;
    bool bParryPoseHeld = false;
};

/** Coordinator-authorized entry starts on the server, including for remote players. */
UCLASS()
class REEL_API UReelPartyEntryAbility : public UReelPartyActionAbility
{
    GENERATED_BODY()
public:
    UReelPartyEntryAbility();
};
