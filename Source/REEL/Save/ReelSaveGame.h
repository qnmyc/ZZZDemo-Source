#pragma once
#include "GameFramework/SaveGame.h"
#include "Progression/ReelProgressionComponent.h"
#include "ReelSaveGame.generated.h"

USTRUCT()
struct FReelSavedAmmo
{
    GENERATED_BODY()
    UPROPERTY() FName WeaponId;
    UPROPERTY() int32 Magazine = 0;
    UPROPERTY() int32 Reserve = 0;
};
USTRUCT()
struct FReelSavedPlayer
{
    GENERATED_BODY()
    UPROPERTY() FString PlayerKey;
    UPROPERTY() bool bHost = false;
    UPROPERTY() FReelProgressState Progress;
    UPROPERTY() FName CharacterId = TEXT("Quinn1");
    UPROPERTY() FName WeaponId;
    UPROPERTY() TArray<FReelSavedAmmo> Inventory;
    UPROPERTY() float Health = 100.f;
    UPROPERTY() float Rage = 0.f;
    UPROPERTY() FTransform Transform;
    UPROPERTY() FName CheckpointId;
    UPROPERTY() FTransform CheckpointTransform;
    UPROPERTY() bool bHasCheckpoint = false;
    UPROPERTY() bool bUseSpawnPoint = false;
};
USTRUCT()
struct FReelSavedActor
{
    GENERATED_BODY()
    UPROPERTY() FName Id;
    UPROPERTY() bool bFlag = false;
};
USTRUCT()
struct FReelSavedMap
{
    GENERATED_BODY()
    UPROPERTY() FString Map;
    UPROPERTY() TArray<FReelSavedActor> Actors;
    UPROPERTY() int32 EncounterWave = 0;
};

/** Stable values only: no ASC, Actor references or live gameplay handles. */
UCLASS()
class REEL_API UReelSaveGame : public USaveGame
{
    GENERATED_BODY()
public:
    UPROPERTY() int32 Version = 1;
    UPROPERTY() FString Map;
    UPROPERTY() FDateTime SavedAt;
    UPROPERTY() TArray<FReelSavedPlayer> Players;
    UPROPERTY() TArray<FReelSavedActor> Actors;
    UPROPERTY() int32 EncounterWave = 0;
    UPROPERTY() TArray<FReelSavedMap> Maps;
};
