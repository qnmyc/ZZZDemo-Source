#pragma once

#include "GameFramework/Actor.h"
#include "ReelEncounterDirector.generated.h"

class AReelEnemyCharacter;
class APlayerController;

/** Explicitly started training encounter; actors and decisions exist only on the server. */
UCLASS()
class REEL_API AReelEncounterDirector : public AActor
{
    GENERATED_BODY()
public:
    FSimpleMulticastDelegate OnEncounterChanged;
    AReelEncounterDirector();
    bool StartEncounter(APlayerController* Player);
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    int32 GetAliveCount() const { return AliveCount; }
    int32 GetWave() const { return Wave; }
    bool IsActive() const { return bActive; }
    void RestoreWave(int32 InWave) { if (HasAuthority() && !bActive) { Wave = FMath::Max(0,InWave); OnRep_Encounter(); ForceNetUpdate(); } }

    UPROPERTY(EditAnywhere, Category="Encounter") TArray<TSubclassOf<AReelEnemyCharacter>> EnemyClasses;
private:
    UFUNCTION() void OnRep_Encounter();
    UPROPERTY(ReplicatedUsing=OnRep_Encounter) int32 AliveCount = 0;
    UPROPERTY(ReplicatedUsing=OnRep_Encounter) int32 Wave = 0;
    UPROPERTY(ReplicatedUsing=OnRep_Encounter) bool bActive = false;
    TArray<TWeakObjectPtr<AReelEnemyCharacter>> Enemies;
};
