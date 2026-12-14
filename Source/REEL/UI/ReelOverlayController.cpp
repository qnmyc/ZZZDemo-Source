#include "UI/ReelOverlayController.h"
#include "Player/ReelPlayerState.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "Equipment/ReelEquipmentComponent.h"
#include "Equipment/ReelEquipmentInstance.h"
#include "Inventory/ReelInventoryItem.h"
#include "Data/ReelWeaponDefinition.h"
#include "AI/ReelEncounterDirector.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Combat/ReelCombatComponent.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "UI/ReelAbilityInfo.h"
#include "Abilities/GameplayAbility.h"
#include "Progression/ReelProgressionComponent.h"
#include "Player/ReelGASPlayerController.h"

namespace
{
TArray<FGameplayAttribute> OverlayAttributes()
{
    return {UReelAttributeSet::GetCurrentHealthAttribute(), UReelAttributeSet::GetMaxHealthAttribute(),
        UReelAttributeSet::GetCurrentRageAttribute(), UReelAttributeSet::GetMaxRageAttribute(),
        UReelAttributeSet::GetAttackPowerAttribute(), UReelAttributeSet::GetDefensePowerAttribute()};
}
float Remaining(UAbilitySystemComponent* ASC, FGameplayTag Tag)
{
    float Result = 0.f;
    for (float Time : ASC->GetActiveEffectsTimeRemaining(FGameplayEffectQuery::MakeQuery_MatchAnyOwningTags(FGameplayTagContainer(Tag))))
        Result = FMath::Max(Result, Time);
    return Result;
}
}
bool UReelOverlayController::Initialize(APlayerController* Player)
{
    if (!Player || !Player->GetPlayerState<AReelPlayerState>()) return false;
    if (PlayerController.Get() == Player && PlayerState.Get() == Player->GetPlayerState<AReelPlayerState>()) return true;
    Shutdown();
    PlayerController = Player;
    PlayerState = Player->GetPlayerState<AReelPlayerState>();
    ASC = PlayerState->GetAbilitySystemComponent();
    AbilitiesHandle = PlayerState->GetReelASC()->OnAbilityListChanged.AddUObject(this, &ThisClass::RefreshAbilities);
    for (FGameplayAttribute Attribute : OverlayAttributes())
        AttributeHandles.Add(ASC->GetGameplayAttributeValueChangeDelegate(Attribute).AddUObject(this, &ThisClass::AttributeChanged));
    TagHandle = ASC->RegisterGenericGameplayTagEvent().AddUObject(this, &ThisClass::TagChanged);
    IdentityHandle = PlayerState->OnCharacterChanged.AddUObject(this, &ThisClass::RefreshIdentity);
    ProgressHandle = PlayerState->GetProgression()->OnProgressChanged.AddUObject(this,&ThisClass::RefreshProgress);
    if (auto* PC = Cast<AReelGASPlayerController>(Player)) NoticeHandle = PC->OnNotice.AddUObject(this,&ThisClass::RefreshNotice);
    Player->OnPossessedPawnChanged.AddUniqueDynamic(this, &ThisClass::PawnChanged);
    SpawnHandle = Player->GetWorld()->AddOnActorSpawnedHandler(FOnActorSpawned::FDelegate::CreateUObject(this, &ThisClass::ActorSpawned));
    for (TActorIterator<AReelEncounterDirector> It(Player->GetWorld()); It; ++It) { BindEncounter(*It); break; }
    PawnChanged(nullptr, Player->GetPawn());
    BroadcastInitialValues();
    return true;
}
void UReelOverlayController::Shutdown()
{
    if (auto* Source = ASC.Get())
    {
        const auto Attributes = OverlayAttributes();
        for (int32 Index = 0; Index < AttributeHandles.Num(); ++Index)
            Source->GetGameplayAttributeValueChangeDelegate(Attributes[Index]).Remove(AttributeHandles[Index]);
        Source->RegisterGenericGameplayTagEvent().Remove(TagHandle);
    }
    if (auto* PS = PlayerState.Get())
    {
        PS->OnCharacterChanged.Remove(IdentityHandle);
        PS->GetReelASC()->OnAbilityListChanged.Remove(AbilitiesHandle);
        PS->GetProgression()->OnProgressChanged.Remove(ProgressHandle);
    }
    if (auto* Component = Equipment.Get()) Component->OnEquipmentChanged.Remove(EquipmentHandle);
    if (auto* InventoryItem = Item.Get()) InventoryItem->GetStatsChanged().Remove(AmmoHandle);
    if (auto* Director = Encounter.Get()) Director->OnEncounterChanged.Remove(EncounterHandle);
    if (Combat.IsValid()) Combat->OnFeedbackChanged.Remove(FeedbackHandle);
    if (auto* Player = PlayerController.Get())
    {
        Player->OnPossessedPawnChanged.RemoveDynamic(this, &ThisClass::PawnChanged);
        if (auto* PC = Cast<AReelGASPlayerController>(Player)) PC->OnNotice.Remove(NoticeHandle);
        if (UWorld* World = Player->GetWorld())
        {
            World->GetTimerManager().ClearTimer(CooldownTimer);
            World->GetTimerManager().ClearTimer(FeedbackTimer);
            World->GetTimerManager().ClearTimer(NoticeTimer);
            World->RemoveOnActorSpawnedHandler(SpawnHandle);
        }
    }
    AttributeHandles.Reset();
    PlayerController.Reset(); PlayerState.Reset(); ASC.Reset(); Equipment.Reset(); Item.Reset(); Encounter.Reset();
    Data = FReelOverlayData();
    Combat.Reset();
}
void UReelOverlayController::BroadcastInitialValues()
{
    AttributeChanged(FOnAttributeChangeData());
    RefreshIdentity();
    RefreshEquipment();
    RefreshEncounter();
    RefreshAbilities();
    RefreshProgress();
    TagChanged(FGameplayTag(), 0);
}
void UReelOverlayController::AttributeChanged(const FOnAttributeChangeData& Change)
{
    if (!ASC.IsValid()) return;
    Data.Health = ASC->GetNumericAttribute(UReelAttributeSet::GetCurrentHealthAttribute());
    Data.MaxHealth = ASC->GetNumericAttribute(UReelAttributeSet::GetMaxHealthAttribute());
    Data.Rage = ASC->GetNumericAttribute(UReelAttributeSet::GetCurrentRageAttribute());
    Data.MaxRage = ASC->GetNumericAttribute(UReelAttributeSet::GetMaxRageAttribute());
    Data.Attack = ASC->GetNumericAttribute(UReelAttributeSet::GetAttackPowerAttribute());
    Data.Defense = ASC->GetNumericAttribute(UReelAttributeSet::GetDefensePowerAttribute());
    OnDataChanged.Broadcast(Data);
}
void UReelOverlayController::RefreshIdentity()
{
    if (PlayerState.IsValid()) Data.Character = PlayerState->GetSelectedCharacterId().ToString();
    OnDataChanged.Broadcast(Data);
}
void UReelOverlayController::RefreshProgress()
{
    if (!PlayerState.IsValid()) return;
    const auto* Progress = PlayerState->GetProgression();
    const auto& State = Progress->GetState();
    const auto* Rules = Progress->GetData();
    Data.Level = State.Level;
    Data.XP = State.XP;
    Data.NextXP = Rules->Levels.IsValidIndex(State.Level) ? Rules->Levels[State.Level].XP : State.XP;
    Data.PreviousXP = Rules->Levels.IsValidIndex(State.Level-1) ? Rules->Levels[State.Level-1].XP : 0;
    Data.AttributePoints = State.AttributePoints;
    Data.SkillPoints = State.SkillPoints;
    Data.Mastery.Reset();
    for (const auto& Mastery : State.Masteries) Data.Mastery += FString::Printf(TEXT("%s: %d hits  "),*Mastery.WeaponId.ToString(),Mastery.Hits);
    Data.Skills.Reset();
    for (const auto& Rule : Rules->Skills)
    {
        auto& View = Data.Skills.AddDefaulted_GetRef();
        View.Tag = Rule.Tag;
        View.Name = Rule.Name.ToString();
        View.Rank = Progress->GetSkillRank(Rule.Tag);
        View.MaxRank = Rule.MaxRank;
        View.RequiredLevel = Rule.RequiredLevel;
    }
    OnDataChanged.Broadcast(Data);
}
void UReelOverlayController::RefreshNotice()
{
    if (auto* PC = Cast<AReelGASPlayerController>(PlayerController.Get()))
    {
        Data.Notice = PC->LastNotice;
        Data.SaveSlots = PC->SaveSlots;
        Data.bHost = PC->HasAuthority();
        PC->GetWorld()->GetTimerManager().SetTimer(NoticeTimer,this,&ThisClass::ClearNotice,4.f,false);
        OnDataChanged.Broadcast(Data);
    }
}
void UReelOverlayController::ClearNotice() { Data.Notice.Reset(); OnDataChanged.Broadcast(Data); }
void UReelOverlayController::PawnChanged(APawn* OldPawn, APawn* NewPawn)
{
    if (Equipment.IsValid()) Equipment->OnEquipmentChanged.Remove(EquipmentHandle);
    Equipment = NewPawn ? NewPawn->FindComponentByClass<UReelEquipmentComponent>() : nullptr;
    if (Equipment.IsValid()) EquipmentHandle = Equipment->OnEquipmentChanged.AddUObject(this, &ThisClass::RefreshEquipment);
    if (Combat.IsValid()) Combat->OnFeedbackChanged.Remove(FeedbackHandle);
    Combat = NewPawn ? NewPawn->FindComponentByClass<UReelCombatComponent>() : nullptr;
    if (Combat.IsValid()) FeedbackHandle = Combat->OnFeedbackChanged.AddUObject(this, &ThisClass::RefreshFeedback);
    if (PlayerController.IsValid()) PlayerController->GetWorld()->GetTimerManager().ClearTimer(FeedbackTimer);
    Data.Feedback.Reset();
    RefreshEquipment();
}
void UReelOverlayController::RefreshFeedback()
{
    if (!Combat.IsValid() || !PlayerController.IsValid()) return;
    const auto Outcome = Combat->GetLastOutcome();
    Data.Feedback = Outcome == EReelCombatOutcome::Parried ? TEXT("PERFECT BLOCK") :
        Outcome == EReelCombatOutcome::Blocked ? TEXT("BLOCK") : Outcome == EReelCombatOutcome::Evaded ? TEXT("EVADE") : TEXT("");
    OnDataChanged.Broadcast(Data);
    PlayerController->GetWorld()->GetTimerManager().SetTimer(FeedbackTimer, this, &ThisClass::ClearFeedback, .75f, false);
}
void UReelOverlayController::ClearFeedback()
{
    Data.Feedback.Reset();
    OnDataChanged.Broadcast(Data);
}
void UReelOverlayController::RefreshEquipment()
{
    auto* Instance = Equipment.IsValid() ? Equipment->GetCurrentInstance() : nullptr;
    auto* Definition = Instance ? Instance->GetDefinition() : nullptr;
    Data.Weapon = Definition ? Definition->DisplayName.ToString() : TEXT("Unarmed");
    Data.bRanged = Definition && Definition->bRanged;
    auto* NewItem = Instance ? Instance->GetInstigator() : nullptr;
    if (Item.Get() != NewItem)
    {
        if (Item.IsValid()) Item->GetStatsChanged().Remove(AmmoHandle);
        Item = NewItem;
        if (Item.IsValid()) AmmoHandle = Item->GetStatsChanged().AddUObject(this, &ThisClass::RefreshAmmo);
    }
    RefreshAmmo();
    RefreshAbilities();
}
void UReelOverlayController::RefreshAbilities()
{
    if (!ASC.IsValid() || !AbilityInfo) return;
    Data.Abilities.Reset();
    for (const auto& Info : AbilityInfo->Entries)
        for (const FGameplayAbilitySpec& Spec : ASC->GetActivatableAbilities())
            if (Spec.Ability && Spec.Ability->GetAssetTags().HasTagExact(Info.AbilityTag))
            {
                // Equipment replication and ability removal can arrive on different
                // frames. Do not present a spec from an instance already unequipped.
                const auto* SourceEquipment = Cast<UReelEquipmentInstance>(Spec.SourceObject.Get());
                if (SourceEquipment && (!Equipment.IsValid() || Equipment->GetCurrentInstance() != SourceEquipment)) continue;
                Data.Abilities += FString::Printf(TEXT("%s   |   Lv.%d   |   %s\n"), *Info.DisplayName.ToString(), Spec.Level, *Info.InputHint.ToString());
                break;
            }
    OnDataChanged.Broadcast(Data);
}
void UReelOverlayController::RefreshAmmo()
{
    Data.Magazine = Item.IsValid() ? Item->GetStatTagStackCount(ReelTags::Weapon_Ammo_Magazine) : 0;
    Data.Reserve = Item.IsValid() ? Item->GetStatTagStackCount(ReelTags::Weapon_Ammo_Reserve) : 0;
    OnDataChanged.Broadcast(Data);
}
void UReelOverlayController::ActorSpawned(AActor* Actor)
{
    if (!Encounter.IsValid()) if (auto* Director = Cast<AReelEncounterDirector>(Actor)) BindEncounter(Director);
}
void UReelOverlayController::BindEncounter(AReelEncounterDirector* Director)
{
    Encounter = Director;
    EncounterHandle = Director->OnEncounterChanged.AddUObject(this, &ThisClass::RefreshEncounter);
    RefreshEncounter();
}
void UReelOverlayController::RefreshEncounter()
{
    Data.Wave = Encounter.IsValid() ? Encounter->GetWave() : 0;
    Data.Enemies = Encounter.IsValid() ? Encounter->GetAliveCount() : 0;
    OnDataChanged.Broadcast(Data);
}
void UReelOverlayController::TagChanged(FGameplayTag Tag, int32 Count)
{
    if (!ASC.IsValid() || !PlayerController.IsValid()) return;
    Data.State.Reset();
    const TPair<FGameplayTag, const TCHAR*> States[] = {
        {ReelTags::State_Dead,TEXT("DEFEATED - RESPAWNING")}, {ReelTags::State_Stunned,TEXT("STUNNED")},
        {ReelTags::Window_Parry,TEXT("PARRY")}, {ReelTags::State_Blocking,TEXT("BLOCKING")},
        {ReelTags::State_Dodging,TEXT("DODGING")}, {ReelTags::State_Raging,TEXT("RAGE / SUPER ARMOR")},
        {ReelTags::State_Reloading,TEXT("RELOADING")}, {ReelTags::State_Aiming,TEXT("AIMING")}};
    for (const auto& State : States)
        if (ASC->HasMatchingGameplayTag(State.Key)) { if (!Data.State.IsEmpty()) Data.State += TEXT("  |  "); Data.State += State.Value; }
    RefreshCooldowns();
    auto& Timers = PlayerController->GetWorld()->GetTimerManager();
    if (Data.DodgeCooldown > 0.f || Data.WeaponCooldown > 0.f || Data.RageCooldown > 0.f)
    {
        if (!Timers.IsTimerActive(CooldownTimer)) Timers.SetTimer(CooldownTimer, this, &ThisClass::RefreshCooldowns, .1f, true);
    }
}
void UReelOverlayController::RefreshCooldowns()
{
    if (!ASC.IsValid()) return;
    Data.DodgeCooldown = Remaining(ASC.Get(), ReelTags::Cooldown_Dodge);
    Data.WeaponCooldown = Remaining(ASC.Get(), ReelTags::Cooldown_Weapon_Special);
    Data.RageCooldown = Remaining(ASC.Get(), ReelTags::Cooldown_Rage);
    if (Data.DodgeCooldown <= 0.f && Data.WeaponCooldown <= 0.f && Data.RageCooldown <= 0.f && PlayerController.IsValid())
        PlayerController->GetWorld()->GetTimerManager().ClearTimer(CooldownTimer);
    OnDataChanged.Broadcast(Data);
}
void UReelOverlayController::BeginDestroy() { Shutdown(); Super::BeginDestroy(); }
