#include "Save/ReelSaveSubsystem.h"
#include "Save/ReelPersistentActor.h"
#include "Player/ReelPlayerState.h"
#include "PartyCombat/ReelPartyPlayerState.h"
#include "Player/ReelGASPlayerController.h"
#include "Game/ReelFoundationGameMode.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Progression/ReelProgressionEffects.h"
#include "Inventory/ReelInventoryComponent.h"
#include "Inventory/ReelInventoryItem.h"
#include "Equipment/ReelEquipmentComponent.h"
#include "Data/ReelPawnData.h"
#include "Data/ReelWeaponDefinition.h"
#include "AI/ReelEncounterDirector.h"
#include "Kismet/GameplayStatics.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"

FString UReelSaveSubsystem::CurrentMap(UWorld* World)
{
    return World ? UWorld::RemovePIEPrefix(World->GetOutermost()->GetName()) : FString();
}
FString UReelSaveSubsystem::PlayerKey(const AReelPlayerState* PS)
{
    return PS->GetUniqueId().IsValid() ? PS->GetUniqueId()->ToString() : PS->GetPlayerName();
}
bool UReelSaveSubsystem::IsHost(APlayerController* PC) const
{
    return PC && PC->HasAuthority() && PC->IsLocalController() && !PC->GetPlayerState<AReelPartyPlayerState>();
}
FReelSavedPlayer UReelSaveSubsystem::CapturePlayer(AReelPlayerState* PS)
{
    FReelSavedPlayer Saved;
    Saved.PlayerKey = PlayerKey(PS);
    const auto* Controller = Cast<APlayerController>(PS->GetOwner());
    Saved.bHost = Controller && Controller->IsLocalController();
    Saved.Progress = PS->GetProgression()->GetState();
    Saved.CharacterId = PS->GetSelectedCharacterId();
    Saved.Health = PS->GetAttributes()->GetCurrentHealth();
    Saved.Rage = PS->GetAttributes()->GetCurrentRage();
    if (const auto* Avatar = PS->GetReelASC()->GetAvatarActor())
    {
        Saved.Transform = Avatar->GetActorTransform();
        if (const auto* Equipment = Avatar->FindComponentByClass<UReelEquipmentComponent>())
            if (const auto* Definition = Equipment->GetDefinition()) Saved.WeaponId = Definition->WeaponId;
    }
    for (const auto* Item : PS->GetInventory()->GetItems())
        if (const auto* Definition = Item->GetDefinition(); Definition && Definition->bRanged)
        {
            auto& Ammo = Saved.Inventory.AddDefaulted_GetRef();
            Ammo.WeaponId = Definition->WeaponId;
            Ammo.Magazine = Item->GetStatTagStackCount(ReelTags::Weapon_Ammo_Magazine);
            Ammo.Reserve = Item->GetStatTagStackCount(ReelTags::Weapon_Ammo_Reserve);
        }
    Saved.CheckpointId = PS->GetCheckpointId();
    Saved.CheckpointTransform = PS->GetCheckpointTransform();
    Saved.bHasCheckpoint = PS->HasCheckpoint();
    return Saved;
}
bool UReelSaveSubsystem::ValidatePlayer(AReelPlayerState* PS, const FReelSavedPlayer& Saved)
{
    if (!PS || !PS->GetPawnData() || !PS->GetProgression()->ValidateState(Saved.Progress)) return false;
    const auto* Mode = PS->GetWorld()->GetAuthGameMode<AReelFoundationGameMode>();
    if (!Mode || Mode->FindCharacterIndex(Saved.CharacterId) < 0) return false;
    const auto ValidTransform = [](const FTransform& Transform)
    {
        return Transform.IsValid() && Transform.GetScale3D().Equals(FVector::OneVector,.001) &&
            Transform.GetLocation().GetAbsMax() < 10000000.f;
    };
    if (!ValidTransform(Saved.Transform) || (Saved.bHasCheckpoint && (!ValidTransform(Saved.CheckpointTransform) || Saved.CheckpointId.IsNone()))) return false;
    const auto* Rules = PS->GetProgression()->GetData();
    const float MaxHealth = PS->GetReelASC()->GetNumericAttributeBase(UReelAttributeSet::GetMaxHealthAttribute()) +
        Saved.Progress.HealthPoints*Rules->HealthPerPoint+(Saved.Progress.Level-1)*Rules->HealthPerLevel;
    if (!FMath::IsFinite(Saved.Health) || Saved.Health <= 0.f || Saved.Health > MaxHealth ||
        !FMath::IsFinite(Saved.Rage) || Saved.Rage < 0 || Saved.Rage > PS->GetAttributes()->GetMaxRage()) return false;
    bool bWeaponFound = Saved.WeaponId.IsNone();
    TSet<FName> Seen;
    for (const auto& Ammo : Saved.Inventory)
    {
        if (Seen.Contains(Ammo.WeaponId) || Ammo.Magazine < 0 || Ammo.Reserve < 0 || Ammo.Reserve > 9999) return false;
        Seen.Add(Ammo.WeaponId);
        const auto* Definition = PS->GetPawnData()->Weapons.FindByPredicate([&Ammo](const auto& D) { return D && D->WeaponId == Ammo.WeaponId && D->bRanged; });
        if (!Definition || Ammo.Magazine > (*Definition)->MagazineSize) return false;
    }
    for (const auto& Definition : PS->GetPawnData()->Weapons)
        if (Definition)
        {
            if (Definition->WeaponId == Saved.WeaponId) bWeaponFound = true;
            if (Definition->bRanged && !Seen.Contains(Definition->WeaponId)) return false;
        }
    return bWeaponFound;
}
bool UReelSaveSubsystem::RestorePlayer(AReelPlayerState* PS, const FReelSavedPlayer& Saved)
{
    if (!PS || !PS->HasAuthority() || !ValidatePlayer(PS,Saved)) return false;
    auto* Controller = Cast<AReelGASPlayerController>(PS->GetOwner());
    auto* Mode = PS->GetWorld()->GetAuthGameMode<AReelFoundationGameMode>();
    if (!Controller || !Controller->GetPawn()) return false;
    const int32 CharacterIndex = Mode->FindCharacterIndex(Saved.CharacterId);
    // Validate and prepare the new Pawn before changing numerical progress.
    if (PS->GetSelectedCharacterIndex() != CharacterIndex && !Mode->SwitchCharacter(Controller,CharacterIndex)) return false;
    auto* ASC = PS->GetReelASC();
    ASC->ClearInput();
    ASC->CancelAllAbilities();
    FGameplayTagContainer Ephemeral;
    Ephemeral.AddTag(ReelTags::State_Raging);
    Ephemeral.AddTag(ReelTags::State_Invulnerable);
    Ephemeral.AddTag(ReelTags::State_Stunned);
    ASC->RemoveActiveEffectsWithGrantedTags(Ephemeral);
    if (!PS->GetProgression()->Restore(Saved.Progress)) return false;
    for (const auto& Ammo : Saved.Inventory)
        for (auto* Item : PS->GetInventory()->GetItems())
            if (Item->GetDefinition()->WeaponId == Ammo.WeaponId) Item->RestoreAmmo(Ammo.Magazine,Ammo.Reserve);
    auto Vitals = ASC->MakeOutgoingSpec(UReelRestoreVitalsEffect::StaticClass(),1,ASC->MakeEffectContext());
    Vitals.Data->SetSetByCallerMagnitude(ReelTags::Data_Health_Restore,Saved.Health);
    Vitals.Data->SetSetByCallerMagnitude(ReelTags::Data_Rage_Restore,Saved.Rage);
    ASC->ApplyGameplayEffectSpecToSelf(*Vitals.Data.Get());
    int32 Index = -1;
    for (int32 I = 0; I < PS->GetPawnData()->Weapons.Num(); ++I)
        if (PS->GetPawnData()->Weapons[I] && PS->GetPawnData()->Weapons[I]->WeaponId == Saved.WeaponId) Index = I;
    if (auto* Equipment = Controller->GetPawn()->FindComponentByClass<UReelEquipmentComponent>()) Equipment->Equip(Index);
    if (!Saved.bUseSpawnPoint) Controller->GetPawn()->SetActorTransform(Saved.Transform,false,nullptr,ETeleportType::TeleportPhysics);
    PS->SetCheckpoint(Saved.bHasCheckpoint ? Saved.CheckpointId : NAME_None,Saved.CheckpointTransform);
    return true;
}
const FReelSavedPlayer* UReelSaveSubsystem::FindPlayer(const UReelSaveGame* Save, AReelPlayerState* PS) const
{
    const FString Key = PlayerKey(PS);
    if (const auto* Saved = Save->Players.FindByPredicate([&Key](const auto& P) { return P.PlayerKey == Key; })) return Saved;
    const auto* Controller = Cast<APlayerController>(PS->GetOwner());
    return Controller && Controller->IsLocalController() ? Save->Players.FindByPredicate([](const auto& P) { return P.bHost; }) : nullptr;
}
UReelSaveGame* UReelSaveSubsystem::Capture(UWorld* World)
{
    if (!World || World->GetNetMode() == NM_Client) return nullptr;
    auto* Save = NewObject<UReelSaveGame>(this);
    Save->Map = CurrentMap(World);
    Save->SavedAt = FDateTime::UtcNow();
    for (TActorIterator<AReelPlayerState> It(World); It; ++It)
        if (It->GetReelASC()->GetAvatarActor()) Save->Players.Add(CapturePlayer(*It));
    for (TActorIterator<AActor> It(World); It; ++It)
        if (const auto* Persistent = Cast<IReelPersistentActor>(*It))
        {
            auto& Record = Save->Actors.AddDefaulted_GetRef();
            Record.Id = Persistent->GetPersistentId();
            Record.bFlag = Persistent->GetSavedFlag();
        }
    for (TActorIterator<AReelEncounterDirector> It(World); It; ++It) { Save->EncounterWave = It->GetWave(); break; }
    auto* Map = MapHistory.FindByPredicate([Save](const auto& M) { return M.Map == Save->Map; });
    if (!Map) Map = &MapHistory.AddDefaulted_GetRef();
    Map->Map = Save->Map;
    Map->Actors = Save->Actors;
    Map->EncounterWave = Save->EncounterWave;
    Save->Maps = MapHistory;
    return Save;
}
bool UReelSaveSubsystem::Validate(UWorld* World, const UReelSaveGame* Save) const
{
    if (!World || !Save || Save->Version != 1 || Save->Map != CurrentMap(World) || Save->Players.IsEmpty() ||
        Save->Players.Num() > 64 || Save->Actors.Num() > 10000 || Save->EncounterWave < 0 || Save->EncounterWave > 1000000) return false;
    TSet<FString> Keys;
    for (const auto& Player : Save->Players)
    {
        if (Keys.Contains(Player.PlayerKey)) return false;
        Keys.Add(Player.PlayerKey);
    }
    TSet<FName> Ids;
    for (const auto& Actor : Save->Actors)
    {
        if (Actor.Id.IsNone() || Ids.Contains(Actor.Id)) return false;
        Ids.Add(Actor.Id);
    }
    for (TActorIterator<AReelPlayerState> It(World); It; ++It)
        if (const auto* Player = FindPlayer(Save,*It))
            if (!ValidatePlayer(*It,*Player)) return false;
    return true;
}
bool UReelSaveSubsystem::Apply(UWorld* World, UReelSaveGame* Save)
{
    if (!Validate(World,Save)) return false;
    auto* Previous = Capture(World);
    for (TActorIterator<AReelPlayerState> It(World); It; ++It)
        if (const auto* Player = FindPlayer(Save,*It))
            if (!RestorePlayer(*It,*Player))
            {
                // Schema/budget errors have already been rejected. If spawning
                // a replacement Pawn fails, restore the players already changed.
                for (TActorIterator<AReelPlayerState> Rollback(World); Rollback; ++Rollback)
                    if (const auto* Before = FindPlayer(Previous,*Rollback)) RestorePlayer(*Rollback,*Before);
                MapHistory = Previous->Maps;
                return false;
            }
    MapHistory = Save->Maps;
    for (TActorIterator<AActor> It(World); It; ++It)
        if (auto* Persistent = Cast<IReelPersistentActor>(*It))
            if (const auto* Record = Save->Actors.FindByPredicate([Persistent](const auto& R) { return R.Id == Persistent->GetPersistentId(); }))
                Persistent->RestoreSavedFlag(Record->bFlag);
    for (TActorIterator<AReelEncounterDirector> It(World); It; ++It) It->RestoreWave(Save->EncounterWave);
    return true;
}
bool UReelSaveSubsystem::SaveParty(APlayerController* Requester, const FString& Slot)
{
    if (!IsHost(Requester) || !Slot.StartsWith(TEXT("REEL_")) || Slot.Contains(TEXT("/")) || Slot.Contains(TEXT("\\"))) return false;
    auto* Save = Capture(Requester->GetWorld());
    if (!Validate(Requester->GetWorld(),Save)) { LastError = TEXT("Save unavailable while a player is defeated."); return false; }
    const bool bSuccess = UGameplayStatics::SaveGameToSlot(Save,Slot,0);
    LastError = bSuccess ? TEXT("Saved.") : TEXT("Could not write save slot.");
    return bSuccess;
}
bool UReelSaveSubsystem::LoadParty(APlayerController* Requester, const FString& Slot)
{
    if (!IsHost(Requester) || !Slot.StartsWith(TEXT("REEL_")) || Slot.Contains(TEXT("/")) || Slot.Contains(TEXT("\\"))) return false;
    for (TActorIterator<AReelPlayerState> It(Requester->GetWorld()); It; ++It)
        if (It->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Dead) ||
            It->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Stunned))
        {
            LastError = TEXT("Wait until every player can act before loading.");
            return false;
        }
    for (TActorIterator<AReelEncounterDirector> It(Requester->GetWorld()); It; ++It)
        if (It->IsActive()) { LastError = TEXT("Finish the encounter before loading."); return false; }
    auto* Save = Cast<UReelSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot,0));
    if (!Save || Save->Version > 1 || Save->Version < 0) { LastError = TEXT("Save missing or unsupported."); return false; }
    if (Save->Version == 0) Save->Version = 1; // v0 used the same primitives, without an explicit version.
    if (Save->Map != CurrentMap(Requester->GetWorld()))
    {
        const auto* Mode = Requester->GetWorld()->GetAuthGameMode<AReelFoundationGameMode>();
        if (!Mode || !Mode->IsAllowedMap(Save->Map)) { LastError = TEXT("Save map is unavailable."); return false; }
        const FString Destination = Save->Map;
        Save->Map = CurrentMap(Requester->GetWorld());
        const bool bValid = Validate(Requester->GetWorld(),Save);
        Save->Map = Destination;
        if (!bValid) { LastError = TEXT("Save validation failed."); return false; }
        PendingTravel = Save;
        RestoredWorld.Reset();
        RestoredKeys.Reset();
        Requester->GetWorld()->ServerTravel(Save->Map + TEXT("?listen"));
        LastError = TEXT("Loading map...");
        return true;
    }
    if (!Apply(Requester->GetWorld(),Save)) { LastError = TEXT("Save validation failed; current progress retained."); return false; }
    LastError = TEXT("Loaded.");
    return true;
}
FString UReelSaveSubsystem::DescribeSlots() const
{
    FString Text;
    for (int32 Index = 0; Index < 3; ++Index)
    {
        const FString Slot = FString::Printf(TEXT("REEL_Slot%d"),Index+1);
        const auto* Save = Cast<UReelSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot,0));
        Text += FString::Printf(TEXT("Slot %d  %s\n"),Index+1,Save ? *Save->SavedAt.ToString(TEXT("%Y-%m-%d %H:%M UTC")) : TEXT("Empty"));
    }
    return Text;
}
void UReelSaveSubsystem::RememberPlayer(AReelPlayerState* PS)
{
    // The legacy save format describes one ASC, not the party's three member states.
    if (!PS || PS->IsA<AReelPartyPlayerState>() || !PS->HasAuthority() || !PS->GetReelASC() ||
        !PS->GetAttributes() || !PS->GetReelASC()->GetAvatarActor()) return;
    auto Saved = CapturePlayer(PS);
    if (Saved.Health <= 0.f) Saved.Health = PS->GetAttributes()->GetMaxHealth();
    ReconnectPlayers.RemoveAll([&Saved](const auto& P) { return P.PlayerKey == Saved.PlayerKey; });
    RestoredKeys.Remove(Saved.PlayerKey);
    // A completed travel snapshot must not override a newer disconnect snapshot.
    if (PendingTravel && PendingTravel->Map == CurrentMap(PS->GetWorld()))
        if (auto* Pending = PendingTravel->Players.FindByPredicate([&Saved](const auto& P) { return P.PlayerKey == Saved.PlayerKey; }))
            *Pending = Saved;
    ReconnectPlayers.Add(Saved);
}
void UReelSaveSubsystem::RestoreRemembered(AReelPlayerState* PS)
{
    if (!PS || PS->IsA<AReelPartyPlayerState>() || !PS->HasAuthority()) return;
    if (RestoredWorld.Get() != PS->GetWorld()) { RestoredWorld = PS->GetWorld(); RestoredKeys.Reset(); }
    const FString Key = PlayerKey(PS);
    if (RestoredKeys.Contains(Key)) return;
    if (PendingTravel && PendingTravel->Map == CurrentMap(PS->GetWorld()))
        if (const auto* Saved = FindPlayer(PendingTravel,PS))
            if (RestorePlayer(PS,*Saved)) { RestoredKeys.Add(Key); return; }
    if (const auto* Saved = ReconnectPlayers.FindByPredicate([&Key](const auto& P) { return P.PlayerKey == Key; }))
        if (RestorePlayer(PS,*Saved)) RestoredKeys.Add(Key);
}
void UReelSaveSubsystem::PrepareTravel(UWorld* World, const FString& Destination)
{
    PendingTravel = Capture(World);
    RestoredKeys.Reset();
    RestoredWorld.Reset();
    if (!PendingTravel || Destination.IsEmpty() || Destination == CurrentMap(World)) return;
    PendingTravel->Map = Destination;
    PendingTravel->Actors.Reset();
    PendingTravel->EncounterWave = 0;
    if (const auto* Map = MapHistory.FindByPredicate([&Destination](const auto& M) { return M.Map == Destination; }))
    {
        PendingTravel->Actors = Map->Actors;
        PendingTravel->EncounterWave = Map->EncounterWave;
    }
    for (auto& Player : PendingTravel->Players)
    {
        Player.bUseSpawnPoint = true;
        Player.bHasCheckpoint = false;
        Player.CheckpointId = NAME_None;
    }
}
void UReelSaveSubsystem::WorldReady(UWorld* World)
{
    if (PendingTravel && PendingTravel->Map == CurrentMap(World)) Apply(World,PendingTravel);
}
