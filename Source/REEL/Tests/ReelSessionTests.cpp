#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UObject/StrongObjectPtr.h"
#include "Online/ReelSessionSubsystem.h"
#include "Player/ReelGASPlayerController.h"
#include "CommonSessionSubsystem.h"
#include "Player/ReelPlayerState.h"
#include "Save/ReelSaveSubsystem.h"
#include "Engine/AssetManager.h"

class FReelSessionCheck : public IAutomationLatentCommand
{
public:
    explicit FReelSessionCheck(FAutomationTestBase* InTest) : Test(InTest) {}
    bool Update() override
    {
        if (Stage==0)
        {
            if (GEditor->PlayWorld) { Test->AddError(TEXT("Stop PIE first")); return true; }
            Settings.Reset(NewObject<ULevelEditorPlaySettings>(GetTransientPackage(),NAME_None,RF_Transient,
                GetMutableDefault<ULevelEditorPlaySettings>()));
            Settings->SetPlayNetMode(PIE_Standalone);
            Settings->SetRunUnderOneProcess(true);
            Settings->SetPlayNumberOfClients(2);
            FRequestPlaySessionParams Params;
            Params.EditorPlaySettings=Settings.Get();
            Params.GlobalMapOverride=TEXT("/Game/ThirdPerson/Lvl_ThirdPerson");
            Params.bAllowOnlineSubsystem=true;
            GEditor->RequestPlaySession(Params);
            Deadline=FPlatformTime::Seconds()+45.; Stage=1; return false;
        }
        TArray<UWorld*> Worlds;
        for (const auto& Context : GEngine->GetWorldContexts())
            if (Context.WorldType==EWorldType::PIE && Context.World()) Worlds.Add(Context.World());
        if (Stage==99) return Worlds.IsEmpty();
        if (Stage>1 && Worlds.IsEmpty()) return true;
        if (FPlatformTime::Seconds()>Deadline)
        {
            Test->AddError(FString::Printf(TEXT("Room flow timed out at stage %d: %s"),Stage,
                HostGI.IsValid()?*HostGI->GetSubsystem<UReelSessionSubsystem>()->GetStatus():TEXT("Host unavailable")));
            Cleanup(); return true;
        }
        if (Stage==1)
        {
            if (Worlds.Num()!=2) return false;
            auto* Host=Worlds[0]->GetFirstPlayerController();
            auto* Guest=Worlds[1]->GetFirstPlayerController();
            if (!Host || !Guest || !Host->GetPawn() || !Guest->GetPawn()) return false;
            HostGI=Worlds[0]->GetGameInstance();
            GuestGI=Worlds[1]->GetGameInstance();
            auto* Sessions=HostGI->GetSubsystem<UCommonSessionSubsystem>();
            auto* Request=Sessions->CreateOnlineHostSessionRequest();
            Request->MapID=UAssetManager::Get().GetPrimaryAssetIdForPath(
                FSoftObjectPath(TEXT("/Game/ThirdPerson/Lvl_ThirdPerson.Lvl_ThirdPerson")));
            FText Error;
            if (!Test->TestTrue(TEXT("World primary asset resolves"), Request->ValidateAndLogErrors(Error)))
            {
                Cleanup(); Stage=99; return false;
            }
            HostGI->GetSubsystem<UReelSessionSubsystem>()->Host(Host);
            Stage=2;
        }
        else if (Stage==2)
        {
            auto* World=HostGI->GetWorld();
            if (!World || World->GetNetMode()!=NM_ListenServer || !World->GetFirstPlayerController() || !World->GetFirstPlayerController()->GetPawn()) return false;
            auto* GuestWorld=GuestGI.IsValid()?GuestGI->GetWorld():nullptr;
            auto* Guest=GuestWorld?GuestWorld->GetFirstPlayerController():nullptr;
            if (!Guest || !Guest->GetPawn()) return false;
            GuestGI->GetSubsystem<UReelSessionSubsystem>()->Find(Guest);
            Stage=3;
        }
        else if (Stage==3)
        {
            auto* Rooms=GuestGI->GetSubsystem<UReelSessionSubsystem>();
            if (Rooms->IsBusy()) return false;
            if (Rooms->GetRooms().IsEmpty())
            {
                Test->AddError(TEXT("LAN search returned no hosted room: ")+Rooms->GetStatus());
                Cleanup(); return true;
            }
            Test->AddInfo(TEXT("CommonUser local initialization and CommonSession LAN create/find succeeded."));
            Rooms->Join(GuestGI->GetWorld()->GetFirstPlayerController(),0);
            Stage=4;
        }
        else if (Stage==4)
        {
            auto* World=GuestGI->GetWorld();
            if (!World || World->GetNetMode()!=NM_Client || !World->GetFirstPlayerController() || !World->GetFirstPlayerController()->GetPawn()) return false;
            if (World->GetFirstPlayerController()->HasAuthority() || World->GetFirstPlayerController()->GetPawn()->HasAuthority()) return false;
            Test->AddInfo(TEXT("CommonSession resolved room address and client joined with a possessed Pawn."));
            for (TActorIterator<AReelGASPlayerController> It(HostGI->GetWorld()); It; ++It)
                if (!It->IsLocalController() && It->GetPawn())
                {
                    auto* PS=It->GetPlayerState<AReelPlayerState>();
                    PS->GetProgression()->AddXP(250);
                    PlayerKey=UReelSaveSubsystem::PlayerKey(PS);
                }
            Stage=45;
        }
        else if (Stage==45)
        {
            auto* World=GuestGI->GetWorld();
            auto* PC=World?World->GetFirstPlayerController():nullptr;
            auto* PS=PC?PC->GetPlayerState<AReelPlayerState>():nullptr;
            if (!PS || PS->GetProgression()->GetState().XP!=250 || !PC->GetPawn()) return false;
            PreviousPawn=PC->GetPawn();
            GuestGI->GetSubsystem<UReelSessionSubsystem>()->Reconnect(PC);
            Stage=5;
        }
        else if (Stage==5 || Stage==6)
        {
            auto* World=GuestGI->GetWorld();
            auto* PC=World?World->GetFirstPlayerController():nullptr;
            if (!World || World->GetNetMode()!=NM_Client || !PC || !PC->GetPawn() || PC->GetPawn()==PreviousPawn.Get()) return false;
            auto* PS=PC->GetPlayerState<AReelPlayerState>();
            const int32 ExpectedXP=Stage==5?250:350;
            if (!PS || PS->GetProgression()->GetState().XP!=ExpectedXP) return false;
            Test->TestEqual(TEXT("Reconnect retains user identity"),UReelSaveSubsystem::PlayerKey(PS),PlayerKey);
            if (Stage==5)
            {
                for (TActorIterator<AReelPlayerState> It(HostGI->GetWorld()); It; ++It)
                    if (UReelSaveSubsystem::PlayerKey(*It)==PlayerKey) It->GetProgression()->AddXP(100);
                PreviousPawn=PC->GetPawn();
                GuestGI->GetSubsystem<UReelSessionSubsystem>()->Reconnect(PC);
                Stage=6;
            }
            else
            {
                Test->AddInfo(TEXT("Two consecutive transport reconnects restored the latest host-owned player progress."));
                Cleanup(); Stage=99;
            }
        }
        return false;
    }
private:
    void Cleanup()
    {
        if (HostGI.IsValid()) HostGI->GetSubsystem<UCommonSessionSubsystem>()->CleanUpSessions();
        if (GuestGI.IsValid()) GuestGI->GetSubsystem<UCommonSessionSubsystem>()->CleanUpSessions();
        GEditor->RequestEndPlayMap();
    }
    FAutomationTestBase* Test;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    TWeakObjectPtr<UGameInstance> HostGI,GuestGI;
    TWeakObjectPtr<APawn> PreviousPawn;
    FString PlayerKey;
    int32 Stage=0;
    double Deadline=0.;
};
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelSessionTest,"REEL.Multiplayer.CommonSessionLAN",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FReelSessionTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FReelSessionCheck(this)); return true;
}
#endif
