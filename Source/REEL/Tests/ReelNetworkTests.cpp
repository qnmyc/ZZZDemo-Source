#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UObject/StrongObjectPtr.h"
#include "Player/ReelPlayerState.h"
#include "Player/ReelGASCharacter.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"

// 使用真实 PIE 服务器/客户端验证复制，避免将单世界测试误报为联机验证。
class FReelNetworkCheck : public IAutomationLatentCommand
{
public:
    explicit FReelNetworkCheck(FAutomationTestBase* InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        if (Stage == 0)
        {
            if (GEditor->PlayWorld)
            {
                Test->AddError(TEXT("Stop the existing PIE session before running REEL network tests."));
                return true;
            }
            Settings.Reset(NewObject<ULevelEditorPlaySettings>(GetTransientPackage(), NAME_None, RF_Transient,
                GetMutableDefault<ULevelEditorPlaySettings>()));
            Settings->SetPlayNetMode(PIE_ListenServer);
            Settings->SetRunUnderOneProcess(true);
            Settings->SetPlayNumberOfClients(2);
            Settings->SetClientWindowSize(FIntPoint(640, 360));
            FRequestPlaySessionParams Params;
            Params.EditorPlaySettings = Settings.Get();
            Params.GlobalMapOverride = TEXT("/Game/ThirdPerson/Lvl_ThirdPerson");
            Params.bAllowOnlineSubsystem = false;
            GEditor->RequestPlaySession(Params);
            Deadline = FPlatformTime::Seconds() + 45.0;
            Stage = 1;
            return false;
        }
        if (FPlatformTime::Seconds() > Deadline)
        {
            Test->AddError(FString::Printf(TEXT("Network test timed out in stage %d."), Stage));
            GEditor->RequestEndPlayMap();
            return true;
        }
        UWorld* Server = nullptr;
        TArray<UWorld*> Clients;
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
            if (Context.WorldType == EWorldType::PIE && Context.World())
            {
                if (Context.World()->GetNetMode() == NM_ListenServer) Server = Context.World();
                if (Context.World()->GetNetMode() == NM_Client) Clients.Add(Context.World());
            }
        if (Stage == 5) return !Server && Clients.IsEmpty();
        if (!Server || Clients.IsEmpty()) return false;
        if (Stage == 1)
        {
            int32 ServerPlayers = 0;
            for (TActorIterator<AReelPlayerState> It(Server); It; ++It)
            {
                if (!It->GetPawn() || !It->GetReelASC()->GetAvatarActor() || It->GetAttributes()->GetCurrentHealth() != 100.f)
                    return false;
                ++ServerPlayers;
            }
            if (ServerPlayers != 2) return false;
            for (auto* Client : Clients)
                if (!AllPlayersReady(Client, 100.f)) return false;
            for (TActorIterator<AReelPlayerState> It(Server); It; ++It)
            {
                It->GetReelASC()->SetNumericAttributeBase(UReelAttributeSet::GetCurrentHealthAttribute(), 73.f);
                It->ForceNetUpdate();
            }
            Stage = 2;
        }
        else if (Stage == 2)
        {
            for (auto* Client : Clients)
                if (!AllPlayersReady(Client, 73.f)) return false;
            Test->AddInfo(TEXT("Two players initialized; health change replicated to client PlayerStates."));
            // 选择远端玩家，验证客户端 Pawn 重新绑定，而不仅是监听服务器本地玩家。
            for (TActorIterator<APlayerController> It(Server); It; ++It)
                if (!It->IsLocalController())
                {
                    ReboundPlayer = It->GetPlayerState<AReelPlayerState>();
                    ReboundPlayerId = ReboundPlayer->GetPlayerId();
                    for (auto* Client : Clients)
                        for (TActorIterator<AReelPlayerState> ClientPS(Client); ClientPS; ++ClientPS)
                            if (ClientPS->GetPlayerId() == ReboundPlayerId)
                                PreviousClientPawns.Add(Client, ClientPS->GetPawn());
                    APawn* OldPawn = It->GetPawn();
                    It->UnPossess();
                    if (OldPawn) OldPawn->Destroy();
                    Server->GetAuthGameMode()->RestartPlayer(*It);
                    Stage = 3;
                    return false;
                }
            Test->AddError(TEXT("No remote player controller was found."));
            GEditor->RequestEndPlayMap();
            Stage = 5;
        }
        else if (Stage == 3)
        {
            if (!ReboundPlayer.IsValid() || !ReboundPlayer->GetPawn()) return false;
            if (ReboundPlayer->GetReelASC()->GetAvatarActor() != ReboundPlayer->GetPawn()) return false;
            Test->TestEqual(TEXT("Server preserves health after pawn replacement"), ReboundPlayer->GetAttributes()->GetCurrentHealth(), 73.f);
            Stage = 4;
        }
        else if (Stage == 4)
        {
            for (auto* Client : Clients)
            {
                if (!AllPlayersReady(Client, 73.f)) return false;
                for (TActorIterator<AReelPlayerState> It(Client); It; ++It)
                    if (It->GetPlayerId() == ReboundPlayerId)
                        if (const auto* Previous = PreviousClientPawns.Find(Client))
                            if (Previous->Get() == It->GetPawn()) return false;
            }
            Test->AddInfo(TEXT("Remote pawn replaced; client ASC avatar rebound and attributes preserved."));
            GEditor->RequestEndPlayMap();
            Stage = 5;
        }
        return false;
    }
private:
    bool AllPlayersReady(UWorld* World, float Health) const
    {
        int32 Count = 0;
        for (TActorIterator<AReelPlayerState> It(World); It; ++It)
        {
            if (!Cast<AReelGASCharacter>(It->GetPawn()) || It->GetReelASC()->GetAvatarActor() != It->GetPawn()) return false;
            if (!FMath::IsNearlyEqual(It->GetAttributes()->GetCurrentHealth(), Health)) return false;
            ++Count;
        }
        return Count == 2;
    }
    FAutomationTestBase* Test;
    int32 Stage = 0;
    double Deadline = 0;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    TWeakObjectPtr<AReelPlayerState> ReboundPlayer;
    int32 ReboundPlayerId = INDEX_NONE;
    TMap<UWorld*, TWeakObjectPtr<APawn>> PreviousClientPawns;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelNetworkTest, "REEL.Network.PlayerStateReplication",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelNetworkTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FReelNetworkCheck(this));
    return true;
}
#endif
