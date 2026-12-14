#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Character/ReelEnemyCharacter.h"
#include "Player/ReelGASCharacter.h"
#include "Player/ReelPlayerState.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelDamageExecution.h"
#include "AbilitySystem/ReelCombatEffects.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Combat/ReelCombatComponent.h"
#include "Equipment/ReelEquipmentComponent.h"
#include "Equipment/ReelEquipmentInstance.h"
#include "Data/ReelWeaponDefinition.h"
#include "Components/SkeletalMeshComponent.h"
#include "Inventory/ReelInventoryComponent.h"
#include "Inventory/ReelInventoryItem.h"
#include "Data/ReelPawnData.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
namespace
{
struct FStage67World
{
    UWorld* World;
    FStage67World()
    {
        auto Init=UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
        World=UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,true,ERHIFeatureLevel::Num,&Init);
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
        World->InitializeActorsForPlay(FURL());
    }
    ~FStage67World() { GEngine->DestroyWorldContext(World); World->DestroyWorld(false); }
    AReelEnemyCharacter* Enemy(FVector Location)
    {
        auto* E=World->SpawnActor<AReelEnemyCharacter>(Location,FRotator::ZeroRotator);
        E->DispatchBeginPlay(); return E;
    }
};
void Damage(UAbilitySystemComponent* Source,UAbilitySystemComponent* Target,bool bUnblockable=false)
{
    auto Spec=Source->MakeOutgoingSpec(UReelDamageEffect::StaticClass(),1.f,Source->MakeEffectContext());
    Spec.Data->SetSetByCallerMagnitude(ReelTags::Data_Damage_Base,10.f);
    if(bUnblockable) Spec.Data->AddDynamicAssetTag(ReelTags::Attack_Unblockable);
    Source->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(),Target);
}
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelDefenseTest,"REEL.Stage67.DefenseResolution",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FReelDefenseTest::RunTest(const FString& Parameters)
{
    FStage67World Scope;
    auto* Attacker=Scope.Enemy(FVector(180,0,96)); auto* Defender=Scope.Enemy(FVector(0,0,96));
    auto* S=Attacker->GetAbilitySystemComponent(); auto* T=Defender->GetAbilitySystemComponent();
    auto* C=Defender->FindComponentByClass<UReelCombatComponent>();
    T->ApplyGameplayEffectToSelf(GetDefault<UReelBlockEffect>(),1.f,T->MakeEffectContext());
    Damage(S,T);
    TestEqual(TEXT("Frontal block prevents health loss"),T->GetNumericAttribute(UReelAttributeSet::GetCurrentHealthAttribute()),100.f);
    TestTrue(TEXT("Zero damage still resolves as blocked"),C->GetLastOutcome()==EReelCombatOutcome::Blocked);
    TestEqual(TEXT("Block gains rage"),T->GetNumericAttribute(UReelAttributeSet::GetCurrentRageAttribute()),3.f);
    auto Parry=T->ApplyGameplayEffectToSelf(GetDefault<UReelParryEffect>(),1.f,T->MakeEffectContext());
    Damage(S,T);
    TestTrue(TEXT("Timed window resolves perfect block"),C->GetLastOutcome()==EReelCombatOutcome::Parried);
    TestTrue(TEXT("Parry stuns attacker"),S->HasMatchingGameplayTag(ReelTags::State_Stunned));
    TestEqual(TEXT("Parry rewards rage"),T->GetNumericAttribute(UReelAttributeSet::GetCurrentRageAttribute()),23.f);
    T->RemoveActiveGameplayEffect(Parry);
    Attacker->SetActorLocation(FVector(-180,0,96)); Damage(S,T);
    TestEqual(TEXT("Rear attack bypasses directional block"),T->GetNumericAttribute(UReelAttributeSet::GetCurrentHealthAttribute()),70.f);
    auto Invulnerable=T->ApplyGameplayEffectToSelf(GetDefault<UReelInvulnerableEffect>(),1.f,T->MakeEffectContext()); Damage(S,T);
    TestTrue(TEXT("Invulnerability produces evade feedback"),C->GetLastOutcome()==EReelCombatOutcome::Evaded);
    TestEqual(TEXT("Invulnerable health remains unchanged"),T->GetNumericAttribute(UReelAttributeSet::GetCurrentHealthAttribute()),70.f);
    T->RemoveActiveGameplayEffect(Invulnerable); Attacker->SetActorLocation(FVector(180,0,96)); Damage(S,T,true);
    TestEqual(TEXT("Unblockable attack ignores block"),T->GetNumericAttribute(UReelAttributeSet::GetCurrentHealthAttribute()),40.f);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelEquipmentTest,"REEL.Stage67.EquipmentLifecycle",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FReelEquipmentTest::RunTest(const FString& Parameters)
{
    FStage67World Scope;
    auto* PS=Scope.World->SpawnActor<AReelPlayerState>(); auto* Pawn=Scope.World->SpawnActor<AReelGASCharacter>();
    PS->InitializeForPawn(Pawn,nullptr);
    Pawn->GetMesh()->SetSkeletalMesh(LoadObject<USkeletalMesh>(nullptr,TEXT("/Game/Characters/Mannequins/Meshes/SKM_Quinn_Simple.SKM_Quinn_Simple")));
    TArray<TObjectPtr<UReelWeaponDefinition>> Definitions;
    Definitions.Add(LoadObject<UReelWeaponDefinition>(nullptr,TEXT("/Game/REEL/Equipment/DA_Axe.DA_Axe")));
    Definitions.Add(LoadObject<UReelWeaponDefinition>(nullptr,TEXT("/Game/REEL/Equipment/DA_Spear.DA_Spear")));
    if(!TestNotNull(TEXT("Axe asset"),Definitions[0].Get()) || !TestNotNull(TEXT("Spear asset"),Definitions[1].Get())) return false;
    auto* E=Pawn->FindComponentByClass<UReelEquipmentComponent>(); auto* ASC=PS->GetReelASC(); E->Initialize(ASC,Definitions);
    TestTrue(TEXT("Equip axe"),E->Equip(0));
    TestNotNull(TEXT("Equipment has an independent runtime instance"), E->GetCurrentInstance());
    TestEqual(TEXT("Weapon grants exactly one ability"),ASC->GetActivatableAbilities().Num(),1);
    if (ASC->GetActivatableAbilities().Num() == 1)
        TestTrue(TEXT("Ability source is equipment instance"), ASC->GetActivatableAbilities()[0].SourceObject == E->GetCurrentInstance());
    ASC->ApplyGameplayEffectToSelf(GetDefault<UReelWeaponCooldown>(),1.f,ASC->MakeEffectContext());
    TestTrue(TEXT("Switch spear"),E->Equip(1));
    TestEqual(TEXT("Switch revokes old ability"),ASC->GetActivatableAbilities().Num(),1);
    TestTrue(TEXT("Cooldown survives weapon switch"),ASC->HasMatchingGameplayTag(ReelTags::Cooldown_Weapon_Special));
    TestFalse(TEXT("Reject invalid inventory index"),E->Equip(99));
    TestTrue(TEXT("Invalid request preserves spear"),E->GetDefinition()==Definitions[1]);
    TestTrue(TEXT("Unequip"),E->Equip(-1)); TestEqual(TEXT("Unequip removes weapon ability"),ASC->GetActivatableAbilities().Num(),0);
    E->Uninitialize(); return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelInventoryAmmoTest,"REEL.Rifle.InventoryAmmo",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FReelInventoryAmmoTest::RunTest(const FString& Parameters)
{
    FStage67World Scope;
    auto* PS = Scope.World->SpawnActor<AReelPlayerState>();
    auto* Pawn = Scope.World->SpawnActor<AReelGASCharacter>();
    auto* Data = LoadObject<UReelPawnData>(nullptr, TEXT("/Game/REEL/Data/DA_Quinn.DA_Quinn"));
    auto* Rifle = LoadObject<UReelWeaponDefinition>(nullptr, TEXT("/Game/REEL/Equipment/DA_SCAR.DA_SCAR"));
    if (!TestNotNull(TEXT("Rifle definition"), Rifle) || !TestNotNull(TEXT("Player data"), Data)) return false;
    if (!TestNotNull(TEXT("SCAR mesh loads from persisted REEL package"), Rifle->Mesh.Get())) return false;
    if (!TestNotNull(TEXT("SCAR material loads from persisted dependency"), Rifle->Mesh->GetMaterial(0))) return false;
    TestTrue(TEXT("SCAR material references REEL's copied package"), Rifle->Mesh->GetMaterial(0)->GetPathName().StartsWith(TEXT("/Game/REEL/Imported/Lyra/")));
    PS->InitializeForPawn(Pawn, Data);
    auto* Inventory = PS->GetInventory();
    auto* Item = Inventory->FindItem(Rifle);
    if (!TestNotNull(TEXT("Persistent rifle item"), Item)) return false;
    TestEqual(TEXT("Initial magazine"), Item->GetStatTagStackCount(ReelTags::Weapon_Ammo_Magazine), 30);
    TestTrue(TEXT("Spend authoritative round"), Item->TrySpendRound());
    TestFalse(TEXT("Reject rapid duplicate shot"), Item->TrySpendRound());
    Inventory->EnsureWeapons(Data->Weapons);
    TestTrue(TEXT("Initialization preserves item identity"), Inventory->FindItem(Rifle) == Item);
    TestEqual(TEXT("Initialization does not reset ammo"), Item->GetStatTagStackCount(ReelTags::Weapon_Ammo_Magazine), 29);
    TestEqual(TEXT("Reload transfers missing round"), Item->ReloadMagazine(), 1);
    TestEqual(TEXT("Reload cannot overfill"), Item->ReloadMagazine(), 0);
    Item->RemoveStatTagStack(ReelTags::Weapon_Ammo_Magazine, 1000);
    TestFalse(TEXT("Empty magazine rejects shot"), Item->TrySpendRound());
    TestEqual(TEXT("Ammo does not underflow"), Item->GetStatTagStackCount(ReelTags::Weapon_Ammo_Magazine), 0);
    return true;
}
#endif
