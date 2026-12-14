#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "PartyCombat/ReelWorldFlow.h"
#include "PartyCombat/ReelTrainingEnemy.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelWaveConfigTest,"REEL.Party.WaveConfiguration",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FReelWaveConfigTest::RunTest(const FString& Parameters)
{
    FReelEncounterWave Wave;
    TestFalse(TEXT("Empty waves cannot silently complete battle"),Wave.IsValid());
    Wave.Enemies.Add(NewObject<UReelTrainingEnemyDefinition>());Wave.Counts.Add(100);
    TestTrue(TEXT("Hundred simultaneous enemies is supported"),Wave.IsValid());
    Wave.Counts[0]=0;TestFalse(TEXT("Zero-count wave is rejected"),Wave.IsValid());
    Wave.Counts[0]=-1;TestFalse(TEXT("Negative counts rejected"),Wave.IsValid());
    Wave.Counts[0]=101;TestFalse(TEXT("Out-of-contract counts rejected"),Wave.IsValid());
    Wave.Counts[0]=2;Wave.Counts.Add(1);TestFalse(TEXT("Mismatched type/count arrays rejected"),Wave.IsValid());
    Wave.Counts.Pop();Wave.Enemies[0]=nullptr;TestFalse(TEXT("Missing enemy data rejected"),Wave.IsValid());
    const FTransform Entry(FRotator(0, 90, 0), FVector(-485, -307, 110));
    const FVector Extent(220, 220, 180);
    TestTrue(TEXT("Player beside the pillar can interact"), AReelBattleEntrance::IsInsideInteractionBox(Entry.TransformPosition(FVector(200, 0, 0)), Entry, Extent));
    TestFalse(TEXT("Remote click cannot enter battle"), AReelBattleEntrance::IsInsideInteractionBox(Entry.TransformPosition(FVector(221, 0, 0)), Entry, Extent));
    TestFalse(TEXT("A different floor is outside interaction range"), AReelBattleEntrance::IsInsideInteractionBox(Entry.TransformPosition(FVector(0, 0, 181)), Entry, Extent));
    TestFalse(TEXT("Invalid entry bounds reject interaction"), AReelBattleEntrance::IsInsideInteractionBox(Entry.GetLocation(), Entry, FVector::ZeroVector));
    return true;
}
#endif
