#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "PartyCombat/ReelGameplayInputWidget.h"
#include "PartyCombat/ReelCityWidget.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "Animation/ReelSourcePresentation.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelCombatInputRegressionTest,"REEL.Party.CombatInputRegression",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FReelCombatInputRegressionTest::RunTest(const FString& Parameters)
{
    for (UReelGameplayInputWidget* Widget : {NewObject<UReelGameplayInputWidget>(),static_cast<UReelGameplayInputWidget*>(NewObject<UReelCityWidget>())})
    {
        TestEqual(TEXT("Gameplay begins with relative capture"),Widget->GetDesiredInputConfig()->GetMouseCaptureMode(),EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown);
        Widget->SetCursorInteraction(true);
        const auto Cursor=Widget->GetDesiredInputConfig().GetValue();
        TestEqual(TEXT("Alt requests visible free cursor"),Cursor.GetMouseCaptureMode(),EMouseCaptureMode::NoCapture);
        TestTrue(TEXT("Cursor interaction suppresses camera input"),Cursor.bIgnoreLookInput);
        Widget->SetCursorInteraction(false);
        TestFalse(TEXT("Release restores camera input"),Widget->GetDesiredInputConfig()->bIgnoreLookInput);
    }
    FReelPartyActionStep Fire;
    Fire.bContinueWhileClicking=true;
    TestTrue(TEXT("Held gunfire continues despite old last press"),Fire.WantsHeldContinuation(true,10.,.35f));
    TestTrue(TEXT("Rapid tap-release-tap continues gunfire"),Fire.WantsHeldContinuation(false,.2,.35f));
    TestFalse(TEXT("Released gunfire eventually enters recovery"),Fire.WantsHeldContinuation(false,.5,.35f));
    Fire.bContinueWhileClicking=false;
    TestFalse(TEXT("Click grace does not change melee held branches"),Fire.WantsHeldContinuation(false,.1,.35f));
    FReelPhaseInputBranch Progress;
    Progress.ProgressCounter=TEXT("ShotCount_02");Progress.ProgressThreshold=2.f;
    Progress.ProgressGate=EReelPhaseInputGate::Required;
    TestFalse(TEXT("First standing burst cannot enter crouch early"),Progress.MatchesProgress(1.f));
    TestTrue(TEXT("Second source burst unlocks crouch"),Progress.MatchesProgress(2.f));
    Progress.ProgressGate=EReelPhaseInputGate::Forbidden;
    TestFalse(TEXT("Standing fallback closes when crouch becomes available"),Progress.MatchesProgress(2.f));
    FTransform Sampled(FQuat(0.,0.,.8,.8),FVector(10.,20.,30.)),Blended;
    TestTrue(TEXT("Imported non-unit particle rotation is safe to interpolate"),FReelSourceEffectPart::BlendFrames(Sampled,FTransform::Identity,.5f,Blended));
    TestTrue(TEXT("Interpolated particle quaternion is normalized"),Blended.IsRotationNormalized());
    TestFalse(TEXT("Degenerate particle rotation is rejected"),FReelSourceEffectPart::BlendFrames(FTransform(FQuat(0.,0.,0.,0.)),Sampled,.5f,Blended));
    return true;
}
#endif
