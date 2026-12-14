#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UObject/StrongObjectPtr.h"
#include "HAL/IConsoleManager.h"
#include "Game/ReelFoundationGameMode.h"
#include "Player/ReelGASPlayerController.h"
#include "Player/ReelPlayerState.h"
#include "Player/ReelPawnExtensionComponent.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Save/ReelSaveSubsystem.h"
#include "Save/ReelCheckpoint.h"

class FReelTravelCheck : public IAutomationLatentCommand
{
public:
    explicit FReelTravelCheck(FAutomationTestBase* InTest) : Test(InTest) {}
    bool Update() override
    {
        if (Stage == 0)
        {
            if (GEditor->PlayWorld) { Test->AddError(TEXT("Stop PIE first")); return true; }
            Seamless = IConsoleManager::Get().FindConsoleVariable(TEXT("net.AllowPIESeamlessTravel"));
            if (Seamless) { PreviousSeamless = Seamless->GetInt(); Seamless->Set(1); }
            Settings.Reset(NewObject<ULevelEditorPlaySettings>(GetTransientPackage(),NAME_None,RF_Transient,
                GetMutableDefault<ULevelEditorPlaySettings>()));
            Settings->SetPlayNetMode(PIE_ListenServer);
            Settings->SetRunUnderOneProcess(true);
            Settings->SetPlayNumberOfClients(2);
            FRequestPlaySessionParams Params;
            Params.EditorPlaySettings = Settings.Get();
            Params.GlobalMapOverride = TEXT("/Game/ThirdPerson/Lvl_ThirdPerson");
            Params.bAllowOnlineSubsystem = false;
            GEditor->RequestPlaySession(Params);
            Deadline = FPlatformTime::Seconds()+80.; Stage = 1; return false;
        }
        UWorld* Server = nullptr;
        TArray<UWorld*> Clients;
        for (const auto& Context : GEngine->GetWorldContexts())
            if (Context.WorldType == EWorldType::PIE && Context.World())
            {
                if (Context.World()->GetNetMode() == NM_ListenServer) Server = Context.World();
                if (Context.World()->GetNetMode() == NM_Client) Clients.Add(Context.World());
            }
        if (Stage == 99)
        {
            if (!Server && Clients.IsEmpty()) { if (Seamless) Seamless->Set(PreviousSeamless); return true; }
            return false;
        }
        if (FPlatformTime::Seconds()>Deadline)
        {
            Test->AddError(FString::Printf(TEXT("Travel timed out at stage %d"),Stage));
            if (Seamless) Seamless->Set(PreviousSeamless);
            GEditor->RequestEndPlayMap(); return true;
        }
        if (!Server || Clients.IsEmpty()) return false;
        if (Stage == 1)
        {
            for (TActorIterator<AReelGASPlayerController> It(Server); It; ++It)
                if (!It->IsLocalController() && It->GetPawn()) Remote = *It;
            if (!Remote.IsValid()) return false;
            auto* PS = Remote->GetPlayerState<AReelPlayerState>();
            if (!PS || !PS->GetReelASC()->GetAvatarActor()) return false;
            PS->GetProgression()->AddXP(250);
            PS->GetProgression()->SpendSkill(ReelTags::Ability_Attack_Cleave);
            PlayerKey = UReelSaveSubsystem::PlayerKey(PS);
            for (TActorIterator<AReelCheckpoint> It(Server); It; ++It) { It->RestoreSavedFlag(true); break; }
            GEditor->RequestLateJoin(); Stage = 2;
        }
        else if (Stage == 2)
        {
            if (Clients.Num()!=2) return false;
            for (auto* World : Clients)
            {
                bool bSawProgress = false;
                for (TActorIterator<AReelPlayerState> It(World); It; ++It)
                    if (UReelSaveSubsystem::PlayerKey(*It)==PlayerKey && It->GetProgression()->GetState().XP==250) bSawProgress=true;
                if (!bSawProgress) return false;
            }
            Test->AddInfo(TEXT("Late joining client received existing player growth."));
            Test->TestTrue(TEXT("Server starts configured map travel"),Server->GetAuthGameMode<AReelFoundationGameMode>()->TravelToNextMap());
            Stage = 3;
        }
        else if (Stage == 3 || Stage == 4)
        {
            const FString Expected = Stage==3 ? TEXT("/Game/REEL/Maps/CombatYard") : TEXT("/Game/ThirdPerson/Lvl_ThirdPerson");
            if (UReelSaveSubsystem::CurrentMap(Server)!=Expected || Clients.Num()!=2) return false;
            for (auto* World : Clients)
            {
                if (UReelSaveSubsystem::CurrentMap(World)!=Expected) return false;
                bool bSawProgress = false;
                for (TActorIterator<AReelPlayerState> It(World); It; ++It)
                    if (UReelSaveSubsystem::PlayerKey(*It)==PlayerKey && It->GetProgression()->GetState().XP==250 &&
                        It->GetProgression()->GetSkillRank(ReelTags::Ability_Attack_Cleave)==1) bSawProgress=true;
                if (!bSawProgress) return false;
                for (TActorIterator<AReelGASPlayerController> It(World); It; ++It)
                    if (It->IsLocalController())
                    {
                        if (!It->GetPawn()) return false;
                        auto* Extension = It->GetPawn()->FindComponentByClass<UReelPawnExtensionComponent>();
                        if (!Extension || !Extension->HasReachedInitState(ReelTags::InitState_GameplayReady)) return false;
                    }
            }
            if (Stage==3)
            {
                Test->TestTrue(TEXT("Return travel starts"), Server->GetAuthGameMode<AReelFoundationGameMode>()->TravelToNextMap());
                Stage=4;
            }
            else
            {
                bool bReached = false;
                for (TActorIterator<AReelCheckpoint> It(Server); It; ++It) if (It->GetSavedFlag()) bReached=true;
                Test->TestTrue(TEXT("Map history restores checkpoint flag after round trip"), bReached);
                Test->AddInfo(TEXT("Three players completed two map travels; growth, learned ability and Pawn InitState restored."));
                GEditor->RequestEndPlayMap(); Stage=99;
            }
        }
        return false;
    }
private:
    FAutomationTestBase* Test;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    TWeakObjectPtr<AReelGASPlayerController> Remote;
    IConsoleVariable* Seamless = nullptr;
    int32 PreviousSeamless = 0, Stage = 0;
    FString PlayerKey;
    double Deadline = 0.;
};
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelTravelTest,"REEL.Multiplayer.LateJoinAndMapRoundTrip",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FReelTravelTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FReelTravelCheck(this)); return true;
}
#endif
