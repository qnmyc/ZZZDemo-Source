// Development-only verification entry point for a cooked game, without editor APIs.
// REEL integration harness; follows Lyra's separation of development commands from gameplay.
#if !UE_BUILD_SHIPPING
#include "REEL.h"
#include "HAL/IConsoleManager.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/AssetManager.h"
#include "Containers/Ticker.h"
#include "Player/ReelGASPlayerController.h"
#include "Player/ReelPlayerState.h"
#include "Player/ReelPawnExtensionComponent.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Equipment/ReelEquipmentComponent.h"
#include "Equipment/ReelEquipmentInstance.h"
#include "Data/ReelWeaponDefinition.h"
#include "UI/ReelSelectionHUD.h"
#include "Online/ReelSessionSubsystem.h"
#include "CommonSessionSubsystem.h"
#include "CommonInputSettings.h"
#include "ICommonInputModule.h"
#include "Game/ReelFoundationGameMode.h"
#include "CommonUITypes.h"
#include "Settings/ReelUserSettings.h"

namespace ReelPackagedSmoke
{
FString FindProblem(UWorld* World)
{
    auto* PC = World ? Cast<AReelGASPlayerController>(World->GetFirstPlayerController()) : nullptr;
    if (!PC || !PC->GetPawn()) return TEXT("Player controller or Pawn unavailable");
    if (const auto* Mode = World->GetAuthGameMode<AReelFoundationGameMode>(); Mode && !Mode->IsCharacterContentReady())
        return TEXT("Character content not ready");
    auto* PS = PC->GetPlayerState<AReelPlayerState>();
    auto* ASC = PS ? PS->GetReelASC() : nullptr;
    if (!ASC || ASC->GetOwnerActor() != PS || ASC->GetAvatarActor() != PC->GetPawn()) return TEXT("ASC owner/avatar mismatch");
    const auto* Extension = PC->GetPawn()->FindComponentByClass<UReelPawnExtensionComponent>();
    if (!Extension || !Extension->HasReachedInitState(ReelTags::InitState_GameplayReady)) return TEXT("Pawn initialization not ready");
    const auto* Equipment = PC->GetPawn()->FindComponentByClass<UReelEquipmentComponent>();
    const auto* Definition = Equipment ? Equipment->GetDefinition() : nullptr;
    if (!Definition || !Definition->bRanged || !Definition->Mesh || !Definition->AnimInstanceClass ||
        !Definition->FireAnimation || !Definition->ReloadAnimation || !Equipment->GetWeapon() ||
        !Equipment->GetCurrentInstance()->GetInstigator()) return TEXT("Rifle resources or inventory instance unavailable");
    if (ASC->GetActivatableAbilities().IsEmpty() || PS->GetAttributes()->GetCurrentHealth() <= 0.f) return TEXT("Abilities or initial vitals unavailable");
    const auto* HUD = PC->GetHUD<AReelSelectionHUD>();
    if (!HUD || !HUD->GetOverlayWidget() || !HUD->GetOverlayController()) return TEXT("Cooked HUD asset unavailable");
    // NullRHI does not initialize the Slate input subsystem. Use the module's
    // validated settings instance, as CommonUI does, rather than an unloaded CDO.
    auto& InputSettings = ICommonInputModule::GetSettings();
    InputSettings.ValidateData();
    const auto Back = InputSettings.GetDefaultBackAction();
    if (!Back.GetRow<FCommonInputActionDataBase>(TEXT("REEL packaged verification"))) return TEXT("CommonUI back action unavailable");
    if (!UReelUserSettings::Get()) return TEXT("Custom local settings unavailable");
    if (!World->GetGameInstance()->GetSubsystem<UReelSessionSubsystem>() ||
        !World->GetGameInstance()->GetSubsystem<UCommonSessionSubsystem>()) return TEXT("Session framework unavailable");
    for (const TCHAR* Path : { TEXT("/Game/ThirdPerson/Lvl_ThirdPerson.Lvl_ThirdPerson"), TEXT("/Game/REEL/Maps/CombatYard.CombatYard") })
        if (!UAssetManager::Get().GetPrimaryAssetIdForPath(FSoftObjectPath(Path)).IsValid()) return TEXT("Cooked travel map registry incomplete");
    return FString();
}
bool Check(TWeakObjectPtr<UGameInstance> WeakInstance, int32& Retries)
{
    auto* Instance = WeakInstance.Get();
    if (!Instance) return false;
    auto* World = Instance->GetWorld();
    const FString Problem = FindProblem(World);
    if (Problem.IsEmpty())
    {
        UE_LOG(LogREEL, Display, TEXT("REEL_SMOKE PASS map=%s netmode=%d editor=%d; ASC, InitState, rifle assets, inventory, HUD, CommonUI, settings and sessions ready."),
            *World->GetMapName(), int32(World->GetNetMode()), int32(GIsEditor));
        return false;
    }
    if (Retries <= 0)
    {
        UE_LOG(LogREEL, Error, TEXT("REEL_SMOKE FAIL: %s"), *Problem);
        return false;
    }
    --Retries;
    return true;
}
FAutoConsoleCommandWithWorld Command(
    TEXT("Reel.ValidateFoundation"),
    TEXT("Verify cooked REEL foundation dependencies and report REEL_SMOKE PASS/FAIL without changing progress."),
    FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
    {
        if (!World) { UE_LOG(LogREEL, Error, TEXT("REEL_SMOKE FAIL: no game world")); return; }
        // A network URL first creates an Entry world, then replaces it after the
        // handshake. Keep verification with the GI instead of the Entry timer manager.
        TWeakObjectPtr<UGameInstance> Instance(World->GetGameInstance());
        FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda(
            [Instance, Retries = 50](float) mutable { return Check(Instance, Retries); }), .1f);
    }));
}
#endif
