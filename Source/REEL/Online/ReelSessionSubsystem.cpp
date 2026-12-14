#include "Online/ReelSessionSubsystem.h"
#include "Online/ReelServerConnection.h"
#include "CommonSessionSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Save/ReelSaveSubsystem.h"
#include "Engine/AssetManager.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "OnlineSubsystemUtils.h"
#include "OnlineSessionSettings.h"
#include "Online/OnlineSessionNames.h"
#include "Interfaces/OnlineSessionInterface.h"
#include "PartyCombat/ReelPartyCombatGameMode.h"
#include "UObject/UObjectGlobals.h"
#include "TimerManager.h"
#include "Misc/PackageName.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

namespace ReelRooms
{
    constexpr const TCHAR* PartyMap = TEXT("/Game/REEL/Maps/MainWorld");
    constexpr const TCHAR* LegacyMap = TEXT("/Game/ThirdPerson/Lvl_ThirdPerson");
    constexpr const TCHAR* PartyMode = TEXT("REEL.Party.v1");
}

void UReelSessionSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
    Super::Initialize(Collection);
    Collection.InitializeDependency<UCommonUserSubsystem>();
    Collection.InitializeDependency<UCommonSessionSubsystem>();
    auto* Users = GetGameInstance()->GetSubsystem<UCommonUserSubsystem>();
    Users->OnUserInitializeComplete.AddDynamic(this, &ThisClass::UserInitialized);
    auto* Sessions = GetGameInstance()->GetSubsystem<UCommonSessionSubsystem>();
    CreateHandle = Sessions->OnCreateSessionCompleteEvent.AddUObject(this, &ThisClass::Created);
    JoinHandle = Sessions->OnJoinSessionCompleteEvent.AddUObject(this, &ThisClass::Joined);
    TravelHandle = Sessions->OnPreClientTravelEvent.AddUObject(this, &ThisClass::BeforeTravel);
    FailureHandle = GEngine->OnNetworkFailure().AddUObject(this, &ThisClass::NetworkFailure);
    TravelFailureHandle = GEngine->OnTravelFailure().AddUObject(this, &ThisClass::TravelFailure);
    MapLoadedHandle = FCoreUObjectDelegates::PostLoadMapWithWorld.AddUObject(this, &ThisClass::MapLoaded);
}
void UReelSessionSubsystem::Deinitialize()
{
    if (Search) Search->OnSearchFinished.RemoveAll(this);
    if (auto* Users = GetGameInstance()->GetSubsystem<UCommonUserSubsystem>())
        Users->OnUserInitializeComplete.RemoveDynamic(this, &ThisClass::UserInitialized);
    if (auto* Sessions = GetGameInstance()->GetSubsystem<UCommonSessionSubsystem>())
    {
        Sessions->OnCreateSessionCompleteEvent.Remove(CreateHandle);
        Sessions->OnJoinSessionCompleteEvent.Remove(JoinHandle);
        Sessions->OnPreClientTravelEvent.Remove(TravelHandle);
    }
    GEngine->OnNetworkFailure().Remove(FailureHandle);
    GEngine->OnTravelFailure().Remove(TravelFailureHandle);
    FCoreUObjectDelegates::PostLoadMapWithWorld.Remove(MapLoadedHandle);
    Super::Deinitialize();
}
void UReelSessionSubsystem::SetStatus(const FString& Text, bool bInBusy)
{
    Status = Text;
    bBusy = bInBusy;
    OnChanged.Broadcast();
}
void UReelSessionSubsystem::Host(APlayerController* Player)
{
    if (auto* PartyPlayer=Cast<AReelPartyPlayerController>(Player); PartyPlayer && Player->GetNetMode()==NM_Client)
    {
        if (!Player->GetWorld()->GetMapName().Contains(TEXT("MainWorld"))) return;
        PartyPlayer->ServerOpenPartyRoom();
        SetStatus(TEXT("已请求开放房间，另一位玩家可搜索加入。"));
        return;
    }
    Begin(Player, EPending::Host);
}
void UReelSessionSubsystem::Find(APlayerController* Player) { Begin(Player, EPending::Find); }
void UReelSessionSubsystem::SelectProfile(APlayerController* Player)
{
    bPartyRoom = Player && Player->IsA<AReelPartyPlayerController>();
}
FString UReelSessionSubsystem::ReturnMap() const
{
    return bPartyRoom ? ReelRooms::PartyMap : ReelRooms::LegacyMap;
}
bool UReelSessionSubsystem::CanStartRoom(APlayerController* Player)
{
    if (bBusy || !Player || !Player->IsLocalController() || !Player->GetLocalPlayer()) return false;
    const bool bPrivateWorldClient=Player->IsA<AReelPartyPlayerController>() && Player->GetNetMode()==NM_Client &&
        Player->GetWorld()->GetMapName().Contains(TEXT("MainWorld"));
    if (Player->GetNetMode() != NM_Standalone && !bPrivateWorldClient)
    {
        SetStatus(TEXT("请先退出当前房间。"));
        return false;
    }
    const IOnlineSessionPtr Sessions = Online::GetSessionInterface(Player->GetWorld());
    if (Sessions.IsValid() && Sessions->GetNamedSession(NAME_GameSession))
    {
        // CommonSession destroys sessions asynchronously. Do not race a second create/join.
        GetGameInstance()->GetSubsystem<UCommonSessionSubsystem>()->CleanUpSessions();
        SetStatus(TEXT("正在清理上一房间，请稍后重试。"));
        return false;
    }
    return true;
}
void UReelSessionSubsystem::Begin(APlayerController* Player, EPending Operation)
{
    if (!CanStartRoom(Player)) return;
    SelectProfile(Player);
    Pending = Operation;
    Requester = Player;
    SetStatus(TEXT("正在准备本地账号……"), true);
    auto* Users = GetGameInstance()->GetSubsystem<UCommonUserSubsystem>();
    const int32 Index = GetGameInstance()->GetLocalPlayers().IndexOfByKey(Player->GetLocalPlayer());
    const auto State = Users->GetLocalPlayerInitializationState(Index);
    if (State == ECommonUserInitializationState::LoggedInLocalOnly || State == ECommonUserInitializationState::LoggedInOnline)
    {
        Execute();
        return;
    }
    if (!Users->TryToInitializeForLocalPlay(Index, FInputDeviceId(), false))
    {
        Pending = EPending::None;
        SetStatus(TEXT("无法初始化本地账号。"));
    }
}
void UReelSessionSubsystem::UserInitialized(const UCommonUserInfo* UserInfo, bool bSuccess, FText Error,
    ECommonUserPrivilege RequestedPrivilege, ECommonUserOnlineContext OnlineContext)
{
    if (Pending == EPending::None || !Requester.IsValid() || !UserInfo ||
        GetGameInstance()->GetLocalPlayers().IndexOfByKey(Requester->GetLocalPlayer()) != UserInfo->LocalPlayerIndex) return;
    if (bSuccess) Execute();
    else { Pending = EPending::None; SetStatus(Error.ToString()); }
}
void UReelSessionSubsystem::Execute()
{
    const auto Operation = Pending;
    Pending = EPending::None;
    auto* Player = Requester.Get();
    if (!Player) { SetStatus(TEXT("本地玩家不可用。")); return; }
    auto* Sessions = GetGameInstance()->GetSubsystem<UCommonSessionSubsystem>();
    if (Operation == EPending::Host)
    {
        auto* Request = Sessions->CreateOnlineHostSessionRequest();
        Request->OnlineMode = ECommonSessionOnlineMode::LAN;
        Request->bUseLobbies = false;
        Request->bUsePresence = false;
        const FString Map = ReturnMap();
        const FString AssetPath = Map + TEXT(".") + FPackageName::GetShortName(Map);
        Request->MapID = UAssetManager::Get().GetPrimaryAssetIdForPath(FSoftObjectPath(AssetPath));
        Request->ModeNameForAdvertisement = bPartyRoom ? ReelRooms::PartyMode : TEXT("REEL");
        Request->MaxPlayerCount = bPartyRoom ? 2 : 4;
        Request->ExtraArgs.Add(TEXT("MaxPlayers"), FString::FromInt(Request->MaxPlayerCount));
        // Legacy snapshots describe one ASC and must not restore into a party member.
        if (!bPartyRoom)
        {
            GetGameInstance()->GetSubsystem<UReelSaveSubsystem>()->PrepareTravel(Player->GetWorld(), Map);
        }
        SetStatus(TEXT("正在创建房间……"), true);
        Sessions->HostSession(Player, Request);
    }
    else if (Operation == EPending::Find)
    {
        if (Search) Search->OnSearchFinished.RemoveAll(this);
        Search = Sessions->CreateOnlineSearchSessionRequest();
        Search->OnlineMode = ECommonSessionOnlineMode::LAN;
        Search->bUseLobbies = false;
        Search->OnSearchFinished.AddUObject(this, &ThisClass::SearchFinished);
        Rooms.Reset();
        SetStatus(TEXT("正在搜索局域网房间……"), true);
        Sessions->FindSessions(Player, Search);
    }
}
void UReelSessionSubsystem::Created(const FOnlineResultInformation& Result)
{
    SetStatus(Result.bWasSuccessful ? TEXT("房间创建成功，正在进入训练场……") : Result.ErrorText.ToString(), Result.bWasSuccessful);
}
void UReelSessionSubsystem::Joined(const FOnlineResultInformation& Result)
{
    SetStatus(Result.bWasSuccessful ? TEXT("正在连接房间……") : Result.ErrorText.ToString(), Result.bWasSuccessful);
    if (!Result.bWasSuccessful) GetGameInstance()->GetSubsystem<UCommonSessionSubsystem>()->CleanUpSessions();
}
void UReelSessionSubsystem::SearchFinished(bool bSuccess, const FText& Error)
{
    Rooms.Reset();
    if (bSuccess && Search)
    {
        // Keep list indices identical to the filtered request used by JoinSession.
        const FString ExpectedMode = bPartyRoom ? ReelRooms::PartyMode : TEXT("REEL");
        Search->Results.RemoveAll([&ExpectedMode](const UCommonSession_SearchResult* Result)
        {
            if (!Result) return true;
            FString Mode;
            bool bFound = false;
            Result->GetStringSetting(SETTING_GAMEMODE, Mode, bFound);
            return !bFound || Mode != ExpectedMode;
        });
        for (const auto& Result : Search->Results)
            Rooms.Add(FString::Printf(TEXT("房间 %02d     %d/%d 人     %d ms"), Rooms.Num()+1,
                Result->GetMaxPublicConnections()-Result->GetNumOpenPublicConnections(), Result->GetMaxPublicConnections(), Result->GetPingInMs()));
    }
    SetStatus(bSuccess ? FString::Printf(TEXT("找到 %d 个局域网房间。"), Rooms.Num()) : Error.ToString());
}
void UReelSessionSubsystem::Join(APlayerController* Player, int32 Index)
{
    if (!CanStartRoom(Player) || !Search || !Search->Results.IsValidIndex(Index)) return;
    if (bPartyRoom != Player->IsA<AReelPartyPlayerController>())
    {
        SetStatus(TEXT("模式已改变，请重新搜索房间。"));
        return;
    }
    if (Search->Results[Index]->GetNumOpenPublicConnections() <= 0)
    {
        SetStatus(TEXT("该房间已满，请刷新列表。"));
        return;
    }
    SetStatus(TEXT("正在加入房间……"), true);
    GetGameInstance()->GetSubsystem<UCommonSessionSubsystem>()->JoinSession(Player, Search->Results[Index]);
}
void UReelSessionSubsystem::BeforeTravel(FString& URL)
{
    if (bPartyRoom)
    {
        const FString Identity=GetGameInstance()->GetSubsystem<UReelServerConnection>()->GetDevelopmentIdentity();
        if (UReelServerConnection::IsValidDevelopmentIdentity(Identity)) URL+=TEXT("?DevUser=")+Identity;
    }
    LastServerURL = URL;
}
void UReelSessionSubsystem::Leave(APlayerController* Player)
{
    if (!Player || !Player->IsLocalController() || bBusy) return;
    if (Player->GetWorld()->WorldType!=EWorldType::PIE && Player->IsA<AReelPartyPlayerController>())
    {GetGameInstance()->GetSubsystem<UReelServerConnection>()->Disconnect();return;}
    SelectProfile(Player);
    Pending = EPending::None;
    if (Search) Search->OnSearchFinished.RemoveAll(this);
    Search = nullptr;
    Rooms.Reset();
    GetGameInstance()->GetSubsystem<UCommonSessionSubsystem>()->CleanUpSessions();
    UGameplayStatics::OpenLevel(Player, FName(*ReturnMap()));
    SetStatus(TEXT("已退出房间，返回本地训练场。"), true);
}
void UReelSessionSubsystem::Reconnect(APlayerController* Player)
{
    if (!CanStartRoom(Player)) return;
    if (LastServerURL.IsEmpty()) { SetStatus(TEXT("没有可重新连接的房间。")); return; }
    SetStatus(TEXT("正在重新连接……"), true);
    Player->ClientTravel(LastServerURL, TRAVEL_Absolute);
}
void UReelSessionSubsystem::NetworkFailure(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type Type, const FString& Error)
{
    if (!World && Driver) World = Driver->GetWorld();
    if (!World || World->GetGameInstance() != GetGameInstance()) return;
    if (World->WorldType!=EWorldType::PIE && World->GetNetMode()!=NM_DedicatedServer)
    {
        World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this,[this,Error]
        {GetGameInstance()->GetSubsystem<UReelServerConnection>()->Failed(Error);}));return;
    }
    // A guest leaving must not tear down the host's advertised room.
    if (Driver && Driver->GetNetMode() != NM_Client &&
        (Type == ENetworkFailure::ConnectionLost || Type == ENetworkFailure::ConnectionTimeout))
    {
        SetStatus(TEXT("另一位玩家已断开，房间仍开放。"));
        return;
    }
    Pending = EPending::None;
    if (Search) Search->OnSearchFinished.RemoveAll(this);
    bReturnToPartyAfterFailure = bPartyRoom || World->GetMapName().Contains(TEXT("PartyCombatYard"));
    GetGameInstance()->GetSubsystem<UCommonSessionSubsystem>()->CleanUpSessions();
    SetStatus(TEXT("连接中断：") + Error);
}
void UReelSessionSubsystem::TravelFailure(UWorld* World, ETravelFailure::Type Type, const FString& Error)
{
    if (!World || World->GetGameInstance() != GetGameInstance()) return;
    if (World->WorldType!=EWorldType::PIE && World->GetNetMode()!=NM_DedicatedServer)
    {
        World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this,[this,Error]
        {GetGameInstance()->GetSubsystem<UReelServerConnection>()->Failed(Error);}));return;
    }
    Pending = EPending::None;
    GetGameInstance()->GetSubsystem<UCommonSessionSubsystem>()->CleanUpSessions();
    SetStatus(TEXT("进入房间失败：") + Error);
}
void UReelSessionSubsystem::MapLoaded(UWorld* World)
{
    if (!World || World->GetGameInstance() != GetGameInstance()) return;
    if (bReturnToPartyAfterFailure)
    {
        bReturnToPartyAfterFailure = false;
        bBusy = false;
        if (!World->GetMapName().Contains(TEXT("PartyCombatYard")))
        {
            // Engine disconnect first loads its default map. Travel on the next tick,
            // never re-enter LoadMap from PostLoadMap and never change the global default.
            World->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this, [this]()
            {
                UGameplayStatics::OpenLevel(GetGameInstance(), FName(ReelRooms::PartyMap));
            }));
        }
        OnChanged.Broadcast();
        return;
    }
    bBusy = false;
    if (World->GetNetMode() == NM_ListenServer) SetStatus(TEXT("房间已开放，等待另一位玩家加入。"));
    else if (World->GetNetMode() == NM_Client) SetStatus(TEXT("已连接主机。"));
    else OnChanged.Broadcast();
}
