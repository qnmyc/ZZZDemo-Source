#include "Player/ReelGASPlayerController.h"
#include "UI/ReelDamageNumber.h"
#include "Player/ReelPlayerState.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "Game/ReelFoundationGameMode.h"
#include "Components/InputComponent.h"
#include "InputCoreTypes.h"
#include "Combat/ReelTargetingComponent.h"
#include "Equipment/ReelEquipmentComponent.h"
#include "Character/ReelEnemyCharacter.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "EngineUtils.h"
#include "AI/ReelEncounterDirector.h"
#include "UI/ReelSelectionHUD.h"
#include "Save/ReelSaveSubsystem.h"
#include "Engine/GameInstance.h"
#include "Settings/ReelUserSettings.h"
#include "Camera/ReelCombatFeedbackComponent.h"
#include "Components/PrimitiveComponent.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "Control/ReelCharacterControl.h"
#include "EngineUtils.h"

AReelGASPlayerController::AReelGASPlayerController()
{
    CombatFeedback = CreateDefaultSubobject<UReelCombatFeedbackComponent>(TEXT("CombatFeedback"));
    DamageNumbers = CreateDefaultSubobject<UReelDamageNumberComponent>(TEXT("DamageNumbers"));
}

void AReelGASPlayerController::ClientShowDamageNumber_Implementation(float Damage, FVector_NetQuantize Location, bool bIncoming)
{
    if (IsLocalController() && DamageNumbers) DamageNumbers->ShowNumber(Damage, Location, bIncoming);
}

void AReelGASPlayerController::PreClientTravel(const FString& PendingURL, ETravelType TravelType, bool bIsSeamlessTravel)
{
    PortraitSubject.Reset();
    SelectionLensRuntime.Reset();
    if (CombatFeedback) CombatFeedback->ResetFeedback();
    if (DamageNumbers) DamageNumbers->ClearNumbers();
    Super::PreClientTravel(PendingURL, TravelType, bIsSeamlessTravel);
}

void AReelGASPlayerController::Destroyed()
{
    // PlayerController::Destroyed removes the Pawn before GameMode::Logout.
    // Capture while the authoritative ASC still has a valid Avatar.
    if (HasAuthority() && GetGameInstance() && UsesLegacyCombatBindings())
        if (auto* PS = GetPlayerState<AReelPlayerState>())
            GetGameInstance()->GetSubsystem<UReelSaveSubsystem>()->RememberPlayer(PS);
    Super::Destroyed();
}

void AReelGASPlayerController::SetupInputComponent()
{
    Super::SetupInputComponent();
    InputComponent->BindKey(EKeys::MouseScrollUp, IE_Pressed, this, &ThisClass::ZoomIn);
    InputComponent->BindKey(EKeys::MouseScrollDown, IE_Pressed, this, &ThisClass::ZoomOut);
    // 原型选角快捷键；战斗能力输入仍经 Enhanced Input + Gameplay Tag。
    if (UsesLegacyCombatBindings())
    {
    InputComponent->BindKey(EKeys::F1, IE_Pressed, this, &ThisClass::SelectQuinn1);
    InputComponent->BindKey(EKeys::F2, IE_Pressed, this, &ThisClass::SelectQuinn2);
    InputComponent->BindKey(EKeys::F3, IE_Pressed, this, &ThisClass::SelectQuinn3);
    InputComponent->BindKey(EKeys::F4, IE_Pressed, this, &ThisClass::SelectQuinn4);
    InputComponent->BindKey(EKeys::One, IE_Pressed, this, &ThisClass::EquipAxe);
    InputComponent->BindKey(EKeys::Two, IE_Pressed, this, &ThisClass::EquipSpear);
    InputComponent->BindKey(EKeys::Three, IE_Pressed, this, &ThisClass::Unequip);
    InputComponent->BindKey(EKeys::Four, IE_Pressed, this, &ThisClass::EquipRifle);
    InputComponent->BindKey(EKeys::Tab, IE_Pressed, this, &ThisClass::ToggleLock);
    InputComponent->BindKey(EKeys::Q, IE_Pressed, this, &ThisClass::TargetLeft);
    InputComponent->BindKey(EKeys::E, IE_Pressed, this, &ThisClass::TargetRight);
    InputComponent->BindKey(EKeys::T, IE_Pressed, this, &ThisClass::RequestTrainingAttack);
    InputComponent->BindKey(EKeys::G, IE_Pressed, this, &ThisClass::StartEncounter);
    }
    if (UsesLegacyCombatBindings())
    {
        InputComponent->BindKey(EKeys::I, IE_Pressed, this, &ThisClass::ShowAttributes);
        InputComponent->BindKey(EKeys::K, IE_Pressed, this, &ThisClass::ShowSkills);
        InputComponent->BindKey(EKeys::H, IE_Pressed, this, &ThisClass::ShowControls);
        InputComponent->BindKey(EKeys::J, IE_Pressed, this, &ThisClass::ShowSaves);
    }
    InputComponent->BindKey(EKeys::O, IE_Pressed, this, &ThisClass::ShowRooms);
    InputComponent->BindKey(EKeys::P, IE_Pressed, this, &ThisClass::ShowSettings);
    InputComponent->BindKey(EKeys::Gamepad_Special_Right, IE_Pressed, this, &ThisClass::ShowSettings);
    if (UsesLegacyCombatBindings())
    {
        InputComponent->BindKey(EKeys::F5, IE_Pressed, this, &ThisClass::QuickSave);
        InputComponent->BindKey(EKeys::F9, IE_Pressed, this, &ThisClass::QuickLoad);
    }
}
void AReelGASPlayerController::AdjustCameraZoom(float Delta)
{
    if (!IsLocalController() || bCombatMenuOpen || bShowMouseCursor || PortraitSubject.IsValid()) return;
    CameraZoomOffset = FMath::Clamp(CameraZoomOffset + Delta, -75.f, 200.f);
}
void AReelGASPlayerController::UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& HiddenComponents)
{
    Super::UpdateHiddenComponents(ViewLocation, HiddenComponents);
    if (!IsLocalController()) return;
    TArray<AActor*,TInlineAllocator<3>> Occluders;
    if (CombatFeedback) CombatFeedback->CollectHandoffOccluders(ViewLocation,Occluders);
    for (AActor* Outgoing : Occluders)
    {
        TArray<AActor*> Parts;
        Outgoing->GetAttachedActors(Parts,true,true);
        Parts.Add(Outgoing);
        for (AActor* Part : Parts)
        {
            if (!IsValid(Part) || Part==GetPawn() || (Part!=Outgoing && Part->IsA<APawn>())) continue;
            TInlineComponentArray<UPrimitiveComponent*> ComponentsToHide(Part);
            for (const auto* Primitive : ComponentsToHide)
                HiddenComponents.Add(Primitive->GetPrimitiveSceneId());
        }
    }
    const AActor* Subject = PortraitSubject.Get();
    if (!Subject || Subject != GetPawn()) return;
    // Per-view culling: never change actor visibility or replication for the other player.
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        if (*It == Subject || It->IsAttachedTo(Subject)) continue;
        TInlineComponentArray<UPrimitiveComponent*> Primitives(*It);
        for (const auto* Primitive : Primitives) HiddenComponents.Add(Primitive->GetPrimitiveSceneId());
    }
}
void AReelGASPlayerController::ShowSaves()
{
    QuerySaveSlots();
    if (auto* HUD = GetHUD<AReelSelectionHUD>()) HUD->TogglePanel(TEXT("Save"));
}
void AReelGASPlayerController::SpendAttribute(EReelAttributeUpgrade Attribute) { if (IsLocalController()) ServerSpendAttribute(Attribute); }
void AReelGASPlayerController::SpendSkill(FGameplayTag Tag) { if (IsLocalController()) ServerSpendSkill(Tag); }
void AReelGASPlayerController::ServerSpendAttribute_Implementation(EReelAttributeUpgrade Attribute)
{
    if (auto* PS = GetPlayerState<AReelPlayerState>())
        if (!PS->GetProgression()->SpendAttribute(Attribute)) ClientNotify(TEXT("Attribute upgrade unavailable."));
}
void AReelGASPlayerController::ServerSpendSkill_Implementation(FGameplayTag Tag)
{
    if (auto* PS = GetPlayerState<AReelPlayerState>())
        if (!PS->GetProgression()->SpendSkill(Tag)) ClientNotify(TEXT("Skill upgrade unavailable."));
}
void AReelGASPlayerController::ManageSaveSlot(int32 Slot, bool bLoad) { if (IsLocalController()) ServerManageSaveSlot(Slot,bLoad); }
void AReelGASPlayerController::ServerManageSaveSlot_Implementation(int32 Slot, bool bLoad)
{
    if (!UsesLegacyCombatBindings()) return;
    if (Slot < 0 || Slot > 2) return;
    if (!IsLocalController()) { ClientNotify(TEXT("The host manages world saves.")); return; }
    auto* Saves = GetGameInstance()->GetSubsystem<UReelSaveSubsystem>();
    const FString Name = FString::Printf(TEXT("REEL_Slot%d"),Slot+1);
    if (bLoad) Saves->LoadParty(this,Name); else Saves->SaveParty(this,Name);
    ClientNotify(Saves->LastError);
    ServerQuerySaveSlots();
}
void AReelGASPlayerController::QuerySaveSlots() { if (IsLocalController()) ServerQuerySaveSlots(); }
void AReelGASPlayerController::ServerQuerySaveSlots_Implementation()
{
    if (!IsLocalController()) { ClientSaveSlots(TEXT("World save slots are managed by the host.")); return; }
    ClientSaveSlots(GetGameInstance()->GetSubsystem<UReelSaveSubsystem>()->DescribeSlots());
}
void AReelGASPlayerController::ClientSaveSlots_Implementation(const FString& Summary) { SaveSlots = Summary; OnNotice.Broadcast(); }
void AReelGASPlayerController::ClientNotify_Implementation(const FString& Text) { LastNotice = Text; OnNotice.Broadcast(); }
void AReelGASPlayerController::TravelToNextMap() { if (IsLocalController()) ServerTravelMap(); }
void AReelGASPlayerController::ServerTravelMap_Implementation()
{
    if (!IsLocalController()) { ClientNotify(TEXT("The host changes maps.")); return; }
    for (TActorIterator<AReelEncounterDirector> It(GetWorld()); It; ++It)
        if (It->IsActive()) { ClientNotify(TEXT("Finish the encounter first.")); return; }
    if (auto* Mode = GetWorld()->GetAuthGameMode<AReelFoundationGameMode>()) Mode->TravelToNextMap();
}
void AReelGASPlayerController::ShowAttributes() { if (auto* HUD = GetHUD<AReelSelectionHUD>()) HUD->TogglePanel(TEXT("Attributes")); }
void AReelGASPlayerController::ShowRooms() { if (auto* HUD = GetHUD<AReelSelectionHUD>()) HUD->TogglePanel(TEXT("Rooms")); }
void AReelGASPlayerController::ShowSettings() { if (auto* HUD = GetHUD<AReelSelectionHUD>()) HUD->TogglePanel(TEXT("Settings")); }
void AReelGASPlayerController::AddYawInput(float Value)
{
    if (CombatFeedback) CombatFeedback->NotifyLookInput(Value);
    const auto* Settings = UReelUserSettings::Get();
    if (auto* Fighter=Cast<AReelPartyCharacter>(GetPawn()); Fighter && !IsLookInputIgnored())
        Fighter->GetCharacterControl()->NotifyManualYaw(Value*(Settings ? Settings->GetLookSensitivity() : 1.f));
    if (GetPawn()) if (auto* Targeting=GetPawn()->FindComponentByClass<UReelTargetingComponent>())
        Targeting->NotifyManualLook(Value * (Settings ? Settings->GetLookSensitivity() : 1.f));
    Super::AddYawInput(Value * (Settings ? Settings->GetLookSensitivity() : 1.f));
}
void AReelGASPlayerController::AddPitchInput(float Value)
{
    if (CombatFeedback && !IsLookInputIgnored()) CombatFeedback->NotifyLookInput(Value,true);
    const auto* Settings = UReelUserSettings::Get();
    Super::AddPitchInput(Value * (Settings ? Settings->GetLookSensitivity() : 1.f));
}
void AReelGASPlayerController::ChangeLocalSetting(int32 Index)
{
    auto* Settings = UReelUserSettings::Get();
    if (!IsLocalController() || !Settings) return;
    switch (Index)
    {
    case 0: Settings->SetOverallScalabilityLevel((Settings->GetOverallScalabilityLevel()+1)%4); break;
    case 1: Settings->SetFrameRateLimit(Settings->GetFrameRateLimit() == 60.f ? 120.f : Settings->GetFrameRateLimit() == 120.f ? 0.f : 60.f); break;
    case 2: Settings->SetVSyncEnabled(!Settings->IsVSyncEnabled()); break;
    case 3: Settings->CycleLookSensitivity(); break;
    default: return;
    }
    Settings->ApplyNonResolutionSettings();
    Settings->SaveSettings();
    ClientNotify(TEXT("Local settings applied and saved."));
}
void AReelGASPlayerController::ShowSkills() { if (auto* HUD = GetHUD<AReelSelectionHUD>()) HUD->TogglePanel(TEXT("Skills")); }
void AReelGASPlayerController::ShowControls() { if (auto* HUD = GetHUD<AReelSelectionHUD>()) HUD->TogglePanel(TEXT("Controls")); }
void AReelGASPlayerController::SetCombatMenuOpen(bool bOpen)
{
    if (!IsLocalController() || bCombatMenuOpen == bOpen) return;
    bCombatMenuOpen = bOpen;
    if (const auto* PS = GetPlayerState<AReelPlayerState>())
    {
        if (auto* ASC = PS->GetReelASC()) ASC->ClearInput();
    }
    // CommonUI owns the balanced move/look locks, cursor and capture mode.
    // This immediate flag gates combat before the router's next-frame update.
}
void AReelGASPlayerController::SelectWeapon(int32 Index) { if (IsLocalController()) ServerSelectWeapon(Index); }
void AReelGASPlayerController::StartEncounter() { if (IsLocalController()) ServerStartEncounter(); }
void AReelGASPlayerController::ServerStartEncounter_Implementation()
{
    if (!UsesLegacyCombatBindings()) return;
    for (TActorIterator<AReelEncounterDirector> It(GetWorld()); It; ++It)
    { It->StartEncounter(this); break; }
}
void AReelGASPlayerController::ServerSelectWeapon_Implementation(int32 Index)
{ if (GetPawn()) if (auto* Equipment = GetPawn()->FindComponentByClass<UReelEquipmentComponent>()) Equipment->Equip(Index); }
void AReelGASPlayerController::ToggleLock()
{ if (GetPawn()) if (auto* Targeting = GetPawn()->FindComponentByClass<UReelTargetingComponent>()) Targeting->ToggleLock(); }
void AReelGASPlayerController::TargetLeft()
{ if (GetPawn()) if (auto* Targeting = GetPawn()->FindComponentByClass<UReelTargetingComponent>()) Targeting->SwitchTarget(-1); }
void AReelGASPlayerController::TargetRight()
{ if (GetPawn()) if (auto* Targeting = GetPawn()->FindComponentByClass<UReelTargetingComponent>()) Targeting->SwitchTarget(1); }
void AReelGASPlayerController::RequestTrainingAttack() { if (IsLocalController()) ServerTrainingAttack(); }
void AReelGASPlayerController::ServerTrainingAttack_Implementation()
{
    if (!UsesLegacyCombatBindings()) return;
    if (!GetPawn()) return;
    auto* PS = GetPlayerState<AReelPlayerState>();
    if (!PS || !PS->GetReelASC() || PS->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Dead)) return;
    AReelEnemyCharacter* Target = nullptr; float Nearest = 350.f;
    for (TActorIterator<AReelEnemyCharacter> It(GetWorld()); It; ++It)
    {
        const float Distance = FVector::Dist(It->GetActorLocation(), GetPawn()->GetActorLocation());
        if (It->AllowsTrainingCommands() && Distance < Nearest) { Nearest = Distance; Target = *It; }
    }
    if (Target)
    {
        const FVector Direction = GetPawn()->GetActorLocation() - Target->GetActorLocation();
        Target->SetActorRotation(FRotator(0.f, Direction.Rotation().Yaw, 0.f));
        Target->GetAbilitySystemComponent()->TryActivateAbilitiesByTag(FGameplayTagContainer(ReelTags::Ability_Attack_Light));
    }
}
void AReelGASPlayerController::SelectCharacter(int32 CharacterIndex)
{
    if (IsLocalController()) ServerSelectCharacter(CharacterIndex);
}
void AReelGASPlayerController::ServerSelectCharacter_Implementation(int32 CharacterIndex)
{
    if (auto* Mode = GetWorld()->GetAuthGameMode<AReelFoundationGameMode>())
        Mode->SwitchCharacter(this, CharacterIndex);
}

void AReelGASPlayerController::PostProcessInput(const float DeltaTime, const bool bGamePaused)
{
    if (const auto* PS = GetPlayerState<AReelPlayerState>())
        if (auto* ASC = PS->GetReelASC()) ASC->ProcessAbilityInput(bGamePaused || bCombatMenuOpen || IsMoveInputIgnored());
    Super::PostProcessInput(DeltaTime, bGamePaused);
}
void AReelGASPlayerController::SetPawn(APawn* InPawn)
{
    PortraitSubject.Reset();
    if (CombatFeedback && GetPawn() && InPawn != GetPawn()) CombatFeedback->BeginHandoff();
    if (const auto* PS = GetPlayerState<AReelPlayerState>())
        if (auto* ASC = PS->GetReelASC()) ASC->ClearInput();
    Super::SetPawn(InPawn);
}
