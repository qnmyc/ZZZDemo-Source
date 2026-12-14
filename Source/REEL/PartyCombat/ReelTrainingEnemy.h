#pragma once
#include "Character/ReelEnemyCharacter.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "PartyCombat/ReelEnemyHitAudio.h"
#include "ReelTrainingEnemy.generated.h"

class USkeletalMesh;
class UAnimSequence;
class UReelDazeComponent;
class UReelDazeAttributeSet;
class AReelTrainingEnemy;
class UReelRWBYBehaviorData;
class UAnimInstance;
class UAudioComponent;
class UNiagaraSystem;
class UNiagaraComponent;
struct FGameplayEventData;

UCLASS(BlueprintType)
class REEL_API UReelTrainingEnemyDefinition : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FName EnemyId;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Parry Presentation") TObjectPtr<UNiagaraSystem> ParryWarningEffect;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Parry Presentation") TObjectPtr<USoundBase> ParryWarningSound;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Parry Presentation") FName ParryWarningSocket;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Parry Presentation") FVector ParryWarningOffset = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Parry Presentation") float ParryWarningScale = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FText DisplayName;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TSubclassOf<AReelTrainingEnemy> EnemyClass;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<USkeletalMesh> Mesh;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimSequence> Idle;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UReelPawnData> PawnData;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bPassive = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UReelRWBYBehaviorData> Behavior;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TSubclassOf<UAnimInstance> AnimClass;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bCanBeKnockedUp = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bCanBeSmashed = false;
    /** Legacy roster keeps its own fall model; ZZZ uses UE CharacterMovement gravity. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bUseLegacyGravity = true;
    // RWBY Vulnerable / Guarded / Immune. REEL's daze cycle owns guard opening.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0", ClampMax="2")) int32 SourceHitState = 0;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bRotateOnHit = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) bool bHitOnlyWhileDazed = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Presentation|Source Audio") TArray<FReelEnemyHitSoundLayer> HitSoundLayers;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<TObjectPtr<UAnimMontage>> GroundHitMontages;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<TObjectPtr<UAnimMontage>> HeavyGroundHitMontages;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<TObjectPtr<UAnimMontage>> GuardedGroundHitMontages;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<TObjectPtr<UAnimMontage>> GuardedAirHitMontages;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<TObjectPtr<UAnimMontage>> RangedGroundHitMontages;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<TObjectPtr<UAnimMontage>> RangedAirHitMontages;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimMontage> RangedVulnerableLoopMontage;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float RangedVulnerableSeconds = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimMontage> StunnedLoopMontage;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimMontage> StunnedRecoverMontage;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimMontage> DeathMontage;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<TObjectPtr<UAnimMontage>> AirHitMontages;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float AirHitRecoverySeconds = .4f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimMontage> SmashMontage;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UAnimMontage> SmashRecoverMontage;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FVector MeshOffset = FVector(0.f, 0.f, -96.f);
    UPROPERTY(EditAnywhere, BlueprintReadOnly) FRotator MeshRotation = FRotator(0.f, -90.f, 0.f);
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MeshScale = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float CapsuleRadius = 45.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float CapsuleHalfHeight = 96.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MaxHealth = 1000.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MaxDaze = 100.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Defense = 0.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) EReelEnemyRank Rank = EReelEnemyRank::Normal;
};

UCLASS()
class REEL_API AReelTrainingEnemy : public AReelEnemyCharacter
{
    GENERATED_BODY()
public:
    AReelTrainingEnemy(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
    virtual void Landed(const FHitResult& Hit) override;
    void Configure(UReelTrainingEnemyDefinition* Data, int32 Generation);
    FVector GetHealthBarLocation() const;
    FVector GetDamageNumberLocation() const;
    uint32 NextAttackSerial() { return ++AttackSerial; }
    void SpawnMinions();
    void SetBurrowed(bool bValue);
    FSimpleMulticastDelegate OnTrainingDeath;
    bool bDestroyImmediatelyOnDeath = false;
    UPROPERTY(ReplicatedUsing=OnRep_Definition, BlueprintReadOnly) TObjectPtr<UReelTrainingEnemyDefinition> Definition;
    UPROPERTY(Replicated, BlueprintReadOnly) int32 SpawnGeneration = 0;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    UFUNCTION() void OnRep_Definition();
    UFUNCTION() void OnRep_Burrowed();
    UPROPERTY(ReplicatedUsing=OnRep_Burrowed) bool bBurrowed = false;
    void Died(const FGameplayEventData* Event);
    void ExplodeAfterDeath();
    UPROPERTY(VisibleAnywhere) TObjectPtr<UReelDazeComponent> Daze;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UReelDazeAttributeSet> DazeAttributes;
    FDelegateHandle DeathHandle;
    FDelegateHandle HitHandle;
    FDelegateHandle DazeHandle;
    FDelegateHandle ParryWarningHandle;
    UPROPERTY(Transient) TObjectPtr<UNiagaraComponent> ParryWarningComponent;
    void ParryWindowChanged(FGameplayTag Tag, int32 Count);
    bool bReportedDeath = false;
    bool bEndingPlay = false;
    bool bPlayingStunLoop = false;
    bool bRangedVulnerable = false;
    bool bRecoveringFromStun = false;
    uint32 AttackSerial = 0;
    FTimerHandle ExplosionTimer;
    FTimerHandle HitReactionTimer;
    uint16 SmashRootMotionId = 0;
    int32 AirHitIndex = 0;
    bool bOwnsHitReaction = false;
    bool bWaitingForSmashLanding = false;
    void FinishHitReaction();
    void ReceivedHit(const FGameplayEventData* Event);
    UFUNCTION(NetMulticast, Unreliable) void PlayHitAudio(int32 Seed);
    TArray<TWeakObjectPtr<UAudioComponent>> ActiveHitAudio;
    void DazeStateChanged(FGameplayTag Tag, int32 Count);
    void BeginHitReaction();
    void PlayStunLoop();
    void PlayRangedVulnerableLoop();
    void StartStunRecovery();
    float RangedLoopSeconds = 0.f;
    void StartSmashRecovery();
    void RemoveSmashMotion();
    UPROPERTY() TArray<TObjectPtr<AReelTrainingEnemy>> Summons;
};

UCLASS()
class REEL_API AReelTrainingEnemySpawner : public AActor
{
    GENERATED_BODY()
public:
    AReelTrainingEnemySpawner();
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TObjectPtr<UReelTrainingEnemyDefinition> Definition;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Encounter") bool bEnabledAtStart = true;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, meta=(ClampMin="0.1")) float ResetSeconds = 3.f;
    UPROPERTY(Replicated, BlueprintReadOnly) TObjectPtr<AReelTrainingEnemy> CurrentEnemy;
    UPROPERTY(Replicated, BlueprintReadOnly) int32 Generation = 0;
    bool SpawnTarget();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    void TargetDied();
    void ResetTarget();
    FTransform InitialTransform;
    FTimerHandle ResetTimer;
    FDelegateHandle DeathHandle;
    bool bResetPending = false;
};
