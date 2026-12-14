#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Player/ReelPlayerState.h"
#include "Player/ReelGASCharacter.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "GameplayEffect.h"
#include "AbilitySystem/ReelAbilitySet.h"
#include "AbilitySystem/ReelLightAttackAbility.h"
#include "AbilitySystem/ReelCombatEffects.h"

namespace
{
struct FReelTestWorld
{
    UWorld* World;
    FReelTestWorld()
    {
        const auto Init = UWorld::InitializationValues()
            .AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false)
            .CreateAISystem(false).ShouldSimulatePhysics(false);
        World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true,
            ERHIFeatureLevel::Num, &Init);
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
        World->InitializeActorsForPlay(FURL());
        World->BeginPlay();
    }
    ~FReelTestWorld()
    {
        GEngine->DestroyWorldContext(World);
        World->DestroyWorld(false);
    }
};
void Apply(UAbilitySystemComponent* ASC, FGameplayAttribute Attribute, float Value,
    EGameplayModOp::Type Op = EGameplayModOp::Additive)
{
    UGameplayEffect* Effect = NewObject<UGameplayEffect>(GetTransientPackage());
    Effect->DurationPolicy = EGameplayEffectDurationType::Instant;
    auto& Modifier = Effect->Modifiers.AddDefaulted_GetRef();
    Modifier.Attribute = Attribute;
    Modifier.ModifierOp = Op;
    Modifier.ModifierMagnitude = FScalableFloat(Value);
    ASC->ApplyGameplayEffectToSelf(Effect, 1.f, ASC->MakeEffectContext());
}
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelAttributesTest, "REEL.Foundation.Attributes",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelAttributesTest::RunTest(const FString& Parameters)
{
    FReelTestWorld Scope;
    auto* PS = Scope.World->SpawnActor<AReelPlayerState>();
    auto* Pawn = Scope.World->SpawnActor<AReelGASCharacter>();
    int32 DeathEvents = 0;
    const auto DeathHandle = PS->GetReelASC()->GenericGameplayEventCallbacks.FindOrAdd(ReelTags::Event_Death)
        .AddLambda([&DeathEvents](const FGameplayEventData*) { ++DeathEvents; });
    PS->InitializeForPawn(Pawn, nullptr);
    auto* ASC = PS->GetReelASC();
    const auto* Attributes = PS->GetAttributes();
    TestEqual(TEXT("Initial health"), Attributes->GetCurrentHealth(), 100.f);
    TestEqual(TEXT("Initialization must not send death event"), DeathEvents, 0);
    int32 Notifications = 0;
    const auto Handle = ASC->GetGameplayAttributeValueChangeDelegate(UReelAttributeSet::GetCurrentHealthAttribute())
        .AddLambda([&Notifications](const FOnAttributeChangeData&) { ++Notifications; });
    Apply(ASC, UReelAttributeSet::GetDamageTakenAttribute(), 30.f);
    TestEqual(TEXT("Meta damage reduces health"), Attributes->GetCurrentHealth(), 70.f);
    TestEqual(TEXT("Damage meta is consumed"), Attributes->GetDamageTaken(), 0.f);
    TestTrue(TEXT("UI receives attribute change"), Notifications > 0);
    Apply(ASC, UReelAttributeSet::GetHealingReceivedAttribute(), 200.f);
    TestEqual(TEXT("Healing clamps to maximum"), Attributes->GetCurrentHealth(), 100.f);
    Apply(ASC, UReelAttributeSet::GetRageGainAttribute(), 150.f);
    TestEqual(TEXT("Rage clamps"), Attributes->GetCurrentRage(), 100.f);
    TestEqual(TEXT("Rage meta is consumed"), Attributes->GetRageGain(), 0.f);
    Apply(ASC, UReelAttributeSet::GetMaxHealthAttribute(), 40.f, EGameplayModOp::Override);
    TestEqual(TEXT("Shrinking max health clamps current"), Attributes->GetCurrentHealth(), 40.f);
    Apply(ASC, UReelAttributeSet::GetDamageTakenAttribute(), -20.f);
    TestEqual(TEXT("Negative damage does not heal"), Attributes->GetCurrentHealth(), 40.f);
    Apply(ASC, UReelAttributeSet::GetDamageTakenAttribute(), 1000.f);
    TestEqual(TEXT("Lethal damage clamps at zero"), Attributes->GetCurrentHealth(), 0.f);
    TestEqual(TEXT("Lethal damage emits one death event"), DeathEvents, 1);
    Apply(ASC, UReelAttributeSet::GetDamageTakenAttribute(), 1000.f);
    TestEqual(TEXT("Further damage does not repeat death event"), DeathEvents, 1);
    ASC->GenericGameplayEventCallbacks.FindChecked(ReelTags::Event_Death).Remove(DeathHandle);
    ASC->GetGameplayAttributeValueChangeDelegate(UReelAttributeSet::GetCurrentHealthAttribute()).Remove(Handle);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelPawnBindingTest, "REEL.Foundation.PawnRebinding",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelPawnBindingTest::RunTest(const FString& Parameters)
{
    FReelTestWorld Scope;
    auto* PS = Scope.World->SpawnActor<AReelPlayerState>();
    auto* First = Scope.World->SpawnActor<AReelGASCharacter>();
    auto* Second = Scope.World->SpawnActor<AReelGASCharacter>();
    PS->InitializeForPawn(First, nullptr);
    auto* ASC = PS->GetReelASC();
    Apply(ASC, UReelAttributeSet::GetDamageTakenAttribute(), 35.f);
    PS->InitializeForPawn(Second, nullptr);
    TestTrue(TEXT("Owner remains PlayerState"), ASC->GetOwnerActor() == PS);
    TestTrue(TEXT("Avatar changes to new Pawn"), ASC->GetAvatarActor() == Second);
    TestEqual(TEXT("Rebinding does not reset health"), PS->GetAttributes()->GetCurrentHealth(), 65.f);
    First->Destroy();
    TestTrue(TEXT("Old pawn destruction does not detach new avatar"), ASC->GetAvatarActor() == Second);
    TestTrue(TEXT("ASC replicates"), ASC->GetIsReplicated());
    TestTrue(TEXT("Players use Mixed effects replication"), ASC->ReplicationMode == EGameplayEffectReplicationMode::Mixed);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelAbilitySetLifecycleTest, "REEL.Foundation.AbilitySetLifecycle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelAbilitySetLifecycleTest::RunTest(const FString& Parameters)
{
    FReelTestWorld Scope;
    auto* PS = Scope.World->SpawnActor<AReelPlayerState>();
    auto* Pawn = Scope.World->SpawnActor<AReelGASCharacter>();
    PS->InitializeForPawn(Pawn, nullptr);
    auto* ASC = PS->GetReelASC();
    const int32 InitialAttributeSets = ASC->GetSpawnedAttributes().Num();
    ASC->ApplyGameplayEffectToSelf(GetDefault<UReelWeaponCooldown>(), 1.f, ASC->MakeEffectContext());

    auto* Set = NewObject<UReelAbilitySet>();
    FReelAbilityEntry& Ability = Set->Abilities.AddDefaulted_GetRef();
    Ability.Ability = UReelLightAttackAbility::StaticClass();
    Ability.InputTag = ReelTags::Input_Attack_Light;
    Ability.Level = 3;
    Set->Effects.AddDefaulted_GetRef().Effect = UReelRageBuff::StaticClass();
    Set->Attributes.Add(UAttributeSet::StaticClass());

    FReelAbilitySetGrantedHandles Granted;
    Set->GiveToAbilitySystem(ASC, &Granted, Pawn);
    TestEqual(TEXT("Set grants ability"), ASC->GetActivatableAbilities().Num(), 1);
    if (ASC->GetActivatableAbilities().Num() == 1)
    {
        const auto& Spec = ASC->GetActivatableAbilities()[0];
        TestEqual(TEXT("Data supplies ability level"), Spec.Level, 3);
        TestTrue(TEXT("Source object identifies grant owner"), Spec.SourceObject == Pawn);
        TestTrue(TEXT("Input tag is attached to spec"), Spec.GetDynamicSpecSourceTags().HasTagExact(ReelTags::Input_Attack_Light));
    }
    TestEqual(TEXT("Set grants effect"), PS->GetAttributes()->GetAttackPower(), 40.f);
    TestEqual(TEXT("Set grants attribute set"), ASC->GetSpawnedAttributes().Num(), InitialAttributeSets + 1);
    Granted.TakeFromAbilitySystem(ASC);
    Granted.TakeFromAbilitySystem(ASC);
    TestEqual(TEXT("Revocation is idempotent"), ASC->GetActivatableAbilities().Num(), 0);
    TestEqual(TEXT("Only set's effect is removed"), PS->GetAttributes()->GetAttackPower(), 20.f);
    TestEqual(TEXT("Only set's attributes are removed"), ASC->GetSpawnedAttributes().Num(), InitialAttributeSets);
    TestTrue(TEXT("Unrelated persistent cooldown survives"), ASC->HasMatchingGameplayTag(ReelTags::Cooldown_Weapon_Special));
    return true;
}
#endif
