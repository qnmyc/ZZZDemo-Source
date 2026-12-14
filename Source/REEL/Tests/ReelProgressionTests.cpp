#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Player/ReelPlayerState.h"
#include "Player/ReelGASCharacter.h"
#include "Progression/ReelProgressionComponent.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Save/ReelSaveGame.h"
#include "Kismet/GameplayStatics.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelGrowthTest,"REEL.Progression.PointsAndUnlocks",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FReelGrowthTest::RunTest(const FString& Parameters)
{
    const auto Init = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
    auto* World = UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,true,ERHIFeatureLevel::Num,&Init);
    GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
    World->InitializeActorsForPlay(FURL());
    World->BeginPlay();
    auto* PS = World->SpawnActor<AReelPlayerState>();
    auto* Pawn = World->SpawnActor<AReelGASCharacter>();
    PS->InitializeForPawn(Pawn,nullptr);
    auto* Progress = PS->GetProgression();
    TestFalse(TEXT("Reject negative XP"),Progress->AddXP(-5));
    Progress->AddXP(100);
    TestEqual(TEXT("Cumulative XP reaches level two"),Progress->GetState().Level,2);
    TestEqual(TEXT("One attribute point granted"),Progress->GetState().AttributePoints,1);
    TestFalse(TEXT("Unknown attribute does not consume points"),Progress->SpendAttribute(EReelAttributeUpgrade(255)));
    TestTrue(TEXT("Spend one attribute point"),Progress->SpendAttribute(EReelAttributeUpgrade::Attack));
    TestEqual(TEXT("GE combines level growth and purchased attack"),PS->GetAttributes()->GetAttackPower(),23.f);
    TestFalse(TEXT("No overspending attribute points"),Progress->SpendAttribute(EReelAttributeUpgrade::Health));
    TestFalse(TEXT("Unlock denied before required level"),Progress->SpendSkill(ReelTags::Ability_Attack_Cleave));
    TestTrue(TEXT("Upgrade unlocked skill"),Progress->SpendSkill(ReelTags::Ability_Attack_Light));
    TestEqual(TEXT("Rank tracked independently of Pawn"),Progress->GetSkillRank(ReelTags::Ability_Attack_Light),2);
    Progress->AddXP(150);
    TestEqual(TEXT("Level three health scaled"),PS->GetAttributes()->GetMaxHealth(),110.f);
    TestTrue(TEXT("Unlock level gated cleave"),Progress->SpendSkill(ReelTags::Ability_Attack_Cleave));
    TestEqual(TEXT("Optional ability granted exactly once"),PS->GetReelASC()->GetActivatableAbilities().Num(),1);
    auto Saved = Progress->GetState();
    TestTrue(TEXT("Earned point budget validates"),Progress->ValidateState(Saved));
    auto Corrupt = Saved; Corrupt.SkillPoints = 999;
    TestFalse(TEXT("Reject forged point budget"),Progress->Restore(Corrupt));
    TestEqual(TEXT("Invalid restore leaves XP unchanged"),Progress->GetState().XP,Saved.XP);
    Progress->AddMasteryHit(TEXT("SCAR"));
    TestTrue(TEXT("Restore valid state"),Progress->Restore(Saved));
    TestEqual(TEXT("Restore does not duplicate unlock"),PS->GetReelASC()->GetActivatableAbilities().Num(),1);
    auto* Save = NewObject<UReelSaveGame>();
    Save->Players.AddDefaulted_GetRef().Progress = Saved;
    TArray<uint8> Bytes;
    TestTrue(TEXT("Save values serialize"),UGameplayStatics::SaveGameToMemory(Save,Bytes));
    const auto* Roundtrip = Cast<UReelSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
    if (TestNotNull(TEXT("Save deserializes"),Roundtrip))
        TestEqual(TEXT("XP survives serialization"),Roundtrip->Players[0].Progress.XP,Saved.XP);
    GEngine->DestroyWorldContext(World);
    World->DestroyWorld(false);
    return true;
}
#endif
