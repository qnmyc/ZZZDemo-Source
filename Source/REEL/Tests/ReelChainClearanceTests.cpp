#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Camera/ReelChainCameraClearance.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelChainClearanceTest,"REEL.Camera.ChainBodyClearance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelChainClearanceTest::RunTest(const FString&)
{
    FReelChainCameraClearance Guard;
    const FVector Body=FVector::ZeroVector;
    TestTrue(TEXT("Ordinary wide chain shot remains unchanged"),Guard.Update(FVector(-550,0,0),Body,FVector::ForwardVector,.016f).Equals(FVector(-550,0,0)));
    const FVector Near=Guard.Update(FVector(-20,0,0),Body,FVector::ForwardVector,.016f);
    TestTrue(TEXT("A body passing the camera cannot leave it inside the body"),Near.Size()>=250.f);
    for(int32 I=0;I<30;++I) Guard.Update(FVector(-100,0,0),Body,FVector::ForwardVector,.016f);
    TestTrue(TEXT("Near shot converges to the release clearance"),Guard.Update(FVector(-100,0,0),Body,FVector::ForwardVector,.016f).Size()>395.f);
    Guard.Update(FVector(-370,0,0),Body,FVector::ForwardVector,.016f);
    TestTrue(TEXT("Hysteresis retains protection near its threshold"),Guard.bActive);
    Guard.Update(FVector(-410,0,0),Body,FVector::ForwardVector,.016f);
    TestFalse(TEXT("Wide shot releases protection"),Guard.bActive);
    Guard.Reset();
    TestTrue(TEXT("Leaving chain removes per-shot state"),Guard.Correction.IsZero()&&!Guard.bActive);
    return true;
}
#endif
