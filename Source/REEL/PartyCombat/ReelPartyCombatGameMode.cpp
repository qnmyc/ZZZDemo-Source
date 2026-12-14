// Copyright Epic Games, Inc. All Rights Reserved.
// Content-ready spawn gate adapted from Lyra, retaining REEL's local-room foundation.
#include "PartyCombat/ReelPartyCombatGameMode.h"
#include "Online/ReelServerConnection.h"
#include "Online/ReelSessionSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PartyCombat/ReelPartyPlayerState.h"
#include "PartyCombat/ReelPartyComponent.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelTrainingEnemy.h"
#include "PartyCombat/ReelPartyHUD.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "GameFramework/HUD.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/PlayerStart.h"
#include "PartyCombat/ReelWorldFlow.h"
#include "InputCoreTypes.h"
#include "Components/InputComponent.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "OnlineSubsystemUtils.h"
#include "OnlineSessionSettings.h"
#include "Online/OnlineSessionNames.h"
#include "Interfaces/OnlineSessionInterface.h"

#if WITH_EDITOR
// Editor menu can opt in for one standalone battle map. Network admission is unchanged.
static TAutoConsoleVariable<int32> CVarReelCameraProbe(TEXT("ZZZ.Camera.ProbeNextPIE"),0,
    TEXT("Run the combat camera probe in the next standalone PartyCombatYard PIE session."));
#endif

void AReelPartyPlayerController::ServerOpenPartyRoom_Implementation()
{
    if (!GetWorld()->GetMapName().Contains(TEXT("MainWorld")) || !PlayerState) return;
    FString OwnerIdentity;
    FParse::Value(FCommandLine::Get(),TEXT("ReelPrivateOwner="),OwnerIdentity);
    if (OwnerIdentity.IsEmpty() || PlayerState->GetPlayerName()!=OwnerIdentity)
    {ClientRoomStatus(TEXT("只有当前世界的房主可以创建房间。"));return;}
    auto Sessions=Online::GetSessionInterface(GetWorld());
    if (!Sessions.IsValid()) {ClientRoomStatus(TEXT("房间服务不可用。"));return;}
    if (Sessions->GetNamedSession(NAME_GameSession)) {ClientRoomStatus(TEXT("房间已开放，可让另一位玩家刷新搜索。"));return;}
    FOnlineSessionSettings Settings;
    Settings.bIsLANMatch=true;Settings.bIsDedicated=true;Settings.bShouldAdvertise=true;
    Settings.bAllowJoinInProgress=true;Settings.NumPublicConnections=2;
    Settings.Set(SETTING_GAMEMODE,FString(TEXT("REEL.Party.v1")),EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
    Settings.Set(SETTING_MAPNAME,FString(TEXT("MainWorld")),EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
    Settings.Set(FName(TEXT("OSSv1")),true,EOnlineDataAdvertisementType::ViaOnlineServiceAndPing);
    if (!Sessions->CreateSession(0,NAME_GameSession,Settings)) ClientRoomStatus(TEXT("房间创建失败，请重试。"));
}
void AReelPartyPlayerController::ClientRoomStatus_Implementation(const FString& Message)
{
    GetGameInstance()->GetSubsystem<UReelSessionSubsystem>()->UpdateRoomStatus(Message);
}
void AReelPartyCombatGameMode::RoomCreated(FName SessionName,bool bSuccess)
{
    if (SessionName!=NAME_GameSession || GetNetMode()!=NM_DedicatedServer) return;
    const auto Sessions=Online::GetSessionInterface(GetWorld());
    for (auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
        if (auto* PC=Cast<AReelPartyPlayerController>(It->Get()))
        {
            if (bSuccess && Sessions.IsValid() && PC->PlayerState && PC->PlayerState->GetUniqueId().IsValid())
                Sessions->RegisterPlayer(SessionName,*PC->PlayerState->GetUniqueId(),false);
            PC->ClientRoomStatus(bSuccess ? TEXT("房间已开放，请另一位玩家搜索并加入。") : TEXT("房间创建失败，请重试。"));
        }
}

void AReelPartyPlayerController::SetPawn(APawn* InPawn)
{
    Super::SetPawn(InPawn);
    // The local controller owns gait input across an avatar handoff.
    if (InPawn && IsLocalController()) ApplyCityGait();
}

void AReelPartyPlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindKey(EKeys::F,IE_Pressed,this,&ThisClass::RequestEnterBattle);
    InputComponent->BindKey(EKeys::RightBracket,IE_Pressed,this,&ThisClass::TargetRight);
    InputComponent->BindKey(EKeys::LeftBracket,IE_Pressed,this,&ThisClass::TargetLeft);
    InputComponent->BindKey(EKeys::LeftControl,IE_Pressed,this,&ThisClass::ToggleCityGait).bConsumeInput=false;
    InputComponent->BindKey(EKeys::Tab,IE_Pressed,this,&ThisClass::ToggleLock);
    InputComponent->BindKey(EKeys::MiddleMouseButton,IE_Pressed,this,&ThisClass::ToggleLock);
    InputComponent->BindKey(EKeys::Gamepad_RightThumbstick,IE_Pressed,this,&ThisClass::ToggleLock);
}
void AReelPartyPlayerController::SetCityRunInput(bool bHeld)
{
    if(bHeld)BeginCityRun();else EndCityRun();
}
void AReelPartyPlayerController::ToggleCityGait()
{
    const auto* CityPawn=Cast<AReelPartyCharacter>(GetPawn());
    if (!CityPawn || !CityPawn->IsInMainWorld() || IsCombatMenuOpen()) return;
    bCityRunToggle=bCityRunHeld ? !bCityRunToggle : !CityPawn->IsCityRunning();
    ApplyCityGait();
}
void AReelPartyPlayerController::BeginCityRun()
{
    const auto* CityPawn=Cast<AReelPartyCharacter>(GetPawn());
    if (!CityPawn || !CityPawn->IsInMainWorld() || IsCombatMenuOpen()) return;
    if (!bCityRunHeld) bCityRunToggle=CityPawn->IsCityRunning();
    bCityRunHeld=true;ApplyCityGait();
}
void AReelPartyPlayerController::EndCityRun()
{
    bCityRunHeld=IsInputKeyDown(EKeys::LeftShift) || IsInputKeyDown(EKeys::RightMouseButton) || IsInputKeyDown(EKeys::Gamepad_RightShoulder);
    ApplyCityGait();
}
void AReelPartyPlayerController::ApplyCityGait()
{
    if (auto* CityPawn=Cast<AReelPartyCharacter>(GetPawn());CityPawn && CityPawn->IsInMainWorld())
        CityPawn->SetCityRunning(bCityRunToggle || bCityRunHeld);
}

void AReelPartyPlayerController::ShowRooms()
{
    if (auto* PartyHUD = GetHUD<AReelPartyHUD>()) PartyHUD->ToggleRooms();
}

void AReelPartyPlayerController::RequestEnterBattle()
{
    const auto* CityPawn = Cast<AReelPartyCharacter>(GetPawn());
    if (!IsLocalController() || !CityPawn || !CityPawn->IsInMainWorld() || !FindNearbyBattleEntrance()) return;
    ServerEnterBattle();
}

void AReelPartyPlayerController::ServerEnterBattle_Implementation()
{
    const auto* CityPawn = Cast<AReelPartyCharacter>(GetPawn());
    if (!CityPawn || !CityPawn->IsInMainWorld() || !PlayerState || !FindNearbyBattleEntrance()) return;
    // Reuse the same server-owned room travel and return-position transaction as the entrance trigger.
    GetGameInstance()->GetSubsystem<UReelWorldFlow>()->EnterBattle(GetWorld());
}

bool AReelPartyPlayerController::CanConfirmBattleReturn() const
{
    // The current CommonSession room is listen-hosted. Guests cannot force team travel.
    if (GetNetMode()==NM_Client) return true; // server validates completion and ownership of the request
    return HasAuthority() && (IsLocalController() || GetNetMode()==NM_DedicatedServer);
}
void AReelPartyPlayerController::RequestBattleReturn()
{
    if (CanConfirmBattleReturn()) ServerBattleReturn();
}
void AReelPartyPlayerController::ServerBattleReturn_Implementation()
{
    UE_LOG(LogTemp,Verbose,TEXT("Battle return request: mode=%d allowed=%d pawn=%s map=%s"),int32(GetNetMode()),CanConfirmBattleReturn(),*GetNameSafe(GetPawn()),*GetWorld()->GetMapName());
    if (!CanConfirmBattleReturn() || !GetPawn() || !GetWorld()->GetMapName().Contains(TEXT("PartyCombatYard"))) return;
    for (TActorIterator<AReelWaveEncounter> It(GetWorld()); It; ++It)
    {
        UE_LOG(LogTemp,Verbose,TEXT("Battle return encounter complete=%d"),It->IsComplete());
        if (!It->IsComplete()) return;
        GetGameInstance()->GetSubsystem<UReelWorldFlow>()->ReturnToWorld(GetWorld());
        return;
    }
}

AReelBattleEntrance* AReelPartyPlayerController::FindNearbyBattleEntrance() const
{
    const APawn* Avatar = GetPawn();
    if (!Avatar || !GetWorld()) return nullptr;
    AReelBattleEntrance* Nearest = nullptr;
    double BestDistance = TNumericLimits<double>::Max();
    for (TActorIterator<AReelBattleEntrance> It(GetWorld()); It; ++It)
    {
        if (!It->CanInteract(Avatar)) continue;
        const double Distance = FVector::DistSquared(Avatar->GetActorLocation(), It->GetActorLocation());
        if (Distance < BestDistance)
        {
            BestDistance = Distance;
            Nearest = *It;
        }
    }
    return Nearest;
}

AReelPartyCombatGameMode::AReelPartyCombatGameMode()
{
    // This project's WP/non-WP maps use reconnecting server travel; UE 5.8's
    // seamless WorldDataLayers/controller transition crashes in this engine build.
    // The GI-owned preload handshake and loading overlay survive the reconnect.
    bUseSeamlessTravel = false;
    PlayerStateClass = AReelPartyPlayerState::StaticClass();
    PlayerControllerClass = AReelPartyPlayerController::StaticClass();
    DefaultPawnClass = AReelPartyCharacter::StaticClass();
    HUDClass = AReelPartyHUD::StaticClass();
}
void AReelPartyCombatGameMode::InitGame(const FString& MapName, const FString& Options, FString& Error)
{
    AGameModeBase::InitGame(MapName, Options, Error);
    if (GetNetMode()==NM_DedicatedServer)
        if (auto Sessions=Online::GetSessionInterface(GetWorld());Sessions.IsValid())
            RoomCreateHandle=Sessions->AddOnCreateSessionCompleteDelegate_Handle(FOnCreateSessionCompleteDelegate::CreateUObject(this,&ThisClass::RoomCreated));
    bool bOfflineFixture=GetWorld()->WorldType==EWorldType::PIE && FParse::Param(FCommandLine::Get(),TEXT("ReelOfflineValidation"));
#if WITH_EDITOR
    if (GetWorld()->WorldType==EWorldType::PIE && GetNetMode()==NM_Standalone &&
        MapName.EndsWith(TEXT("PartyCombatYard")) && CVarReelCameraProbe.GetValueOnGameThread()==1)
    {
        CVarReelCameraProbe->Set(0, ECVF_SetByConsole);
        bOfflineFixture=true;
    }
#endif
    if (GetNetMode()!=NM_DedicatedServer && !bOfflineFixture)
    {
        GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this,[this]
        {UGameplayStatics::OpenLevel(this,TEXT("/Game/REEL/Maps/Bootstrap"));}));
        return;
    }
    // Enforce the same two-player capacity for session joins and direct IP joins.
    if (GameSession) GameSession->MaxPlayers = 2;
    if (PartyDefinition.IsNull()) return;
    PartyLoadHandle = UAssetManager::GetStreamableManager().RequestAsyncLoad(PartyDefinition.ToSoftObjectPath(),
        FStreamableDelegate(), FStreamableManager::AsyncLoadHighPriority);
    if (!PartyLoadHandle.IsValid() || PartyLoadHandle->HasLoadCompleted()) PartyContentReady();
    else PartyLoadHandle->BindCompleteDelegate(FStreamableDelegate::CreateUObject(this, &ThisClass::PartyContentReady));
}
void AReelPartyPlayerController::ClientServerAccepted_Implementation()
{
    GetGameInstance()->GetSubsystem<UReelServerConnection>()->Accepted();
}
void AReelPartyPlayerController::ClientPrepareMap_Implementation(const FString& Map)
{
    GetGameInstance()->GetSubsystem<UReelServerConnection>()->PrepareMap(Map);
}
void AReelPartyPlayerController::ServerMapPrepared_Implementation(const FString& Map)
{
    if (GetGameInstance()->GetSubsystem<UReelWorldFlow>()->IsPreparing(Map)) PreparedMap=Map;
}
void AReelPartyCombatGameMode::PreLogin(const FString& Options,const FString& Address,const FUniqueNetIdRepl& UniqueId,FString& Error)
{
    Super::PreLogin(Options,Address,UniqueId,Error);
    if (!Error.IsEmpty() || GetNetMode()!=NM_DedicatedServer || GetWorld()->WorldType==EWorldType::PIE) return;
    if (!UReelServerConnection::IsValidDevelopmentIdentity(UGameplayStatics::ParseOption(Options,TEXT("DevUser"))))
        Error=TEXT("Development identity required; connect through the login screen.");
    else if (GetGameInstance()->GetSubsystem<UReelWorldFlow>()->IsTravelling()) Error=TEXT("Server is loading a scene; retry shortly.");
    else if (GetWorld()->GetMapName().Contains(TEXT("PartyCombatYard")) &&
        !GetGameInstance()->GetSubsystem<UReelWorldFlow>()->IsBattleParticipant(UGameplayStatics::ParseOption(Options,TEXT("DevUser"))))
        Error=TEXT("Battle already started. Join from MainWorld after the party returns.");
    if (Error.IsEmpty())
    {
        FString OwnerIdentity;
        FParse::Value(FCommandLine::Get(),TEXT("ReelPrivateOwner="),OwnerIdentity);
        if (!OwnerIdentity.IsEmpty() && UGameplayStatics::ParseOption(Options,TEXT("DevUser"))!=OwnerIdentity)
        {
            const auto Sessions=Online::GetSessionInterface(GetWorld());
            const auto* Session=Sessions.IsValid() ? Sessions->GetNamedSession(NAME_GameSession) : nullptr;
            if (!Session) Error=TEXT("This private world has not opened a party room.");
        }
    }
}
FString AReelPartyCombatGameMode::InitNewPlayer(APlayerController* Player,const FUniqueNetIdRepl& UniqueId,
    const FString& Options,const FString& Portal)
{
    const FString Error=Super::InitNewPlayer(Player,UniqueId,Options,Portal);
    const FString Identity=UGameplayStatics::ParseOption(Options,TEXT("DevUser"));
    if (Error.IsEmpty() && Player && Player->PlayerState && UReelServerConnection::IsValidDevelopmentIdentity(Identity))
        Player->PlayerState->SetPlayerName(Identity);
    return Error;
}
void AReelPartyCombatGameMode::PostLogin(APlayerController* Player)
{
    Super::PostLogin(Player);
    if (GetNetMode()!=NM_DedicatedServer) return;
    UE_LOG(LogTemp,Display,TEXT("Dedicated server admitted player %s; players=%d"),*GetNameSafe(Player),GetNumPlayers());
    if (auto* PC=Cast<AReelPartyPlayerController>(Player)) PC->ClientServerAccepted();
    if (GetWorld()->GetMapName().Contains(TEXT("ServerLobby")))
        GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this,[this]
        {GetGameInstance()->GetSubsystem<UReelWorldFlow>()->EnterMainWorld(GetWorld());}));
}
void AReelPartyCombatGameMode::PartyContentReady()
{
    LoadedDefinition = PartyDefinition.Get();
    if (!LoadedDefinition) return;
    for (FConstPlayerControllerIterator It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        if (APlayerController* Player = It->Get(); Player && !Player->GetPawn()) RestartPlayer(Player);
    }
}
void AReelPartyCombatGameMode::HandleStartingNewPlayer_Implementation(APlayerController* Player)
{
    if (LoadedDefinition) AGameModeBase::HandleStartingNewPlayer_Implementation(Player);
}
void AReelPartyPlayerController::BeginBattleArrival(float GraceSeconds)
{
    // Only the initial map spawn calls this. A character swap cannot renew the grace.
    if (!HasAuthority()) return;
    EntryGraceSeconds = FMath::Max(0.f,GraceSeconds);
    bWaitingForBattleEntry = true;
    GetWorldTimerManager().SetTimer(EntryTimer,this,&ThisClass::CheckBattleArrival,.1f,true);
    CheckBattleArrival();
}

void AReelPartyPlayerController::CheckBattleArrival()
{
    // Map preloading finishes before the client has a usable pawn. UE acknowledges
    // actual possession on the owning connection after ClientRestart.
    if (!GetPawn() || (!IsLocalController() && AcknowledgedPawn!=GetPawn())) return;
    GetWorldTimerManager().ClearTimer(EntryTimer);
    if (EntryGraceSeconds<=0.f) { bWaitingForBattleEntry=false; return; }
    GetWorldTimerManager().SetTimer(EntryTimer,FTimerDelegate::CreateWeakLambda(this,[this]
    {
        bWaitingForBattleEntry=false;
    }),EntryGraceSeconds,false);
}

void AReelPartyCombatGameMode::RestartPlayer(AController* Player)
{
    auto* Controller = Cast<APlayerController>(Player);
    auto* State = Controller ? Controller->GetPlayerState<AReelPartyPlayerState>() : nullptr;
    if (!State || !LoadedDefinition || Controller->GetPawn()) return;
    auto* Party = State->GetParty();
    if (Party->Members.IsEmpty() && !Party->Initialize(LoadedDefinition)) return;
    AActor* Start = FindPlayerStart(Controller);
    FTransform Transform = Start ? Start->GetActorTransform() : FTransform(FVector(0.f, 0.f, 150.f));
    if (GetWorld()->GetMapName().Contains(TEXT("MainWorld")))
        GetGameInstance()->GetSubsystem<UReelWorldFlow>()->FindReturn(State->GetPlayerName(),Transform);
    const bool bYard = GetWorld()->GetMapName().Contains(TEXT("PartyCombatYard"));
    // The adjusted spawn no longer occupies its original PlayerStart. In a two-player
    // yard choose the lane furthest from the first player's actual position.
    if (bYard)
    {
        for (auto Other=GetWorld()->GetPlayerControllerIterator(); Other; ++Other)
        {
            const auto* Peer=Other->Get();
            if (!Peer || Peer==Controller || !Peer->GetPawn()) continue;
            const FVector Occupied=Peer->GetPawn()->GetActorLocation();
            double BestDistance=FVector::DistSquared2D(Occupied,Transform.GetLocation());
            for (TActorIterator<APlayerStart> Lane(GetWorld()); Lane; ++Lane)
            {
                const double Separation=FVector::DistSquared2D(Occupied,Lane->GetActorLocation());
                if (Separation>BestDistance)
                {
                    BestDistance=Separation;
                    Transform=Lane->GetActorTransform();
                }
            }
            break;
        }
    }
    const FTransform AuthoredStart = Transform;
    if (bYard && OpeningDistance>0.f)
    {
        // Preserve the authored side of the arena and the two distinct player lanes.
        // RestartPlayer may run before the encounter's BeginPlay, so use its origin
        // even if no enemy actors have been spawned yet.
        for (TActorIterator<AReelWaveEncounter> It(GetWorld()); It; ++It)
        {
            const FVector Origin = It->GetActorLocation();
            const FVector StartLocation = Transform.GetLocation();
            FVector Away = (StartLocation-Origin).GetSafeNormal2D();
            if (Away.IsNearlyZero()) Away = -Transform.GetRotation().GetForwardVector().GetSafeNormal2D();
            double Distance = FMath::Max(double(OpeningDistance),FVector::Dist2D(StartLocation,Origin));
            for (TActorIterator<AReelTrainingEnemy> Enemy(GetWorld()); Enemy; ++Enemy)
            {
                if (Enemy->GetOwner()!=*It) continue;
                const double Front = FVector::DotProduct(Enemy->GetActorLocation()-Origin,Away);
                Distance = FMath::Max(Distance,Front+OpeningDistance*.85);
            }
            const FVector Position = Origin+Away*Distance;
            Transform.SetLocation(FVector(Position.X,Position.Y,StartLocation.Z));
            Transform.SetRotation((-Away).Rotation().Quaternion());
            break;
        }
    }
    bool bSpawned = Party->SpawnInitial(Controller,Transform);
    if (!bSpawned && bYard && !Transform.Equals(AuthoredStart))
    {
        UE_LOG(LogTemp,Warning,TEXT("Battle entry blocked at %s, retrying authored start"),*Transform.GetLocation().ToString());
        bSpawned = Party->SpawnInitial(Controller,AuthoredStart);
    }
    if (bSpawned && bYard)
    {
        if (auto* PC=Cast<AReelPartyPlayerController>(Controller)) PC->BeginBattleArrival(EntryGraceSeconds);
        UE_LOG(LogTemp,Display,TEXT("Battle entry %s at %s, AI grace %.2fs after possession acknowledgement"),
            *GetNameSafe(Controller),*Controller->GetPawn()->GetActorLocation().ToString(),EntryGraceSeconds);
        Controller->SetControlRotation(Controller->GetPawn()->GetActorRotation());
        Controller->ClientSetRotation(Controller->GetControlRotation(),true);
    }
}
void AReelPartyCombatGameMode::StartPlay()
{
    // Legacy saves describe a single ASC. Do not silently restore that snapshot into one member.
    AGameModeBase::StartPlay();
    GetGameInstance()->GetSubsystem<UReelWorldFlow>()->Arrived();
    if (auto Sessions=Online::GetSessionInterface(GetWorld()); Sessions.IsValid())
        if (auto* Session=Sessions->GetNamedSession(NAME_GameSession))
        {
            auto Settings=Session->SessionSettings;
            const bool bMain=GetWorld()->GetMapName().Contains(TEXT("MainWorld"));
            Settings.bShouldAdvertise=bMain;Settings.bAllowJoinInProgress=bMain;
            Sessions->UpdateSession(NAME_GameSession,Settings,true);
        }
}
void AReelPartyCombatGameMode::Logout(AController* Exiting)
{
    AGameModeBase::Logout(Exiting);
    if (GetNetMode()!=NM_DedicatedServer) return;
    GetWorld()->GetTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this,[this]
    {
        auto* Flow=GetGameInstance()->GetSubsystem<UReelWorldFlow>();
        // Empty battle servers must not strand the next login in the old battle.
        // Do not interrupt the existing party's reconnecting map travel.
        if (GetNumPlayers()==0 && !Flow->IsTravelling() && GetWorld()->GetMapName().Contains(TEXT("PartyCombatYard")))
            Flow->EnterMainWorld(GetWorld());
    }));
}
void AReelPartyCombatGameMode::QueueCombatRespawn(ACharacter* DeadCharacter)
{
    if (DeadCharacter && !DeadCharacter->IsA<AReelPartyCharacter>() && !DeadCharacter->IsA<AReelTrainingEnemy>())
        Super::QueueCombatRespawn(DeadCharacter);
}
void AReelPartyCombatGameMode::EndPlay(const EEndPlayReason::Type Reason)
{
    if (auto Sessions=Online::GetSessionInterface(GetWorld());Sessions.IsValid())
        Sessions->ClearOnCreateSessionCompleteDelegate_Handle(RoomCreateHandle);
    if (PartyLoadHandle.IsValid()) PartyLoadHandle->CancelHandle();
    PartyLoadHandle.Reset();
    LoadedDefinition = nullptr;
    Super::EndPlay(Reason);
}
