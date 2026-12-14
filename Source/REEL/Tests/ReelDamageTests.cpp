#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Player/ReelPlayerState.h"
#include "Player/ReelGASCharacter.h"
#include "Character/ReelEnemyCharacter.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelDamageExecution.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Combat/ReelCombatComponent.h"
#include "UI/ReelVitalsViewModel.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelDamageTest, "REEL.Combat.DamageExecution",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelDamageTest::RunTest(const FString& Parameters)
{
    const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
        .CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Init);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    World->BeginPlay();
    auto* PS = World->SpawnActor<AReelPlayerState>();
    auto* Pawn = World->SpawnActor<AReelGASCharacter>();
    PS->InitializeForPawn(Pawn, nullptr);
    auto* Enemy = World->SpawnActor<AReelEnemyCharacter>();
    // 隔离世界没有 GameMode/GameState 推进 BeginPlay，显式启动本测试的敌人。
    if (!Enemy->HasActorBegunPlay()) Enemy->DispatchBeginPlay();
    if (!TestNotNull(TEXT("Enemy vitals initialized"), Enemy->GetVitals()))
    {
        GEngine->DestroyWorldContext(World);
        World->DestroyWorld(false);
        return false;
    }
    auto* Source = PS->GetReelASC();
    auto* Target = Enemy->GetAbilitySystemComponent();
    Target->SetNumericAttributeBase(UReelAttributeSet::GetDefensePowerAttribute(), 100.f);
    const auto Damage = [Source, Target](float Base)
    {
        auto Spec = Source->MakeOutgoingSpec(UReelDamageEffect::StaticClass(), 1.f, Source->MakeEffectContext());
        Spec.Data->SetSetByCallerMagnitude(ReelTags::Data_Damage_Base, Base);
        Source->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), Target);
    };
    Damage(10.f);
    TestEqual(TEXT("Defense 100 halves base plus attack power"), Target->GetNumericAttribute(UReelAttributeSet::GetCurrentHealthAttribute()), 85.f);
    TestEqual(TEXT("Damage meta consumed"), Target->GetNumericAttribute(UReelAttributeSet::GetDamageTakenAttribute()), 0.f);
    TestEqual(TEXT("ViewModel received health event"), Enemy->GetVitals()->Health, 85.f);
    Target->AddLooseGameplayTag(ReelTags::State_Invulnerable);
    Damage(1000.f);
    TestEqual(TEXT("Invulnerability rejects damage"), Enemy->GetVitals()->Health, 85.f);
    Target->RemoveLooseGameplayTag(ReelTags::State_Invulnerable);
    Target->SetNumericAttributeBase(UReelAttributeSet::GetDefensePowerAttribute(), 0.f);
    Damage(10.f);
    TestEqual(TEXT("Zero defense is finite and applies full damage"), Enemy->GetVitals()->Health, 55.f);
    Damage(1000.f);
    TestTrue(TEXT("Lethal result sets death tag"), Target->HasMatchingGameplayTag(ReelTags::State_Dead));
    TestTrue(TEXT("Lethal result updates combat state"), Enemy->FindComponentByClass<UReelCombatComponent>()->IsDead());
    TestEqual(TEXT("Lethal result clamps health"), Enemy->GetVitals()->Health, 0.f);
    Damage(1000.f);
    TestEqual(TEXT("Dead target ignores further damage"), Enemy->GetVitals()->Health, 0.f);
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return true;
}
#endif
