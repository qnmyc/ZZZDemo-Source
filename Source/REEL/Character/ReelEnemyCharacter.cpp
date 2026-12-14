#include "Character/ReelEnemyCharacter.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelGameplayAbility.h"
#include "AbilitySystem/ReelInitialAttributes.h"
#include "Data/ReelPawnData.h"
#include "Combat/ReelCombatComponent.h"
#include "UI/ReelVitalsViewModel.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "AI/ReelAIController.h"
#include "AI/ReelEnemyAIData.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Net/UnrealNetwork.h"
#include "Progression/ReelProgressionEffects.h"
#include "AbilitySystem/ReelGameplayTags.h"

AReelEnemyCharacter::AReelEnemyCharacter(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
    bReplicates = true;
    AIControllerClass = AReelAIController::StaticClass();
    AutoPossessAI = EAutoPossessAI::PlacedInWorldOrSpawned;
    bUseControllerRotationYaw = false;
    GetCharacterMovement()->bOrientRotationToMovement = false;
    GetCharacterMovement()->bUseControllerDesiredRotation = true;
    GetCharacterMovement()->RotationRate = FRotator(0.f, 720.f, 0.f);
    GetCapsuleComponent()->InitCapsuleSize(42.f, 96.f);
    Combat = CreateDefaultSubobject<UReelCombatComponent>(TEXT("Combat"));
    GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    GetMesh()->bEnableUpdateRateOptimizations = false;
    AbilitySystem = CreateDefaultSubobject<UReelAbilitySystemComponent>(TEXT("AbilitySystem"));
    AbilitySystem->SetIsReplicated(true);
    AbilitySystem->SetReplicationMode(EGameplayEffectReplicationMode::Minimal);
    Attributes = CreateDefaultSubobject<UReelAttributeSet>(TEXT("Attributes"));
}
UAbilitySystemComponent* AReelEnemyCharacter::GetAbilitySystemComponent() const { return AbilitySystem; }
UReelEnemyAIData* AReelEnemyCharacter::GetAIData() const { return PawnData ? PawnData->AIData.Get() : nullptr; }
void AReelEnemyCharacter::SetEncounterLevel(int32 InLevel)
{
    if (!HasAuthority()) return;
    EnemyLevel = FMath::Clamp(InLevel,1,10);
    const auto* Rules = GetAIData();
    if (!Rules) return;
    if (EncounterGrowth.IsValid()) AbilitySystem->RemoveActiveGameplayEffect(EncounterGrowth);
    auto Context = AbilitySystem->MakeEffectContext();
    Context.AddSourceObject(this);
    auto Growth = AbilitySystem->MakeOutgoingSpec(UReelGrowthEffect::StaticClass(), EnemyLevel, Context);
    Growth.Data->SetSetByCallerMagnitude(ReelTags::Data_Progress_Health, (EnemyLevel-1)*Rules->HealthPerLevel);
    Growth.Data->SetSetByCallerMagnitude(ReelTags::Data_Progress_Attack, (EnemyLevel-1)*Rules->AttackPerLevel);
    Growth.Data->SetSetByCallerMagnitude(ReelTags::Data_Progress_Defense, 0.f);
    EncounterGrowth = AbilitySystem->ApplyGameplayEffectSpecToSelf(*Growth.Data.Get());
    auto RestoreSpec = AbilitySystem->MakeOutgoingSpec(UReelRestoreVitalsEffect::StaticClass(), EnemyLevel, Context);
    RestoreSpec.Data->SetSetByCallerMagnitude(ReelTags::Data_Health_Restore, Attributes->GetMaxHealth());
    RestoreSpec.Data->SetSetByCallerMagnitude(ReelTags::Data_Rage_Restore, Attributes->GetCurrentRage());
    AbilitySystem->ApplyGameplayEffectSpecToSelf(*RestoreSpec.Data.Get());
}
void AReelEnemyCharacter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass,EnemyLevel);
}
void AReelEnemyCharacter::BeginPlay()
{
    Super::BeginPlay();
    AbilitySystem->InitAbilityActorInfo(this, this);
    Combat->Initialize(AbilitySystem, PawnData ? PawnData->CombatData : nullptr);
    Vitals = NewObject<UReelVitalsViewModel>(this);
    Vitals->Initialize(AbilitySystem);
    if (!HasAuthority()) return;
    TSubclassOf<UGameplayEffect> Initial = PawnData && PawnData->InitialAttributes ?
        PawnData->InitialAttributes.Get() : UReelInitialAttributes::StaticClass();
    const auto Spec = AbilitySystem->MakeOutgoingSpec(Initial, 1.f, AbilitySystem->MakeEffectContext());
    if (Spec.IsValid()) AbilitySystem->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
    if (PawnData && !bPassiveTraining)
        for (const UReelAbilitySet* Set : PawnData->AbilitySets)
            if (Set) Set->GiveToAbilitySystem(AbilitySystem, nullptr, this);
}
