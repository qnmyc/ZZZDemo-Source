#pragma once
#include "Subsystems/GameInstanceSubsystem.h"
#include "Engine/TriggerBox.h"
#include "GameFramework/Actor.h"
#include "ReelWorldFlow.generated.h"
class UReelTrainingEnemyDefinition;
class AReelTrainingEnemy;
struct FStreamableHandle;

UCLASS()
class REEL_API UReelWorldFlow : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    bool EnterBattle(UWorld* World);
    void ReturnToWorld(UWorld* World);
    bool FindReturn(const FString& Identity, FTransform& Out) const;
    void Arrived();
    void EnterMainWorld(UWorld* World);
    bool IsTravelling() const { return bTravelling; }
    bool IsBattleParticipant(const FString& Identity) const { return Returns.Contains(Identity); }
    bool IsPreparing(const FString& Map) const { return bTravelling && PendingMap==Map; }
private:
    bool Travel(UWorld* World, const FString& Map);
    TMap<FString,FTransform> Returns;
    bool bTravelling = false;
    double EarliestEntryTime = 0.;
    FString PendingMap;
    TSharedPtr<FStreamableHandle> MapLoad;
    void CommitPreparedTravel(TWeakObjectPtr<UWorld> World);
    FTimerHandle PrepareTimer;
    double PrepareDeadline = 0.;
};

UCLASS()
class REEL_API AReelBattleEntrance : public ATriggerBox
{
    GENERATED_BODY()
public:
    bool CanInteract(const APawn* Pawn) const;
    FVector GetInteractionPoint() const;
    static bool IsInsideInteractionBox(const FVector& Point, const FTransform& Transform, const FVector& Extent);
    UPROPERTY(EditAnywhere, Category="Interaction") FVector PromptOffset = FVector(0.f, 0.f, 120.f);
};

USTRUCT(BlueprintType)
struct FReelEncounterWave
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) TArray<TObjectPtr<UReelTrainingEnemyDefinition>> Enemies;
    UPROPERTY(EditAnywhere) TArray<int32> Counts;
    bool IsValid() const;
};

UCLASS()
class REEL_API AReelWaveEncounter : public AActor
{
    GENERATED_BODY()
public:
    AReelWaveEncounter();
    bool IsComplete() const { return bComplete; }
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    UPROPERTY(EditAnywhere) TArray<FReelEncounterWave> Waves;
    UPROPERTY(EditAnywhere) float WaveDelay = 2.f;
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    void SpawnWave();
    void EnemyEnded(AReelTrainingEnemy* Enemy);
    TArray<TWeakObjectPtr<AReelTrainingEnemy>> Living;
    int32 WaveIndex = 0;
    bool bSpawning = false;
    UPROPERTY(Replicated) bool bComplete = false;
    FTimerHandle NextWaveTimer;
};
