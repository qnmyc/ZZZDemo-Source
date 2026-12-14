#include "Player/ReelGASCharacter.h"
#include "Player/ReelPlayerState.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "Data/ReelPawnData.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/PlayerController.h"
#include "Engine/LocalPlayer.h"
#include "Combat/ReelCombatComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Equipment/ReelEquipmentComponent.h"
#include "Combat/ReelTargetingComponent.h"
#include "MotionWarpingComponent.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Player/ReelPawnExtensionComponent.h"

AReelGASCharacter::AReelGASCharacter(const FObjectInitializer& ObjectInitializer)
    : Super(ObjectInitializer)
{
    bReplicates = true;
    PawnExtension = CreateDefaultSubobject<UReelPawnExtensionComponent>(TEXT("PawnExtension"));
    bReplicateUsingRegisteredSubObjectList = true;
    Combat = CreateDefaultSubobject<UReelCombatComponent>(TEXT("Combat"));
    Equipment = CreateDefaultSubobject<UReelEquipmentComponent>(TEXT("Equipment"));
    Targeting = CreateDefaultSubobject<UReelTargetingComponent>(TEXT("Targeting"));
    MotionWarping = CreateDefaultSubobject<UMotionWarpingComponent>(TEXT("MotionWarping"));
    MotionWarping->bSearchForWindowsInAnimsWithinMontages = true;
    GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    GetMesh()->bEnableUpdateRateOptimizations = false;
}
UAbilitySystemComponent* AReelGASCharacter::GetAbilitySystemComponent() const
{
    const auto* PS = GetPlayerState<AReelPlayerState>();
    return PS ? PS->GetAbilitySystemComponent() : nullptr;
}
void AReelGASCharacter::PossessedBy(AController* NewController)
{
    Super::PossessedBy(NewController);
    InitializeAbilitySystem();
}
void AReelGASCharacter::OnRep_PlayerState()
{
    Super::OnRep_PlayerState();
    InitializeAbilitySystem();
}
void AReelGASCharacter::InitializeAbilitySystem()
{
    if (GetGameInstance()) PawnExtension->CheckDefaultInitialization();
    else BindAbilitySystem(); // Isolated native automation worlds have no GI component manager.
}
void AReelGASCharacter::BindAbilitySystem()
{
    if (auto* PS = GetPlayerState<AReelPlayerState>())
    {
        if (BoundASC.Get() != PS->GetReelASC()) DetachAbilitySystem();
        PawnExtension->InitializeAbilitySystem(PS->GetReelASC());
        PS->InitializeForPawn(this, PawnData);
        BoundASC = PS->GetReelASC();
        Combat->Initialize(BoundASC.Get(), PawnData ? PawnData->CombatData : nullptr);
        if (PawnData) Equipment->Initialize(BoundASC.Get(), PawnData->Weapons);
    }
    else DetachAbilitySystem();
}
void AReelGASCharacter::PawnClientRestart()
{
    Super::PawnClientRestart();
    InitializeAbilitySystem();
    RefreshAbilityInput();
}
void AReelGASCharacter::DetachAbilitySystem()
{
    Equipment->Uninitialize();
    Combat->Uninitialize();
    PawnExtension->UninitializeAbilitySystem();
    BoundASC.Reset();
}
void AReelGASCharacter::DoMove(float Right, float Forward)
{
    const auto* ASC = GetAbilitySystemComponent();
    if (ASC && (ASC->HasMatchingGameplayTag(ReelTags::State_Dead) || ASC->HasMatchingGameplayTag(ReelTags::State_Stunned))) return;
    Super::DoMove(Right, Forward);
}
bool AReelGASCharacter::CanJumpInternal_Implementation() const
{
    const auto* ASC = GetAbilitySystemComponent();
    if (ASC && (ASC->HasMatchingGameplayTag(ReelTags::State_Dead) || ASC->HasMatchingGameplayTag(ReelTags::State_Stunned) || ASC->HasMatchingGameplayTag(ReelTags::State_Dodging))) return false;
    return Super::CanJumpInternal_Implementation();
}
void AReelGASCharacter::UnPossessed()
{
    if (!RetainAbilitySystemOnUnpossess()) DetachAbilitySystem();
    RemoveAbilityMapping();
    Super::UnPossessed();
}
bool AReelGASCharacter::HasAbilitySystemContext() const
{
    if (!PawnData || !GetPlayerState<AReelPlayerState>()) return false;
    return !(HasAuthority() || IsLocallyControlled()) || GetController() != nullptr;
}
void AReelGASCharacter::EndPlay(const EEndPlayReason::Type Reason)
{
    DetachAbilitySystem();
    RemoveAbilityMapping();
    Super::EndPlay(Reason);
}
void AReelGASCharacter::RemoveAbilityMapping()
{
    if (auto* Enhanced=Cast<UEnhancedInputComponent>(AbilityInputComponent.Get()))
        for (uint32 Handle:AbilityInputHandles) Enhanced->RemoveBindingByHandle(Handle);
    AbilityInputHandles.Reset();
    AbilityInputComponent.Reset();
    AbilityInputData.Reset();
    if (AddedMapping && MappingSubsystem.IsValid())
    {
        // A retiring avatar can EndPlay after its replacement has installed the
        // same context. Enhanced Input contexts are not reference-counted.
        const auto* LocalPlayer = MappingSubsystem->GetLocalPlayer();
        const auto* PC = LocalPlayer ? LocalPlayer->GetPlayerController(GetWorld()) : nullptr;
        const auto* Replacement = PC ? Cast<AReelGASCharacter>(PC->GetPawn()) : nullptr;
        if (!Replacement || Replacement == this || Replacement->AddedMapping != AddedMapping ||
            Replacement->MappingSubsystem != MappingSubsystem)
            MappingSubsystem->RemoveMappingContext(AddedMapping);
    }
    AddedMapping = nullptr;
    MappingSubsystem.Reset();
}
void AReelGASCharacter::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    RefreshAbilityInput();
}
void AReelGASCharacter::RefreshAbilityInput()
{
    if (!IsLocallyControlled() || !PawnData || !InputComponent) return;
    if (AbilityInputComponent==InputComponent && AbilityInputData==PawnData) return;
    RemoveAbilityMapping();
    AbilityInputComponent=InputComponent;
    AbilityInputData=PawnData;
    if (auto* Enhanced = Cast<UEnhancedInputComponent>(InputComponent))
        for (const FReelInputEntry& Entry : PawnData->Inputs)
            if (Entry.Action && Entry.InputTag.IsValid())
            {
                AbilityInputHandles.Add(Enhanced->BindAction(Entry.Action, ETriggerEvent::Started, this, &ThisClass::InputPressed, Entry.InputTag).GetHandle());
                AbilityInputHandles.Add(Enhanced->BindAction(Entry.Action, ETriggerEvent::Completed, this, &ThisClass::InputReleased, Entry.InputTag).GetHandle());
                AbilityInputHandles.Add(Enhanced->BindAction(Entry.Action, ETriggerEvent::Canceled, this, &ThisClass::InputReleased, Entry.InputTag).GetHandle());
            }
    if (PawnData->AbilityMapping)
        if (const auto* PC = Cast<APlayerController>(GetController()))
            if (auto* LP = PC->GetLocalPlayer())
                if (auto* Subsystem = LP->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
                {
                    AddedMapping = PawnData->AbilityMapping;
                    MappingSubsystem = Subsystem;
                    Subsystem->AddMappingContext(AddedMapping, 1);
                }
}
void AReelGASCharacter::InputPressed(FGameplayTag Tag)
{
    if (auto* ASC = Cast<UReelAbilitySystemComponent>(GetAbilitySystemComponent())) ASC->InputTagPressed(Tag);
}
void AReelGASCharacter::InputReleased(FGameplayTag Tag)
{
    if (auto* ASC = Cast<UReelAbilitySystemComponent>(GetAbilitySystemComponent())) ASC->InputTagReleased(Tag);
}
