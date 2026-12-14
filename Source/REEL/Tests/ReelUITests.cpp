#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UObject/StrongObjectPtr.h"
#include "Player/ReelGASPlayerController.h"
#include "Player/ReelPlayerState.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "AbilitySystem/ReelDamageExecution.h"
#include "Equipment/ReelEquipmentComponent.h"
#include "Equipment/ReelEquipmentInstance.h"
#include "Inventory/ReelInventoryItem.h"
#include "UI/ReelSelectionHUD.h"
#include "UI/ReelOverlayController.h"
#include "UI/ReelOverlayWidget.h"
#include "Components/TextBlock.h"

class FReelUIRemoteCheck : public IAutomationLatentCommand
{
public:
    explicit FReelUIRemoteCheck(FAutomationTestBase* InTest) : Test(InTest) {}
    bool Update() override
    {
        if (Stage == 0)
        {
            if (GEditor->PlayWorld) { Test->AddError(TEXT("Stop PIE first")); return true; }
            Settings.Reset(NewObject<ULevelEditorPlaySettings>(GetTransientPackage(),NAME_None,RF_Transient,
                GetMutableDefault<ULevelEditorPlaySettings>()));
            Settings->SetPlayNetMode(PIE_ListenServer);
            Settings->SetRunUnderOneProcess(true);
            Settings->SetPlayNumberOfClients(2);
            Settings->SetClientWindowSize(FIntPoint(1280,720));
            FRequestPlaySessionParams Params;
            Params.EditorPlaySettings = Settings.Get();
            Params.GlobalMapOverride = TEXT("/Game/ThirdPerson/Lvl_ThirdPerson");
            Params.bAllowOnlineSubsystem = false;
            GEditor->RequestPlaySession(Params);
            Deadline = FPlatformTime::Seconds() + 35.; Stage = 1; return false;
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
            Test->AddError(FString::Printf(TEXT("UI timed out at stage %d"),Stage));
            GEditor->RequestEndPlayMap(); return true;
        }
        if (!Server || !Client) return false;
        if (Stage == 1)
        {
            for (TActorIterator<AReelGASPlayerController> It(Server); It; ++It) if (!It->IsLocalController()) SPC = *It;
            for (TActorIterator<AReelGASPlayerController> It(Client); It; ++It) if (It->IsLocalController()) CPC = *It;
            if (!CPC.IsValid() || !SPC.IsValid() || !CPC->GetPawn() || !SPC->GetPawn()) return false;
            auto* HUD = CPC->GetHUD<AReelSelectionHUD>();
            if (!HUD || !HUD->GetOverlayWidget() || !HUD->GetOverlayController()) return false;
            Controller = HUD->GetOverlayController();
            if (Controller->Data.Weapon != TEXT("SCAR") || Controller->Data.Magazine != 30 || Controller->Data.MaxHealth != 100.f) return false;
            if (!Controller->Data.Abilities.Contains(TEXT("Fire"))) return false;
            Test->TestNotNull(TEXT("UMG health label exists"), HUD->GetOverlayWidget()->GetWidgetFromName(TEXT("HealthValue")));
            // Reinitialization must not duplicate dependencies or replace the controller.
            Test->TestTrue(TEXT("Same player initialization is idempotent"), Controller->Initialize(CPC.Get()));
            auto* PS = SPC->GetPlayerState<AReelPlayerState>();
            PS->GetReelASC()->SetNumericAttributeBase(UReelAttributeSet::GetCurrentHealthAttribute(),73.f);
            auto* Item = SPC->GetPawn()->FindComponentByClass<UReelEquipmentComponent>()->GetCurrentInstance()->GetInstigator();
            Item->RemoveStatTagStack(ReelTags::Weapon_Ammo_Magazine,3);
            Stage = 2;
        }
        else if (Stage == 2)
        {
            if (Controller->Data.Health != 73.f || Controller->Data.Magazine != 27) return false;
            auto* HUD = CPC->GetHUD<AReelSelectionHUD>();
            auto* Widget = HUD->GetOverlayWidget();
            auto* Health = Cast<UTextBlock>(Widget->GetWidgetFromName(TEXT("HealthValue")));
            Test->TestTrue(TEXT("Replicated health updates actual UMG text"), Health && Health->GetText().ToString().Contains(TEXT("73")));
            Widget->TogglePanel(TEXT("Attributes"));
            Test->TestTrue(TEXT("Attribute panel opens"), Widget->IsPanelOpen());
            Stage = 21;
        }
        else if (Stage == 21)
        {
            if (!CPC->IsMoveInputIgnored()) return false;
            auto* Widget = CPC->GetHUD<AReelSelectionHUD>()->GetOverlayWidget();
            Test->TestTrue(TEXT("Menu blocks movement and combat input"), CPC->IsMoveInputIgnored() && CPC->IsCombatMenuOpen());
            Widget->TogglePanel(TEXT("Skills"));
            Widget->TogglePanel(TEXT("Skills"));
            Stage = 22;
        }
        else if (Stage == 22)
        {
            if (CPC->IsMoveInputIgnored()) return false;
            Test->TestFalse(TEXT("Panel switch does not stack input locks"), CPC->IsMoveInputIgnored());
            CPC->SelectWeapon(0); Stage = 3;
        }
        else if (Stage == 3)
        {
            if (Controller->Data.Weapon != TEXT("Axe") || Controller->Data.bRanged) return false;
            Test->TestEqual(TEXT("Melee clears displayed ammo"), Controller->Data.Magazine,0);
            Test->TestFalse(TEXT("Removing rifle removes fire from skill list"), Controller->Data.Abilities.Contains(TEXT("Fire")));
            CPC->SelectWeapon(2); Stage = 4;
        }
        else if (Stage == 4)
        {
            if (!Controller->Data.bRanged || Controller->Data.Magazine != 27) return false;
            CPC->SelectCharacter(1); Stage = 5;
        }
        else if (Stage == 5)
        {
            if (Controller->Data.Character != TEXT("Quinn2") || Controller->Data.Magazine != 27 || Controller->Data.Weapon != TEXT("SCAR")) return false;
            auto* HUD = CPC->GetHUD<AReelSelectionHUD>();
            Test->TestTrue(TEXT("Pawn change preserves one overlay controller"), HUD->GetOverlayController() == Controller.Get());
            Test->TestEqual(TEXT("Pawn change retains health UI"), Controller->Data.Health,73.f);
            Controller->Shutdown();
            Controller->Initialize(CPC.Get());
            Stage = 6;
        }
        else if (Stage == 6)
        {
            if (Controller->Data.Health != 73.f || Controller->Data.Magazine != 27) return false;
            auto* ASC = SPC->GetPlayerState<AReelPlayerState>()->GetReelASC();
            auto Spec = ASC->MakeOutgoingSpec(UReelDamageEffect::StaticClass(),1.f,ASC->MakeEffectContext());
            Spec.Data->SetSetByCallerMagnitude(ReelTags::Data_Damage_Base,10000.f);
            ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
            Stage = 7;
        }
        else if (Stage == 7)
        {
            if (Controller->Data.Health != 0.f || !Controller->Data.State.Contains(TEXT("DEFEATED"))) return false;
            Stage = 8;
        }
        else if (Stage == 8)
        {
            if (Controller->Data.Health != 100.f || Controller->Data.Magazine != 27 || Controller->Data.Weapon != TEXT("SCAR")) return false;
            Test->TestFalse(TEXT("Respawn removes defeated UI state"), Controller->Data.State.Contains(TEXT("DEFEATED")));
            Test->AddInfo(TEXT("Remote UMG, ammo, weapon, selection, menu input, rebind cleanup and death/respawn passed."));
            GEditor->RequestEndPlayMap(); Stage = 99;
        }
        return false;
    }
private:
    FAutomationTestBase* Test;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    TWeakObjectPtr<AReelGASPlayerController> SPC,CPC;
    TWeakObjectPtr<UReelOverlayController> Controller;
    int32 Stage = 0;
    double Deadline = 0.;
};
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelUIRemoteTest,"REEL.UI.RemoteOverlay",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FReelUIRemoteTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FReelUIRemoteCheck(this));
    return true;
}
#endif
