#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Camera/ReelCameraFramingProfile.h"
#include "Camera/CameraTypes.h"
#include "SceneView.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelCameraSelectionLensTest, "REEL.Camera.SelectionLens",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelCameraSelectionLensTest::RunTest(const FString& Parameters)
{
    auto* Profile = NewObject<UReelCameraFramingProfile>();
    auto& Lens = Profile->SelectionLens;
    Lens.bEnabled = true;
    Lens.VerticalFieldOfView = 60.f;
    Lens.BlendIn.Seconds = .3f;
    Lens.BlendOut.Seconds = .5f;
    Lens.BlendIn.Style = Lens.BlendOut.Style = EReelSourceCameraBlend::Custom;
    Profile->SetSelectionLensCurve(true, {FVector4(0, 0, 2.8527734f, 2.8527734f), FVector4(1, 1, 0, 0)});
    Profile->SetSelectionLensCurve(false, {FVector4(0, 0, 0, 0), FVector4(1, 1, 0, 0)});
    constexpr float Aspect = 16.f / 9.f;
    FReelCameraSelectionLensRuntime Runtime;
    TestEqual(TEXT("Normal view keeps the live Lyra lens"), Runtime.Evaluate(Profile, false, 10., 80.f, Aspect), 80.f);
    TestEqual(TEXT("Opening a prompt does not jump on its first frame"), Runtime.Evaluate(Profile, true, 10., 80.f, Aspect), 80.f);
    const float Partial = Runtime.Evaluate(Profile, true, 10.15, 80.f, Aspect);
    TestTrue(TEXT("Original entry curve advances the lens"), Partial > 80.f && Partial < 91.5f);
    TestEqual(TEXT("Two view evaluations at one timestamp cannot advance the blend twice"), Runtime.Evaluate(Profile, true, 10.15, 80.f, Aspect), Partial);
    const float Selected = Runtime.Evaluate(Profile, true, 10.31, 80.f, Aspect);
    TestTrue(TEXT("Unity 60 vertical degrees converts to UE horizontal degrees"), FMath::IsNearlyEqual(Selected, 91.49284f, .001f));
    TestTrue(TEXT("Projection conversion is reversible"), FMath::IsNearlyEqual(Runtime.HorizontalToVertical(Selected, Aspect), 60.f, .001f));
    TestTrue(TEXT("A 4:3 lens keeps the same source vertical FOV"), FMath::IsNearlyEqual(Runtime.VerticalToHorizontal(60.f, 4.f / 3.f), 75.17818f, .001f));
    FMinimalViewInfo LensView;
    LensView.FOV = Selected;
    LensView.AspectRatio = Aspect;
    FSceneViewProjectionData Projection;
    const FIntRect WideViewport(0, 0, 2560, 1080);
    Projection.SetViewRectangle(WideViewport);
    FMinimalViewInfo::CalculateProjectionMatrixGivenViewRectangle(LensView, AspectRatio_MaintainYFOV, WideViewport, Projection);
    TestTrue(TEXT("UE projection preserves the source vertical lens on an ultrawide viewport"),
        FMath::IsNearlyEqual(Projection.ProjectionMatrix.M[1][1], FMath::Sqrt(3.), .001));
    // Same controller runtime is used by the incoming Pawn. Its first close
    // evaluation retains the outgoing lens and starts the source exit curve.
    TestEqual(TEXT("Pawn handoff starts from the selected lens"), Runtime.Evaluate(Profile, false, 10.32, 80.f, Aspect), Selected);
    const float Leaving = Runtime.Evaluate(Profile, false, 10.57, 80.f, Aspect);
    TestTrue(TEXT("Exit remains live through the source half-second duration"), Leaving > 80.f && Leaving < Selected);
    TestEqual(TEXT("Exit restores the current base mode rather than a cached shot"), Runtime.Evaluate(Profile, false, 10.83, 75.f, Aspect), 75.f);
    Runtime.Evaluate(Profile, true, 10.84, 80.f, Aspect);
    const float Reentry = Runtime.Evaluate(Profile, true, 10.95, 80.f, Aspect);
    TestEqual(TEXT("Cancel during entry begins continuously"), Runtime.Evaluate(Profile, false, 10.95, 80.f, Aspect), Reentry);
    TestEqual(TEXT("Removing source profile clears the view override"), Runtime.Evaluate(nullptr, true, 10.96, 80.f, Aspect), 80.f);
    FReelCameraSelectionLensRuntime OtherPlayer;
    TestEqual(TEXT("Another local player does not inherit the prompt"), OtherPlayer.Evaluate(Profile, false, 10.96, 80.f, Aspect), 80.f);
    OtherPlayer.Evaluate(Profile, true, 11., 80.f, Aspect);
    TestTrue(TEXT("A long frame completes entry instead of restarting it"),
        FMath::IsNearlyEqual(OtherPlayer.Evaluate(Profile, true, 13., 80.f, Aspect), Selected, .001f));
    return true;
}
#endif
