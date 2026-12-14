#pragma once

#include "Subsystems/GameInstanceSubsystem.h"
#include "CommonUserSubsystem.h"
#include "ReelSessionSubsystem.generated.h"

class UCommonSession_SearchSessionRequest;
struct FOnlineResultInformation;

/** REEL room presentation and local-login adapter. Session operations remain in Lyra's CommonUser plugin. */
UCLASS()
class REEL_API UReelSessionSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    FSimpleMulticastDelegate OnChanged;
    void Host(APlayerController* Player);
    void Find(APlayerController* Player);
    void Join(APlayerController* Player, int32 Index);
    void Leave(APlayerController* Player);
    void Reconnect(APlayerController* Player);
    const TArray<FString>& GetRooms() const { return Rooms; }
    const FString& GetStatus() const { return Status; }
    bool IsBusy() const { return bBusy; }
    void UpdateRoomStatus(const FString& Message) { SetStatus(Message); }
private:
    enum class EPending : uint8 { None, Host, Find };
    void Begin(APlayerController* Player, EPending Operation);
    void Execute();
    void SetStatus(const FString& Text, bool bInBusy = false);
    UFUNCTION() void UserInitialized(const UCommonUserInfo* UserInfo, bool bSuccess, FText Error,
        ECommonUserPrivilege RequestedPrivilege, ECommonUserOnlineContext OnlineContext);
    void Created(const FOnlineResultInformation& Result);
    void Joined(const FOnlineResultInformation& Result);
    void SearchFinished(bool bSuccess, const FText& Error);
    void BeforeTravel(FString& URL);
    void NetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error);
    void TravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error);
    void MapLoaded(UWorld* World);
    bool CanStartRoom(APlayerController* Player);
    void SelectProfile(APlayerController* Player);
    FString ReturnMap() const;
    UPROPERTY(Transient) TObjectPtr<UCommonSession_SearchSessionRequest> Search;
    TWeakObjectPtr<APlayerController> Requester;
    TArray<FString> Rooms;
    FString Status = TEXT("局域网联机  ·  在线服务未配置");
    FString LastServerURL;
    EPending Pending = EPending::None;
    bool bBusy = false;
    bool bPartyRoom = false;
    bool bReturnToPartyAfterFailure = false;
    FDelegateHandle CreateHandle, JoinHandle, TravelHandle, FailureHandle;
    FDelegateHandle TravelFailureHandle, MapLoadedHandle;
};
