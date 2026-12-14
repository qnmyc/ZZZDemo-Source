#pragma once
#include "Engine/DataAsset.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "AI/ReelEnemyDetectionVolume.h"
#include "ReelRWBYBehaviorData.generated.h"

class UAnimMontage;
class UBehaviorTree;
class UReelRWBYAttackAbility;
class UReelTrainingEnemyDefinition;

UENUM(BlueprintType)
enum class EReelEnemyHitShape : uint8 { Melee, Radial, Projectile, TargetArea, None };

/** One original coroutine animation stage. Times are relative to this stage. */
USTRUCT(BlueprintType)
struct FReelEnemyActionPhase
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName SourceMethod;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimMontage> Montage;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Duration = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<float> HitTimes;
    /** Original source frame clock and colliders. Empty retains serialized legacy enemy data. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelPartyHitEvent> SourceHits;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FVector2D> SourceParryWindows;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float PlayRate = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EReelEnemyHitShape Shape = EReelEnemyHitShape::Melee;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Damage = 12.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Reach = 180.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Radius = 90.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MoveSpeed = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MoveSeconds = .2f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bTelegraph = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bParryable = false;
    // Exact IsCounterable interval in this source coroutine stage, [start, end).
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FVector2D ParryWindow = FVector2D(-1.f, -1.f);
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bParryEndsOnContact = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bParryRequiresMinimumRange = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0")) float ParryMinimumRange = 0.f;
    bool IsParryWindowOpen(float Seconds) const
    {
        if (!SourceParryWindows.IsEmpty())
            return SourceParryWindows.ContainsByPredicate([Seconds](const FVector2D& Window){return Seconds>=Window.X && Seconds<Window.Y;});
        return ParryWindow.X >= 0. && Seconds >= float(ParryWindow.X) && Seconds < float(ParryWindow.Y);
    }
    float GetParryWindowEnd(float Seconds) const
    {
        for(const auto& Window:SourceParryWindows)if(Seconds>=Window.X && Seconds<Window.Y)return Window.Y;
        return ParryWindow.Y;
    }
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bBurrow = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bSpawnMinions = false;
};

UCLASS(BlueprintType)
class REEL_API UReelRWBYAttackData : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString SourceAbility;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FText DisplayName;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TSubclassOf<UReelRWBYAttackAbility> AbilityClass;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MinRange = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MaxRange = 400.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelEnemyActionPhase> Phases;
};

USTRUCT(BlueprintType)
struct FReelEnemyAttackChain
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Cooldown = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<TObjectPtr<UReelRWBYAttackData>> Actions;
};

USTRUCT(BlueprintType)
struct FReelEnemyHealthPattern
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MinHealth = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float FallbackSeconds = 3.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelEnemyAttackChain> Chains;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FReelEnemyAttackChain Transition;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UReelRWBYAttackData> ResetAction;
};

/** Immutable config only. Aggro, timers and pattern cursors live on the authority controller. */
UCLASS(BlueprintType)
class REEL_API UReelRWBYBehaviorData : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FString SourcePrefab;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UBehaviorTree> BehaviorTree;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<TObjectPtr<UReelRWBYAttackData>> Actions;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UReelRWBYAttackData> CloseRangeAction;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelEnemyHealthPattern> Patterns;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float DetectionRadius = 1600.f;
    /** Source dimensions used only for initial candidate discovery in the UE adapter. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FReelEnemyDetectionVolume> InitialDetectionVolumes;
    bool CanInitiallyDetect(const FTransform& ObserverFeet, const FVector& CandidateFeet) const
    {
        return InitialDetectionVolumes.IsEmpty() || InitialDetectionVolumes.ContainsByPredicate(
            [&ObserverFeet, &CandidateFeet](const FReelEnemyDetectionVolume& Volume) { return Volume.Contains(ObserverFeet, CandidateFeet); });
    }
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float LeashRadius = 2400.f;
    /** UE arena adaptation: acquired players remain pursued throughout a battle. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bPursueAcrossArena = true;
    /** UE encounter activation: spawned battle-wave enemies are already alerted. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bStartEngagedWithArenaPlayers = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MoveSpeed = 280.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float AttackInterval = 3.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float EngagementInterval = .8f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bExplodeOnDeath = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UReelTrainingEnemyDefinition> SummonedEnemy;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="8")) int32 MaxSummons = 4;
};
