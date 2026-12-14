#pragma once
#include "Components/ActorComponent.h"
#include "GameplayEffectTypes.h"
#include "GameplayEffect.h"
#include "Combat/ReelAttackRange.h"
#include "ReelCombatComponent.generated.h"
class UReelAbilitySystemComponent;
class UReelMeleeData;
class UReelAttackAbility;
class USkeletalMeshComponent;
UENUM(BlueprintType) enum class EReelCombatOutcome : uint8 { Hit, Blocked, Parried, Evaded };
USTRUCT() struct FReelCombatFeedback
{
    GENERATED_BODY()
    UPROPERTY() uint16 Sequence = 0;
    UPROPERTY() EReelCombatOutcome Outcome = EReelCombatOutcome::Hit;
};
struct FGameplayEventData;

// 管理攻击实例、命中窗口和战斗结果。动画通知对象不保存每个角色的可变状态。
UCLASS(ClassGroup=(REEL), meta=(BlueprintSpawnableComponent))
class REEL_API UReelCombatComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    FSimpleMulticastDelegate OnFeedbackChanged;
    UReelCombatComponent();
    void Initialize(UReelAbilitySystemComponent* ASC, UReelMeleeData* InData);
    void Uninitialize();
    bool BeginAttack(bool bRadial = false);
    void SetActiveAttack(UReelAttackAbility* Ability);
    void SetComboWindow(bool bOpen);
    void SetCancelWindow(bool bOpen) { bCancelWindow = bOpen; }
    bool CanCancelAttack() const { return bCancelWindow; }
    int32 GetActiveComboIndex() const;
    void PrepareAttackWarp();
    EReelCombatOutcome GetLastOutcome() const { return Feedback.Outcome; }
    double GetFeedbackTime() const { return FeedbackTime; }
    void EndAttack();
    void SetTraceMesh(USkeletalMeshComponent* Mesh);
    void SetSourceRanges(const TArray<FReelAttackRange>& Ranges, AActor* Primary);
    void SetSourceRangeTime(float Time) { SourceRangeTime = Time; }
    void OpenHitWindow();
    void TraceHitWindow();
    void CloseHitWindow();
    UReelMeleeData* GetCombatData() const { return Data; }
    UFUNCTION(BlueprintPure) bool IsDead() const { return bDead; }
    bool IsAttackActive() const { return bAttackActive; }
    bool IsHitWindowOpen() const { return bHitWindowOpen; }
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    void OnHit(const FGameplayEventData* Event);
    void OnDeath(const FGameplayEventData* Event);
    void OnResolution(const FGameplayEventData* Event);
    void OnStunChanged(FGameplayTag Tag, int32 Count);
    void OnBlockChanged(FGameplayTag Tag, int32 Count);
    void SetFeedback(EReelCombatOutcome Outcome);
    UFUNCTION() void OnRep_Feedback();
    UFUNCTION() void OnRep_Warp();
    UFUNCTION() void OnRep_Dead();
    UFUNCTION(NetMulticast, Unreliable) void MulticastHitReaction();
    UPROPERTY(ReplicatedUsing=OnRep_Dead) bool bDead = false;
    UPROPERTY(Transient) TObjectPtr<UReelMeleeData> Data;
    TWeakObjectPtr<UReelAbilitySystemComponent> AbilitySystem;
    FDelegateHandle HitHandle, DeathHandle;
    FDelegateHandle BlockHandle, ParryHandle, EvadeHandle, StunHandle, BlockStateHandle;
    TWeakObjectPtr<UReelAttackAbility> ActiveAttack;
    TWeakObjectPtr<USkeletalMeshComponent> TraceMesh;
    UPROPERTY(ReplicatedUsing=OnRep_Feedback) FReelCombatFeedback Feedback;
    UPROPERTY(ReplicatedUsing=OnRep_Warp) FTransform AttackWarpTransform;
    double FeedbackTime = -100.;
    float OriginalWalkSpeed = 500.f;
    bool bCancelWindow = false, bRadialAttack = false;
    bool bAttackActive = false;
    bool bHitWindowOpen = false;
    FVector PreviousTracePosition = FVector::ZeroVector;
    FVector PreviousTraceEnd = FVector::ZeroVector;
    TSet<TWeakObjectPtr<AActor>> HitActors;
    TArray<FReelAttackRange> SourceRanges;
    TWeakObjectPtr<AActor> SourcePrimary;
    float SourceRangeTime = 0.f;
};
