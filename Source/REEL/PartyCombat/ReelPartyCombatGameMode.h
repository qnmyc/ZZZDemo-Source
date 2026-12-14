#pragma once
#include "Game/ReelFoundationGameMode.h"
#include "Player/ReelGASPlayerController.h"
#include "ReelPartyCombatGameMode.generated.h"

class UReelPartyDefinition;
class AReelBattleEntrance;
struct FStreamableHandle;

UCLASS()
class REEL_API AReelPartyPlayerController : public AReelGASPlayerController
{
    GENERATED_BODY()
public:
    UFUNCTION(Client, Reliable) void ClientServerAccepted();
    UFUNCTION(Client, Reliable) void ClientPrepareMap(const FString& Map);
    UFUNCTION(Server, Reliable) void ServerMapPrepared(const FString& Map);
    FString PreparedMap;
    UFUNCTION(Server, Reliable) void ServerOpenPartyRoom();
    UFUNCTION(Client, Reliable) void ClientRoomStatus(const FString& Message);
    void RequestEnterBattle();
    void RequestBattleReturn();
    bool CanConfirmBattleReturn() const;
    AReelBattleEntrance* FindNearbyBattleEntrance() const;
    void SetCityRunInput(bool bHeld);
    void BeginBattleArrival(float GraceSeconds);
    bool IsWaitingForBattleEntry() const { return bWaitingForBattleEntry; }
protected:
    virtual void SetPawn(APawn* InPawn) override;
    virtual void SetupInputComponent() override;
    virtual bool UsesLegacyCombatBindings() const override { return false; }
    virtual void ShowRooms() override;
private:
    UFUNCTION(Server, Reliable) void ServerEnterBattle();
    UFUNCTION(Server, Reliable) void ServerBattleReturn();
    void ToggleCityGait();
    void BeginCityRun();
    void EndCityRun();
    void ApplyCityGait();
    bool bCityRunToggle = false;
    bool bCityRunHeld = false;
    void CheckBattleArrival();
    bool bWaitingForBattleEntry = false;
    float EntryGraceSeconds = 0.f;
    FTimerHandle EntryTimer;
};

UCLASS()
class REEL_API AReelPartyCombatGameMode : public AReelFoundationGameMode
{
    GENERATED_BODY()
public:
    AReelPartyCombatGameMode();
    UPROPERTY(EditDefaultsOnly, BlueprintReadOnly) TSoftObjectPtr<UReelPartyDefinition> PartyDefinition;
    // Distance to the first wave centre. Actual enemy slots are also checked when present.
    UPROPERTY(EditDefaultsOnly, Category="Combat|Entry", meta=(ClampMin="0")) float OpeningDistance = 2400.f;
    UPROPERTY(EditDefaultsOnly, Category="Combat|Entry", meta=(ClampMin="0")) float EntryGraceSeconds = 1.25f;
    virtual void InitGame(const FString& MapName, const FString& Options, FString& Error) override;
    virtual void StartPlay() override;
    virtual void HandleStartingNewPlayer_Implementation(APlayerController* Player) override;
    virtual void RestartPlayer(AController* Player) override;
    virtual void Logout(AController* Exiting) override;
    virtual void PreLogin(const FString& Options, const FString& Address, const FUniqueNetIdRepl& UniqueId, FString& ErrorMessage) override;
    virtual void PostLogin(APlayerController* NewPlayer) override;
    virtual FString InitNewPlayer(APlayerController* Player, const FUniqueNetIdRepl& UniqueId,
        const FString& Options, const FString& Portal = TEXT("")) override;
    virtual void QueueCombatRespawn(ACharacter* DeadCharacter) override;
protected:
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    void PartyContentReady();
    UPROPERTY() TObjectPtr<UReelPartyDefinition> LoadedDefinition;
    TSharedPtr<FStreamableHandle> PartyLoadHandle;
    FDelegateHandle RoomCreateHandle;
    void RoomCreated(FName SessionName,bool bSuccess);
};
