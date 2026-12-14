#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Camera/ReelActionTurn.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelActionTurnTest, "REEL.Camera.ActionTurn",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReelActionTurnTest::RunTest(const FString& Parameters)
{
    // The UE montages finish at -180 after rotating through positive yaw.
    for (const int32 Rate : {30, 60, 120})
    {
        for (const bool bChain : {false, true})
        {
            FReelActionTurn Follow;
            const float Dt = 1.f / Rate;
            float Total = 0.f;
            for (int32 Frame = 0; Frame <= 2*Rate; ++Frame)
            {
                const float T = Frame*Dt;
                const float Progress = bChain ? FMath::SmoothStep(1.4f, 1.833333f, T)
                    : FMath::Clamp((T-.15f)/.566667f, 0.f, 1.f);
                const float Yaw = Progress >= 1.f ? -180.f : 180.f*Progress;
                const float Step = Follow.Advance(1, T, Yaw, Dt, 660.f);
                TestTrue(TEXT("The orbit does not reverse at wrap"), Step >= 0.f && Step <= 660.f*Dt+.001f);
                Total += Step;
                TestTrue(TEXT("View keeps up with the montage"), FMath::Abs(Total-180.f*Progress)<.1f);
            }
            TestEqual(TEXT("Recovery montage starts a new baseline"), Follow.Advance(2, 0.f, 0.f, Dt, 660.f), 0.f);
            Follow.Advance(2, .5f, 120.f, Dt, 660.f);
            TestEqual(TEXT("Paused montage cannot accumulate another turn"), Follow.Advance(2, .5f, 120.f, Dt, 660.f), 0.f);
            TestEqual(TEXT("Montage rewind resets pending yaw"), Follow.Advance(2, .1f, 10.f, Dt, 660.f), 0.f);
            Follow.Reset();
            TestEqual(TEXT("Manual look drops elapsed rotation"), Follow.Advance(2, 1.f, -180.f, Dt, 660.f), 0.f);
        }
    }
    const FVector HalfTurn = FRotator(0.f,85.f,0.f).Vector();
    const FRotator Look = FReelActionTurn::BlendLook(FRotator::ZeroRotator, FVector::ForwardVector, HalfTurn, .5f);
    TestTrue(TEXT("Portrait blend keeps the face in frame"), Look.Vector().Equals(HalfTurn, .001));
    return true;
}
#endif
