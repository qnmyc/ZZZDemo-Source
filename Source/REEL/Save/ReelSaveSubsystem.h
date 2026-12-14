#pragma once
#include "Subsystems/GameInstanceSubsystem.h"
#include "Save/ReelSaveGame.h"
#include "ReelSaveSubsystem.generated.h"

class APlayerController;
class AReelPlayerState;

/** Aura save/profile/world separation; party state is owned by the authoritative host. */
UCLASS()
class REEL_API UReelSaveSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    static FString PlayerKey(const AReelPlayerState* PS);
    static FReelSavedPlayer CapturePlayer(AReelPlayerState* PS);
    static bool ValidatePlayer(AReelPlayerState* PS, const FReelSavedPlayer& Saved);
    static bool RestorePlayer(AReelPlayerState* PS, const FReelSavedPlayer& Saved);
    UReelSaveGame* Capture(UWorld* World);
    bool Validate(UWorld* World, const UReelSaveGame* Save) const;
    bool Apply(UWorld* World, UReelSaveGame* Save);
    bool SaveParty(APlayerController* Requester, const FString& Slot);
    bool LoadParty(APlayerController* Requester, const FString& Slot);
    FString DescribeSlots() const;
    void RememberPlayer(AReelPlayerState* PS);
    void RestoreRemembered(AReelPlayerState* PS);
    void PrepareTravel(UWorld* World, const FString& Destination = FString());
    void WorldReady(UWorld* World);
    static FString CurrentMap(UWorld* World);
    FString LastError;
private:
    const FReelSavedPlayer* FindPlayer(const UReelSaveGame* Save, AReelPlayerState* PS) const;
    bool IsHost(APlayerController* PC) const;
    UPROPERTY() TObjectPtr<UReelSaveGame> PendingTravel;
    UPROPERTY() TArray<FReelSavedPlayer> ReconnectPlayers;
    UPROPERTY() TArray<FReelSavedMap> MapHistory;
    TWeakObjectPtr<UWorld> RestoredWorld;
    TSet<FString> RestoredKeys;
};
