#include "Player/ReelPlayerState.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelInitialAttributes.h"
#include "AbilitySystem/ReelGameplayAbility.h"
#include "Data/ReelPawnData.h"
#include "Net/UnrealNetwork.h"
#include "AbilitySystem/ReelDamageExecution.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Inventory/ReelInventoryComponent.h"
#include "Progression/ReelProgressionComponent.h"
#include "Save/ReelSaveSubsystem.h"

AReelPlayerState::AReelPlayerState(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
    bReplicateUsingRegisteredSubObjectList = true;
    Progression = CreateDefaultSubobject<UReelProgressionComponent>(TEXT("Progression"));
    Inventory = CreateDefaultSubobject<UReelInventoryComponent>(TEXT("Inventory"));
    // The party subclass replaces these with persistent per-member containers.
    AbilitySystem = CreateOptionalDefaultSubobject<UReelAbilitySystemComponent>(TEXT("AbilitySystem"));
    if (AbilitySystem)
    {
        AbilitySystem->SetIsReplicated(true);
        AbilitySystem->SetReplicationMode(EGameplayEffectReplicationMode::Mixed);
    }
    Attributes = CreateOptionalDefaultSubobject<UReelAttributeSet>(TEXT("Attributes"));
    SetNetUpdateFrequency(60.f);
}
UAbilitySystemComponent* AReelPlayerState::GetAbilitySystemComponent() const { return AbilitySystem; }
void AReelPlayerState::RestoreHealthForRespawn()
{
    if (!HasAuthority()) return;
    AbilitySystem->SetLooseGameplayTagCount(ReelTags::State_Dead, 0, EGameplayTagReplicationState::TagOnly);
    auto Spec = AbilitySystem->MakeOutgoingSpec(UReelRespawnEffect::StaticClass(), 1.f, AbilitySystem->MakeEffectContext());
    if (Spec.IsValid())
    {
        Spec.Data->SetSetByCallerMagnitude(ReelTags::Data_Health_Restore, Attributes->GetMaxHealth());
        AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
    }
}
void AReelPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AReelPlayerState, SelectedCharacterIndex);
    DOREPLIFETIME(AReelPlayerState, SelectedCharacterId);
    DOREPLIFETIME(AReelPlayerState, EquippedWeaponIndex);
    DOREPLIFETIME(ThisClass,CheckpointId);
    DOREPLIFETIME(ThisClass,CheckpointTransform);
    DOREPLIFETIME(ThisClass,bHasCheckpoint);
}
void AReelPlayerState::SetSelectedCharacter(int32 Index, FName CharacterId)
{
    if (!HasAuthority()) return;
    SelectedCharacterIndex = Index;
    SelectedCharacterId = CharacterId;
    OnRep_CharacterId();
    ForceNetUpdate();
}
void AReelPlayerState::InitializeForPawn(APawn* Pawn, const UReelPawnData* Data)
{
    check(Pawn);
    AbilitySystem->InitAbilityActorInfo(this, Pawn);
    if (HasAuthority() && Data) Inventory->EnsureWeapons(Data->Weapons);
    if (!HasAuthority() || bInitialized) return;
    TSubclassOf<UGameplayEffect> Initial = Data && Data->InitialAttributes ?
        Data->InitialAttributes.Get() : UReelInitialAttributes::StaticClass();
    FGameplayEffectContextHandle Context = AbilitySystem->MakeEffectContext();
    Context.AddSourceObject(this);
    const FGameplayEffectSpecHandle Spec = AbilitySystem->MakeOutgoingSpec(Initial, 1.f, Context);
    if (Spec.IsValid()) AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
    InitializedPawnData = Data;
    Progression->Initialize(Data ? Data->ProgressionData.Get() : nullptr);
    if (Data)
        for (const UReelAbilitySet* Set : Data->AbilitySets)
            if (Set) Set->GiveToAbilitySystem(AbilitySystem, nullptr, this);
    bInitialized = true;
    Progression->SyncAbilityRanks();
}
void AReelPlayerState::OnRep_CharacterId() { OnCharacterChanged.Broadcast(); }
void AReelPlayerState::SetCheckpoint(FName Id, const FTransform& Transform)
{
    if (!HasAuthority()) return;
    CheckpointId = Id;
    CheckpointTransform = Transform;
    bHasCheckpoint = !Id.IsNone();
    OnCheckpointChanged.Broadcast();
    ForceNetUpdate();
}
void AReelPlayerState::CopyProperties(APlayerState* NewState)
{
    Super::CopyProperties(NewState);
    if (GetGameInstance()) GetGameInstance()->GetSubsystem<UReelSaveSubsystem>()->RememberPlayer(this);
}
