#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "PartyCombat/ReelAssistGeometry.h"
#include <limits>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelAssistGeometryTest, "REEL.Party.AssistApproachGeometry",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReelAssistGeometryTest::RunTest(const FString& Parameters)
{
    TestEqual(TEXT("No pull for a distant miss"), FReelAssistGeometry::ChainCorrection(.35f,.45f,.45f,150.f),0.f);
    TestEqual(TEXT("No pull when the montage reaches"), FReelAssistGeometry::ChainCorrection(.35f,.45f,.45f,-5.f),0.f);
    TestEqual(TEXT("No correction on paused or reversed montage"), FReelAssistGeometry::ChainCorrection(.4f,.39f,.45f,50.f),0.f);
    TestEqual(TEXT("No pull past first hit"), FReelAssistGeometry::ChainCorrection(.46f,.48f,.45f,50.f),0.f);
    TestTrue(TEXT("Crossing the contact window cannot overshoot the gap"),
        FMath::IsNearlyEqual(FReelAssistGeometry::ChainCorrection(.26f,.46f,.45f,75.f),75.f,.01f));
    TestTrue(TEXT("Farther than melee range still qualifies inside pursuit"), FReelAssistGeometry::IsWithinPursuit(2900.f*2900.f, 3000.f));
    TestTrue(TEXT("Pursuit boundary is inclusive"), FReelAssistGeometry::IsWithinPursuit(3000.f*3000.f, 3000.f));
    TestFalse(TEXT("Outside pursuit cannot reserve a parry"), FReelAssistGeometry::IsWithinPursuit(3001.f*3001.f, 3000.f));
    TestFalse(TEXT("Missing or non-finite range cannot bypass eligibility"), FReelAssistGeometry::IsWithinPursuit(0.f, 0.f));
    TestFalse(TEXT("NaN distance cannot reserve a parry"), FReelAssistGeometry::IsWithinPursuit(std::numeric_limits<float>::quiet_NaN(), 3000.f));
    TestFalse(TEXT("Infinite radius cannot authorize every enemy"), FReelAssistGeometry::IsWithinPursuit(100.f, std::numeric_limits<float>::infinity()));
    // Actual collision sweeps remain the arrival gate. These estimates must put
    // both small and large enemy capsules within reach without aiming inside them.
    for (float EnemyRadius : {35.f, 75.f, 250.f})
    {
        const float Stop = FReelAssistGeometry::StopDistance(42.f, EnemyRadius, 150.f);
        TestTrue(TEXT("Destination clears both capsules"), Stop > 42.f + EnemyRadius);
        TestTrue(TEXT("Destination is inside authored melee reach"), Stop - EnemyRadius < 150.f);
        const float Travel = FReelAssistGeometry::TravelSeconds(3000.f, Stop, 1800.f);
        TestTrue(TEXT("Far approach has a finite duration and does not teleport"), Travel > 1.f && Travel < 2.f);
        TestTrue(TEXT("Travel ends at the planned surface clearance"), FMath::IsNearlyEqual(3000.f - Travel*1800.f, Stop, .001f));
    }
    TestTrue(TEXT("Already close movement has a positive bounded task duration"), FReelAssistGeometry::TravelSeconds(1.f, 100.f, 1800.f) > 0.f);
    TestTrue(TEXT("RWBY 60m/s covers a 40m entry in under a second"),
        FReelAssistGeometry::TravelSeconds(4000.f, 150.f, 6000.f) < 1.f);
    TestTrue(TEXT("Rear entry plus maximum pursuit remains a finite short transit"),
        FReelAssistGeometry::TravelSeconds(6600.f, 150.f, 6000.f) < 1.1f);
    TestEqual(TEXT("Moving enemy correction uses only the remaining budget"),
        FReelAssistGeometry::CorrectionSeconds(1.f, 1.25f, 3000.f, 100.f, 6000.f), .25f);
    TestEqual(TEXT("Repeated correction cannot restart an expired budget"),
        FReelAssistGeometry::CorrectionSeconds(1.25f, 1.25f, 3000.f, 100.f, 6000.f), 0.f);
    TestEqual(TEXT("A blocked approach cannot extend beyond its limit"),
        FReelAssistGeometry::CorrectionSeconds(2.f, 1.25f, 3000.f, 100.f, 6000.f), 0.f);
    TestTrue(TEXT("A final partial-frame correction remains inside the deadline"),
        FReelAssistGeometry::CorrectionSeconds(1.24f, 1.25f, 150.f, 100.f, 6000.f) <= .011f);
    return true;
}
#endif
