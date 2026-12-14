#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Camera/ReelCameraCollision.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelCameraCollisionRecoveryTest, "REEL.Camera.CollisionRecovery",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelCameraCollisionRecoveryTest::RunTest(const FString& Parameters)
{
    using namespace ReelCameraCollision;
    float Hold = 0.f;
    float Arm = ResolveArmFraction(1.f, .3f, 1.f, 1.f / 60.f, .1f, .25f, .08f, false, Hold);
    TestEqual(TEXT("Direct wall pulls in immediately"), Arm, .3f);
    Arm = ResolveArmFraction(Arm, 1.f, 1.f, .04f, .1f, .25f, .08f, false, Hold);
    TestEqual(TEXT("A brief opening at a corner does not pop the camera out"), Arm, .3f);
    Arm = ResolveArmFraction(Arm, .3f, 1.f, .04f, .1f, .25f, .08f, false, Hold);
    Arm = ResolveArmFraction(Arm, 1.f, 1.f, .1f, .1f, .25f, .08f, false, Hold);
    TestTrue(TEXT("Sustained clearance restores distance gradually"), Arm > .3f && Arm < .4f);
    Arm = ResolveArmFraction(Arm, .15f, 1.f, 0.f, .1f, .25f, .08f, false, Hold);
    TestEqual(TEXT("New obstruction wins even with zero delta time"), Arm, .15f);

    auto Recover = [](int32 Frames)
    {
        float Remaining = .08f;
        float Value = .25f;
        for (int32 Index = 0; Index < Frames; ++Index)
            Value = ResolveArmFraction(Value, 1.f, 1.f, 1.f / Frames, .1f, .25f, .08f, false, Remaining);
        return Value;
    };
    const float At30 = Recover(30);
    TestTrue(TEXT("Recovery duration matches at 30 and 120 fps"), FMath::IsNearlyEqual(At30, Recover(120), 0.0001f));
    TestTrue(TEXT("A long frame consumes hold and damping consistently"), FMath::IsNearlyEqual(At30, Recover(1), 0.0001f));
    TestTrue(TEXT("One second of clearance nearly restores the full arm"), At30 > .97f && At30 < 1.f);
    Hold = .08f;
    TestEqual(TEXT("Switching characters discards the old wall hold"),
        ResolveArmFraction(.1f, 1.f, 1.f, .016f, .1f, .25f, .08f, true, Hold), 1.f);
    TestEqual(TEXT("An unobstructed reset has no hold"), Hold, 0.f);

    const float Hard = WeightedBlockFraction(.5f, 400.f, 2.f, 1.f);
    const float Soft = WeightedBlockFraction(.5f, 400.f, 2.f, .5f);
    TestTrue(TEXT("Push-out reserves clearance from the sphere hit"), FMath::IsNearlyEqual(Hard * 400.f, 198.f));
    TestTrue(TEXT("Half-weight side probe pulls in less than the central hit"), Soft > Hard && Soft < 1.f);
    TestEqual(TEXT("Zero-weight prediction does not shorten the arm"), WeightedBlockFraction(.2f, 400.f, 2.f, 0.f), 1.f);
    TestEqual(TEXT("Initial overlap cannot produce a negative arm"), WeightedBlockFraction(0.f, 400.f, 2.f, 1.f), 0.f);
    Hold = 0.f;
    const float Predictive = ResolveArmFraction(1.f, 1.f, Soft, .016f, .1f, .25f, .08f, false, Hold);
    TestTrue(TEXT("Side probe anticipates a wall smoothly"), Predictive < 1.f && Predictive > Soft);
    return true;
}
#endif
