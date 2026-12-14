#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Camera/ReelCameraFramingProfile.h"
#include "Curves/CurveFloat.h"
#include "Camera/ReelCameraComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelCameraFollowTest, "REEL.Camera.SourceFollow",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelCameraFollowTest::RunTest(const FString& Parameters)
{
    FReelCameraFollowSettings Settings;
    Settings.bEnabled = true;
    Settings.DistanceCentimeters = 375.f;
    Settings.PositionDamping = FVector(.5f);
    FReelCameraFollowRuntime Single;
    FReelCameraFollowRuntime Split;
    Single.Update(FVector::ZeroVector, FRotator::ZeroRotator, 0.f, Settings);
    Split.Update(FVector::ZeroVector, FRotator::ZeroRotator, 0.f, Settings);
    const FVector Target(100, 200, 300);
    const FVector Result = Single.Update(Target, FRotator::ZeroRotator, .5f, Settings);
    FVector SplitResult;
    for (int32 Frame = 0; Frame < 30; ++Frame)
    {
        SplitResult = Split.Update(Target, FRotator::ZeroRotator, .5f / 30.f, Settings);
    }
    TestTrue(TEXT("Source damping leaves one percent after its configured duration"), Result.Equals(Target * .99, .001));
    TestTrue(TEXT("Stationary step response is independent of frame subdivision"), Result.Equals(SplitResult, .001));
    TestEqual(TEXT("Zero damping is immediate"), FReelCameraFollowRuntime::Damp(100, 0, .016f), 100.f);
    TestEqual(TEXT("Paused time cannot advance nonzero damping"), FReelCameraFollowRuntime::Damp(100, .5f, 0), 0.f);
    TestEqual(TEXT("Teleport never drags history across the map"), Single.Update(FVector(5000), FRotator::ZeroRotator, .016f, Settings), FVector(5000));
    Single.Reset();
    TestEqual(TEXT("View-target handoff initializes from the new pivot"), Single.Update(Target, FRotator::ZeroRotator, .016f, Settings), Target);

    // Exercise the production composition entry point without a world or Pawn.
    auto* Camera = NewObject<UReelCameraComponent>();
    Camera->FramingProfile = NewObject<UReelCameraFramingProfile>();
    Camera->FramingProfile->Follow = Settings;
    FVector Pivot = FVector::ZeroVector;
    FVector Arm;
    TestTrue(TEXT("Enabled source profile supplies the follow arm"), Camera->ApplySourceFollow(Pivot, FRotator::ZeroRotator, Arm, .016f));
    TestEqual(TEXT("Meters are converted to the authored 375 cm arm"), Arm, FVector(-375, 0, 0));
    Pivot = FVector(100, 0, 0);
    const FRotator ManualRotation(0, 90, 0);
    Camera->ApplySourceFollow(Pivot, ManualRotation, Arm, .1f);
    const FVector View = Pivot + ManualRotation.RotateVector(Arm);
    TestTrue(TEXT("Moving pivot continues to advance during camera composition"), Pivot.X > 0 && Pivot.X < 100);
    TestTrue(TEXT("Manual rotation moves the arm immediately, without damping input"), FMath::IsNearlyEqual(View.Y, -375., .001));
    Camera->FramingProfile = nullptr;
    const FVector OriginalPivot = Pivot;
    const FVector OriginalArm = Arm;
    TestFalse(TEXT("Removing source settings restores the Lyra offset path"), Camera->ApplySourceFollow(Pivot, ManualRotation, Arm, .016f));
    TestEqual(TEXT("Fallback preserves the caller's pivot"), Pivot, OriginalPivot);
    TestEqual(TEXT("Fallback preserves the caller's offset"), Arm, OriginalArm);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelCameraSourceBlendTest, "REEL.Camera.SourceBlendPolicy",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelCameraSourceBlendTest::RunTest(const FString& Parameters)
{
    auto* Profile = NewObject<UReelCameraFramingProfile>();
    FReelCameraBlendRule Wildcard;
    Wildcard.From = TEXT("**ANY CAMERA**");
    Wildcard.To = TEXT("Attack");
    Wildcard.Style = EReelSourceCameraBlend::EaseInOut;
    Wildcard.Seconds = 3.f;
    Profile->Blends.Add(Wildcard);
    auto Duplicate = Wildcard;
    Duplicate.Seconds = .5f;
    Profile->Blends.Add(Duplicate);
    TestEqual(TEXT("Source duplicate wildcard keeps its first entry"), Profile->FindBlend(TEXT("Move"), TEXT("Attack"))->Seconds, 3.f);
    auto Exact = Duplicate;
    Exact.From = TEXT("Move");
    Profile->Blends.Add(Exact);
    TestEqual(TEXT("An exact pair overrides an earlier wildcard"), Profile->FindBlend(TEXT("Move"), TEXT("Attack"))->Seconds, .5f);
    TestNull(TEXT("Missing rule does not invent a source duration"), Profile->FindBlend(TEXT("Attack"), TEXT("Unknown")));
    TestEqual(TEXT("Source S-curve quarter point"), Wildcard.Evaluate(.25f), .15625f);
    Wildcard.Style = EReelSourceCameraBlend::Cut;
    TestEqual(TEXT("Cut ignores stored nonzero duration"), Wildcard.Evaluate(0.f), 1.f);
    Profile->Blends[0].Style = EReelSourceCameraBlend::Custom;
    Profile->SetBlendCurve(0, {FVector4(0, 0, 2, 2), FVector4(1, 1, 0, 0)});
    TestEqual(TEXT("Source Hermite tangents survive authoring"), Profile->Blends[0].Evaluate(.25f), .4375f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelCameraFramingLifecycleTest, "REEL.Camera.FramingLifecycle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelCameraFramingLifecycleTest::RunTest(const FString& Parameters)
{
    auto* Profile = NewObject<UReelCameraFramingProfile>();
    Profile->DefaultState = TEXT("Follow");
    FReelCameraFramingState Follow;
    Follow.SourceName = Profile->DefaultState;
    Profile->States.Add(Follow);
    auto Attack = Follow;
    Attack.SourceName = TEXT("Attack");
    Attack.LocalOffset = FVector(20, 0, 0);
    Attack.HorizontalFOVOffset = -10.f;
    Profile->States.Add(Attack);
    auto* Owner = NewObject<UCurveFloat>();
    FReelCameraFramingRuntime Runtime;
    Runtime.Update(Profile, 0.f);
    Runtime.Request(Profile, Attack.SourceName, Owner, 1);
    Runtime.Update(Profile, .1f);
    TestEqual(TEXT("Action supplies only a relative framing correction"), Runtime.GetOffset(), Attack.LocalOffset);
    FVector FirstView(100, 200, 300);
    float FirstFOV = 80.f;
    const FRotator ManualRotation(0, 90, 0);
    Runtime.ApplyTo(FirstView, ManualRotation, FirstFOV);
    TestTrue(TEXT("Correction follows this frame's manual camera rotation"), FirstView.Equals(FVector(100, 220, 300), .001));
    TestEqual(TEXT("FOV correction is relative to the current mode"), FirstFOV, 70.f);
    FVector MovingView(400, 500, 300);
    float MovingFOV = 80.f;
    Runtime.ApplyTo(MovingView, ManualRotation, MovingFOV);
    TestTrue(TEXT("Movement during an action remains in the composed camera view"), (MovingView - FirstView).Equals(FVector(300, 300, 0), .001));
    FVector TurnedView(400, 500, 300);
    float TurnedFOV = 80.f;
    Runtime.ApplyTo(TurnedView, FRotator::ZeroRotator, TurnedFOV);
    TestTrue(TEXT("Each evaluation uses the caller's rotation without locking input"), TurnedView.Equals(FVector(420, 500, 300), .001));
    Runtime.Request(Profile, Attack.SourceName, Owner, 2);
    Runtime.Release(Profile, Owner, 1);
    Runtime.Update(Profile, .1f);
    TestEqual(TEXT("Old generation cannot clear a reactivated ability's camera"), Runtime.GetState(), Attack.SourceName);
    Runtime.Release(Profile, Owner, 2);
    Runtime.Update(Profile, .1f);
    TestEqual(TEXT("Matching cleanup returns to follow"), Runtime.GetOffset(), FVector::ZeroVector);
    Runtime.Request(Profile, Attack.SourceName, Owner, 3);
    Runtime.Update(nullptr, .1f);
    TestEqual(TEXT("Removing the profile clears pending correction"), Runtime.GetFOVOffset(), 0.f);
    return true;
}
#endif
