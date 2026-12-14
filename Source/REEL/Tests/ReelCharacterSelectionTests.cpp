#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UObject/StrongObjectPtr.h"
#include "Player/ReelPlayerState.h"
#include "Player/ReelGASPlayerController.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "Game/ReelFoundationGameMode.h"

class FReelCharacterSelectionCheck : public IAutomationLatentCommand
{
public:
    explicit FReelCharacterSelectionCheck(FAutomationTestBase* InTest) : Test(InTest) {}
    virtual bool Update() override
    {
        if (Stage == 0)
        {
            if (GEditor->PlayWorld)
            {
                Test->AddError(TEXT("Stop PIE before running character selection test."));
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
            Deadline = FPlatformTime::Seconds() + 35.0;
            Stage = 1;
            return false;
        }
        UWorld* Server = nullptr;
        UWorld* Client = nullptr;
        for (const auto& Context : GEngine->GetWorldContexts())
            if (Context.WorldType == EWorldType::PIE && Context.World())
            {
                if (Context.World()->GetNetMode() == NM_ListenServer) Server = Context.World();
                if (Context.World()->GetNetMode() == NM_Client) Client = Context.World();
            }
        if (Stage == 4) return !Server && !Client;
        if (FPlatformTime::Seconds() > Deadline)
        {
            Test->AddError(FString::Printf(TEXT("Character selection timed out: stage %d, selection step %d."), Stage, SelectionStep));
            GEditor->RequestEndPlayMap();
            return true;
        }
        if (!Server || !Client) return false;
        if (Stage == 1)
        {
            for (TActorIterator<AReelGASPlayerController> It(Server); It; ++It)
                if (!It->IsLocalController()) ServerController = *It;
            for (TActorIterator<AReelGASPlayerController> It(Client); It; ++It)
                if (It->IsLocalController()) ClientController = *It;
            if (!ServerController.IsValid() || !ClientController.IsValid()) return false;
            auto* PS = ServerController->GetPlayerState<AReelPlayerState>();
            auto* ClientPS = ClientController->GetPlayerState<AReelPlayerState>();
            if (!PS || !ClientPS || !PS->GetPawn() || !ClientPS->GetPawn() || ClientPS->GetAttributes()->GetCurrentHealth() != 100.f) return false;
            PersistentASC = PS->GetReelASC();
            Test->TestEqual(TEXT("Initial player is Quinn1"), PS->GetPawn()->GetClass()->GetFName(), FName(TEXT("BP_Quinn1_C")));
            PersistentASC->SetNumericAttributeBase(UReelAttributeSet::GetCurrentHealthAttribute(), 73.f);
            PersistentASC->SetNumericAttributeBase(UReelAttributeSet::GetCurrentRageAttribute(), 23.f);
            PreviousPawn = PS->GetPawn();
            ClientController->SelectCharacter(Selections[SelectionStep]);
            Stage = 2;
        }
        else if (Stage == 2)
        {
            auto* PS = ServerController->GetPlayerState<AReelPlayerState>();
            if (!PS || PS->GetSelectedCharacterIndex() != Selections[SelectionStep] || !PS->GetPawn() || PS->GetPawn() == PreviousPawn.Get()) return false;
            Test->TestTrue(TEXT("Switch keeps the same ASC"), PS->GetReelASC() == PersistentASC.Get());
            Test->TestTrue(TEXT("Server ASC rebound"), PersistentASC->GetAvatarActor() == PS->GetPawn());
            Test->TestEqual(TEXT("Switch keeps health"), PS->GetAttributes()->GetCurrentHealth(), 73.f);
            Test->TestEqual(TEXT("Switch keeps rage"), PS->GetAttributes()->GetCurrentRage(), 23.f);
            Test->TestEqual(TEXT("Server uses selected Blueprint"), PS->GetPawn()->GetClass()->GetFName(), ExpectedClass());
            Stage = 3;
        }
        else if (Stage == 3)
        {
            auto* PS = ClientController->GetPlayerState<AReelPlayerState>();
            const int32 Index = Selections[SelectionStep];
            if (!PS || !PS->GetPawn() || PS->GetSelectedCharacterIndex() != Index ||
                PS->GetPawn()->GetClass()->GetFName() != ExpectedClass() ||
                PS->GetSelectedCharacterId() != FName(*FString::Printf(TEXT("Quinn%d"), Index + 1)) ||
                PS->GetReelASC()->GetAvatarActor() != PS->GetPawn() ||
                PS->GetAttributes()->GetCurrentHealth() != 73.f || PS->GetAttributes()->GetCurrentRage() != 23.f) return false;
            ++SelectionStep;
            if (SelectionStep < 4)
            {
                PreviousPawn = ServerController->GetPawn();
                ClientController->SelectCharacter(Selections[SelectionStep]);
                Stage = 2;
            }
            else
            {
                auto* Mode = Server->GetAuthGameMode<AReelFoundationGameMode>();
                APawn* SelectedPawn = ServerController->GetPawn();
                Test->TestFalse(TEXT("Negative selection rejected"), Mode->SwitchCharacter(ServerController.Get(), -1));
                Test->TestFalse(TEXT("Out-of-range selection rejected"), Mode->SwitchCharacter(ServerController.Get(), 1000));
                Test->TestTrue(TEXT("Selecting current character succeeds"), Mode->SwitchCharacter(ServerController.Get(), 0));
                Test->TestTrue(TEXT("Invalid or repeated selection preserves pawn"), ServerController->GetPawn() == SelectedPawn);
                Test->AddInfo(TEXT("Client RPC selected Quinn2, Quinn3, Quinn4 and Quinn1; identity, Pawn, ASC and vitals synchronized."));
                GEditor->RequestEndPlayMap();
                Stage = 4;
            }
        }
        return false;
    }
private:
    FName ExpectedClass() const { return FName(*FString::Printf(TEXT("BP_Quinn%d_C"), Selections[SelectionStep] + 1)); }
    FAutomationTestBase* Test;
    int32 Stage = 0;
    int32 SelectionStep = 0;
    const int32 Selections[4] = {1, 2, 3, 0};
    double Deadline = 0;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    TWeakObjectPtr<AReelGASPlayerController> ServerController;
    TWeakObjectPtr<AReelGASPlayerController> ClientController;
    TWeakObjectPtr<UReelAbilitySystemComponent> PersistentASC;
    TWeakObjectPtr<APawn> PreviousPawn;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelCharacterSelectionTest, "REEL.Network.CharacterSelection",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelCharacterSelectionTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FReelCharacterSelectionCheck(this));
    return true;
}
#endif
