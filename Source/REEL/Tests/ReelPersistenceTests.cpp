#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UObject/StrongObjectPtr.h"
#include "Player/ReelGASPlayerController.h"
#include "Player/ReelPlayerState.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Inventory/ReelInventoryComponent.h"
#include "Inventory/ReelInventoryItem.h"
#include "Inventory/ReelPickup.h"
#include "Save/ReelCheckpoint.h"
#include "Save/ReelSaveSubsystem.h"
#include "Kismet/GameplayStatics.h"

class FReelPersistenceCheck : public IAutomationLatentCommand
{
public:
    explicit FReelPersistenceCheck(FAutomationTestBase* InTest) : Test(InTest) {}
    bool Update() override
    {
        if (Stage == 0)
        {
            if (GEditor->PlayWorld) { Test->AddError(TEXT("Stop PIE first")); return true; }
            Settings.Reset(NewObject<ULevelEditorPlaySettings>(GetTransientPackage(), NAME_None, RF_Transient,
                GetMutableDefault<ULevelEditorPlaySettings>()));
            Settings->SetPlayNetMode(PIE_ListenServer);
            Settings->SetRunUnderOneProcess(true);
            Settings->SetPlayNumberOfClients(2);
            FRequestPlaySessionParams Params;
            Params.EditorPlaySettings = Settings.Get();
            Params.GlobalMapOverride = TEXT("/Game/ThirdPerson/Lvl_ThirdPerson");
            Params.bAllowOnlineSubsystem = false;
            GEditor->RequestPlaySession(Params);
            Slot = TEXT("REEL_Automation_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
            Deadline = FPlatformTime::Seconds() + 45.;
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
        if (Stage == 99) return !Server && !Client;
        if (FPlatformTime::Seconds() > Deadline)
        {
            Test->AddError(FString::Printf(TEXT("Persistence timed out at stage %d"), Stage));
            UGameplayStatics::DeleteGameInSlot(Slot, 0);
            GEditor->RequestEndPlayMap();
            return true;
        }
        if (!Server || !Client) return false;
        if (Stage == 1)
        {
            for (TActorIterator<AReelGASPlayerController> It(Server); It; ++It)
                if (It->IsLocalController()) Host = *It; else SPC = *It;
            for (TActorIterator<AReelGASPlayerController> It(Client); It; ++It)
                if (It->IsLocalController()) CPC = *It;
            if (!Host.IsValid() || !SPC.IsValid() || !CPC.IsValid() || !SPC->GetPawn() || !CPC->GetPawn()) return false;
            auto* PS = SPC->GetPlayerState<AReelPlayerState>();
            if (PS->GetInventory()->GetItems().IsEmpty()) return false;
            PS->GetProgression()->AddXP(250);
            CPC->SpendAttribute(EReelAttributeUpgrade::Attack);
            CPC->SpendSkill(ReelTags::Ability_Attack_Cleave);
            Stage = 2;
        }
        else if (Stage == 2)
        {
            auto* CPS = CPC->GetPlayerState<AReelPlayerState>();
            if (!CPS || CPS->GetProgression()->GetSkillRank(ReelTags::Ability_Attack_Cleave) != 1 ||
                CPS->GetAttributes()->GetAttackPower() != 24.f) return false;
            Test->TestEqual(TEXT("Remote XP and point spending replicate"), CPS->GetProgression()->GetState().XP, 250);
            for (TActorIterator<AReelCheckpoint> It(Server); It; ++It) { Checkpoint = *It; break; }
            for (TActorIterator<AReelPickup> It(Server); It; ++It) { Pickup = *It; break; }
            if (!Checkpoint.IsValid() || !Pickup.IsValid()) { Test->AddError(TEXT("Persistent map actors missing")); Stage = 98; return false; }
            SPC->GetPawn()->SetActorLocation(Checkpoint->GetActorLocation()+FVector(0,0,100), false, nullptr, ETeleportType::TeleportPhysics);
            Stage = 3;
        }
        else if (Stage == 3)
        {
            auto* PS = SPC->GetPlayerState<AReelPlayerState>();
            if (!PS->HasCheckpoint()) return false;
            Test->TestTrue(TEXT("Checkpoint overlap stores stable id"), Checkpoint->GetSavedFlag());
            SPC->GetPawn()->SetActorLocation(Pickup->GetActorLocation()+FVector(0,0,50), false, nullptr, ETeleportType::TeleportPhysics);
            Stage = 4;
        }
        else if (Stage == 4)
        {
            if (!Pickup->GetSavedFlag()) return false;
            auto* Saves = Server->GetGameInstance()->GetSubsystem<UReelSaveSubsystem>();
            Test->TestFalse(TEXT("Remote client cannot save party"), Saves->SaveParty(SPC.Get(), Slot));
            Test->TestTrue(TEXT("Host writes unique test slot"), Saves->SaveParty(Host.Get(), Slot));
            Saved.Reset(Cast<UReelSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0)));
            if (!Saved.IsValid()) { Test->AddError(TEXT("Disk save missing")); Stage = 98; return false; }
            auto* PS = SPC->GetPlayerState<AReelPlayerState>();
            const int32 XP = PS->GetProgression()->GetState().XP;
            Saved->Version = 999;
            Test->TestFalse(TEXT("Future schema rejected before mutation"), Saves->Apply(Server, Saved.Get()));
            Test->TestEqual(TEXT("Invalid save leaves current XP unchanged"), PS->GetProgression()->GetState().XP, XP);
            Saved->Version = 1;
            PS->GetProgression()->AddXP(200);
            PS->GetReelASC()->SetNumericAttributeBase(UReelAttributeSet::GetCurrentHealthAttribute(), 40.f);
            Pickup->RestoreSavedFlag(false);
            Checkpoint->RestoreSavedFlag(false);
            Test->TestTrue(TEXT("Host loads disk snapshot"), Saves->LoadParty(Host.Get(), Slot));
            Stage = 5;
        }
        else if (Stage == 5)
        {
            auto* CPS = CPC->GetPlayerState<AReelPlayerState>();
            if (CPS->GetProgression()->GetState().XP != 250 || CPS->GetAttributes()->GetCurrentHealth() != 110.f || !CPS->HasCheckpoint()) return false;
            Test->TestTrue(TEXT("Pickup flag restored"), Pickup->GetSavedFlag());
            Test->TestTrue(TEXT("Checkpoint flag restored"), Checkpoint->GetSavedFlag());
            Test->TestEqual(TEXT("Restored attribute investment replicates"), CPS->GetAttributes()->GetAttackPower(), 24.f);
            Test->AddInfo(TEXT("Remote growth RPCs, checkpoint, pickup, authority, version rejection and disk save/load passed."));
            Stage = 98;
        }
        if (Stage == 98)
        {
            UGameplayStatics::DeleteGameInSlot(Slot, 0);
            GEditor->RequestEndPlayMap();
            Stage = 99;
        }
        return false;
    }
private:
    FAutomationTestBase* Test;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    TStrongObjectPtr<UReelSaveGame> Saved;
    TWeakObjectPtr<AReelGASPlayerController> Host, SPC, CPC;
    TWeakObjectPtr<AReelCheckpoint> Checkpoint;
    TWeakObjectPtr<AReelPickup> Pickup;
    FString Slot;
    int32 Stage = 0;
    double Deadline = 0.;
};
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelPersistenceTest, "REEL.Persistence.RemoteGrowthAndDiskSave", EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FReelPersistenceTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FReelPersistenceCheck(this));
    return true;
}
#endif
