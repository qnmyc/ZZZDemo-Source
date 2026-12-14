#pragma once
#include "GameFramework/GameModeBase.h"
#include "ReelFoundationGameMode.generated.h"
class UReelCharacterRoster;
class AReelGASPlayerController;
struct FStreamableHandle;
UCLASS()
class REEL_API AReelFoundationGameMode : public AGameModeBase
{
    GENERATED_BODY()
public:
    AReelFoundationGameMode();
    virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
    virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;
    bool IsCharacterContentReady() const { return bCharacterContentReady; }
    virtual UClass* GetDefaultPawnClassForController_Implementation(AController* InController) override;
    bool SwitchCharacter(AReelGASPlayerController* Controller, int32 Index);
    virtual void QueueCombatRespawn(ACharacter* DeadCharacter);
    int32 FindCharacterIndex(FName CharacterId) const;
    virtual void Logout(AController* Exiting) override;
    virtual void RestartPlayer(AController* NewPlayer) override;
    virtual void StartPlay() override;
    bool IsAllowedMap(const FString& Map) const;
    bool TravelToNextMap();
protected:
    UPROPERTY(EditDefaultsOnly, Category="Travel") TArray<TSoftObjectPtr<UWorld>> TravelMaps;
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="REEL|Characters")
    TSoftObjectPtr<UReelCharacterRoster> CharacterRoster;
private:
    void OnCharacterContentLoaded();
    UPROPERTY(Transient)
    TObjectPtr<UReelCharacterRoster> LoadedCharacterRoster;
    TSharedPtr<FStreamableHandle> CharacterContentHandle;
    bool bCharacterContentReady = false;
};
