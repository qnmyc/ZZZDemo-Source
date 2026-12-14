#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "AI/ReelEnemyDetectionVolume.h"
#include "AI/ReelRWBYBehaviorData.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelEnemyDetectionTest, "REEL.AI.SourceDetectionVolume",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReelEnemyDetectionTest::RunTest(const FString&)
{
    FReelEnemyDetectionVolume Cone;
    const FTransform Origin(FRotator(0,90,0),FVector(100,200,50));
    auto Point=[&](float X,float Y,float Z=0.f){return Origin.TransformPosition(FVector(X,Y,Z));};
    TestTrue(TEXT("A rotated observer sees a candidate in the source 15m forward cone"),Cone.Contains(Origin,Point(1499,0)));
    TestFalse(TEXT("A candidate beyond the source radius is excluded"),Cone.Contains(Origin,Point(1501,0)));
    TestFalse(TEXT("A candidate behind the observer is outside the forward cone"),Cone.Contains(Origin,Point(-1000,0)));
    TestTrue(TEXT("74 degrees falls within the 150-degree full cone"),Cone.Contains(Origin,Point(100,349)));
    TestFalse(TEXT("76 degrees falls outside the 150-degree full cone"),Cone.Contains(Origin,Point(100,402)));
    TestTrue(TEXT("Feet-relative height interval includes its upper bound"),Cone.Contains(Origin,Point(200,0,300)));
    TestFalse(TEXT("An actor on a higher floor is excluded"),Cone.Contains(Origin,Point(200,0,301)));
    TestFalse(TEXT("An actor below the lower height bound is excluded"),Cone.Contains(Origin,Point(200,0,-101)));
    Cone.Angle=360;Cone.Radius=500;
    TestTrue(TEXT("Thug's close 360-degree volume catches a rear candidate"),Cone.Contains(Origin,Point(-499,0)));
    TestFalse(TEXT("The close volume does not see a far rear candidate"),Cone.Contains(Origin,Point(-501,0)));
    Cone.Radius=300;
    TestFalse(TEXT("Boss close volume uses its narrower 3m source radius"),Cone.Contains(Origin,Point(-400,0)));
    Cone.Angle=90;Cone.AngleOffset=180;
    TestTrue(TEXT("An authored angle offset rotates the cone"),Cone.Contains(Origin,Point(-200,0)));
    TestFalse(TEXT("Offset cones do not silently revert to actor forward"),Cone.Contains(Origin,Point(200,0)));
    auto* Behavior=NewObject<UReelRWBYBehaviorData>();
    TestTrue(TEXT("Legacy behavior without source volumes keeps its existing acquisition policy"),Behavior->CanInitiallyDetect(Origin,Point(-1000,0)));
    FReelEnemyDetectionVolume Forward;
    FReelEnemyDetectionVolume Near;Near.Radius=500;Near.Angle=360;
    Behavior->InitialDetectionVolumes={Forward,Near};
    TestTrue(TEXT("Source volume union accepts a distant forward target"),Behavior->CanInitiallyDetect(Origin,Point(1200,0)));
    TestTrue(TEXT("Source volume union accepts a nearby rear target"),Behavior->CanInitiallyDetect(Origin,Point(-400,0)));
    TestFalse(TEXT("Source volume union rejects a distant rear target"),Behavior->CanInitiallyDetect(Origin,Point(-800,0)));
    return true;
}
#endif
