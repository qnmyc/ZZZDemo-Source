#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Camera/ReelCombatComposition.h"
#include "Camera/ReelCombatFollow.h"
#include "Camera/ReelCombatFeedbackComponent.h"
#include "Camera/ReelCombatTimeSubsystem.h"
#include "Camera/ReelCombatCameraSettings.h"
#include "Camera/ReelCameraFramingProfile.h"
#include "Camera/ReelParryPresentation.h"
#include "Engine/World.h"
#include "AI/ReelEnemyProjectile.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelContinuousFollowTest, "REEL.Camera.ContinuousFollow",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelContinuousFollowTest::RunTest(const FString&)
{
    const float TanV = FMath::Tan(PI/6.f);
    const float Aspect = 16.f/9.f;
    for (const FVector Point : {FVector(0,400,200),FVector(-100,-250,-200),FVector(200,30,450)})
    {
        const float Distance=FReelCombatFollow::FitPoint(Point,TanV,Aspect)+.1f;
        FVector2D Screen;
        TestTrue(TEXT("Fitted body point is in front"),FReelCombatComposition::Project(Point,FVector(-Distance,0,0),
            FRotator::ZeroRotator,91.4928f,Aspect,Screen));
        TestTrue(TEXT("Both screen axes fit safe rectangle"),Screen.X>=.139f && Screen.X<=.861f && Screen.Y>=.159f && Screen.Y<=.901f);
    }
    auto Settle=[](int32 Steps)
    {
        FReelCombatFollow R;
        R.FollowPivot(FVector::ZeroVector,FVector::ZeroVector,FRotator::ZeroRotator,FVector(.5),0,1000);
        // Change composition while the capsule stays put: only this offset damps.
        for (int32 I=0;I<Steps;++I) R.FollowPivot(FVector(100,100,100),FVector::ZeroVector,FRotator::ZeroRotator,FVector(.5),.5f/Steps,1000);
        return R.Pivot;
    };
    TestTrue(TEXT("30 and 120 Hz converge identically"),Settle(15).Equals(Settle(60),.001));
    TestTrue(TEXT("Recovered damping leaves one percent"),Settle(15).Equals(FVector(99),.001));
    FReelCombatFollow R;
    R.FollowPivot(FVector::ZeroVector,FVector::ZeroVector,FRotator::ZeroRotator,FVector(.5),.01f,1000);
    R.FollowPivot(FVector(100,100,100),FVector(100,100,100),FRotator::ZeroRotator,FVector(.5),.01f,1000);
    TestTrue(TEXT("Capsule travel follows immediately without leaving the player behind"),R.Pivot.Equals(FVector(100,100,100),.001));
    R.FollowPivot(FVector(2000,0,50),FVector(2000,0,0),FRotator::ZeroRotator,FVector(.5),.01f,1000);
    TestTrue(TEXT("World discontinuity does not drag old pivot across the map"),R.Pivot.Equals(FVector(2000,0,50)));
    auto* Feedback=NewObject<UReelCombatFeedbackComponent>();
    Feedback->GetFollowRuntime().Distance=450.f;
    Feedback->UpdateChainFraming(true,.3f);
    TestTrue(TEXT("Chain entry widens quickly"),Feedback->GetChainFramingWeight()>.85f);
    Feedback->UpdateChainFraming(false,2.f);
    TestTrue(TEXT("Completed chain releases framing"),Feedback->GetChainFramingWeight()<.004f);
    Feedback->ResetFeedback();
    TestEqual(TEXT("Controller cleanup clears follow history"),Feedback->GetFollowRuntime().Distance,0.f);
    TestEqual(TEXT("Controller cleanup releases chain framing"),Feedback->GetChainFramingWeight(),0.f);
    TestTrue(TEXT("Selection cannot pull toward the entering actor"),GetDefault<UReelCombatCameraSettings>()->SelectionDistanceRatio>=1.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelCombatCompositionTest, "REEL.Camera.CombatComposition",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelCombatCompositionTest::RunTest(const FString&)
{
    FReelCombatComposition R;
    const auto* S = GetDefault<UReelCombatCameraSettings>();
    auto Tick = [&](float Occupancy, float Delta, bool HasTarget=true)
    { R.Advance(Occupancy, HasTarget, Delta, S->WidenOccupancy, S->NarrowOccupancy, S->WidenDelay, S->NarrowDelay); };
    Tick(.9f, .1f); TestFalse(TEXT("One transient cannot widen"), R.bFar);
    Tick(.9f, .06f); TestTrue(TEXT("Sustained near-view overflow widens"), R.bFar);
    Tick(.6f, 2.f); TestTrue(TEXT("Hysteresis holds distance in middle range"), R.bFar);
    Tick(.4f, .4f); TestTrue(TEXT("Short retreat does not oscillate"), R.bFar);
    Tick(.4f, .41f); TestFalse(TEXT("Settled pair returns to near"), R.bFar);
    FVector2D P;
    TestTrue(TEXT("Visible anchor projects"), R.Project(FVector(100,0,0), FVector::ZeroVector, FRotator::ZeroRotator, 90, 16.f/9.f, P));
    TestTrue(TEXT("Optical axis is centered"), P.Equals(FVector2D(.5), .0001));
    TestFalse(TEXT("Behind camera is not a mirrored valid projection"), R.Project(FVector(-100,0,0), FVector::ZeroVector, FRotator::ZeroRotator, 90, 16.f/9.f, P));
    TestEqual(TEXT("Deadzone prevents constant target chasing"), R.Outside(.55f,.4f,.6f), 0.f);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelDefenseTimingTest, "REEL.Camera.DefenseTiming",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelDefenseTimingTest::RunTest(const FString&)
{
    const auto* S = GetDefault<UReelCombatCameraSettings>();
    for (bool bParry : {false,true})
    {
        FReelDefenseTime E;
        E.Stop = bParry ? S->ParryHitStop : 0.f;
        E.Hold = bParry ? S->ParrySlowHold : S->PerfectDodgeSlowHold;
        E.Release = S->DefenseSlowRelease;
        E.Rate = bParry ? S->ParrySlowRate : S->PerfectDodgeSlowRate;
        TestEqual(TEXT("Defense enters slow motion"),E.Sample(0.f),E.Rate);
        TestEqual(TEXT("Slow motion lasts through the hold"),E.Sample(E.Stop+E.Hold*.99f),E.Rate);
        TestTrue(TEXT("Release reaches half strength at midpoint"),
            FMath::IsNearlyEqual(E.Sample(E.Duration()-.5f*E.Release),.5f*(E.Rate+1.f),.0001f));
        TestEqual(TEXT("Late confirmation cannot restart slow motion"),E.Sample(E.Duration()+.1f),1.f);
        for (float Age : {0.f,.12f,.5f,.9f})
        {
            float Lost = 0.f;
            for (float T=Age; T<E.Duration(); T+=.001f) Lost+=.001f*(1.f-(T<E.Stop ? .001f : E.Sample(T)));
            TestTrue(TEXT("Buffer extension covers remaining lost simulation time"),
                FMath::IsNearlyEqual(E.RemainingDelay(Age),Lost,.002f));
        }
    }
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelCombatTimeLeaseTest, "REEL.Camera.TimeLeaseRestoration",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelCombatTimeLeaseTest::RunTest(const FString&)
{
    // An editor-only scratch world: no BeginPlay, gameplay session or PIE.
    UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
    auto* Actor = World->SpawnActor<AActor>();
    auto* Time = World->GetSubsystem<UReelCombatTimeSubsystem>();
    if (!TestNotNull(TEXT("Editor scratch world initialized its subsystem"), Time)) { World->DestroyWorld(false); return false; }
    Actor->CustomTimeDilation = .8f;
    Time->Pulse(Actor, TEXT("Vision"), .2f, 10.f);
    Time->Tick(0.f);
    TestTrue(TEXT("Lease composes with existing rate"), FMath::IsNearlyEqual(Actor->CustomTimeDilation, .16f, 1.e-6f));
    Time->Pulse(Actor, TEXT("Hit"), .01f, 10.f);
    Time->Tick(0.f);
    TestTrue(TEXT("Stronger overlapping halt wins"), FMath::IsNearlyEqual(Actor->CustomTimeDilation, .008f, 1.e-6f));
    Time->Pulse(Actor, TEXT("Hit"), 1.f, 0.f);
    Time->Tick(0.f);
    TestTrue(TEXT("Removing halt retains remaining vision"), FMath::IsNearlyEqual(Actor->CustomTimeDilation, .16f, 1.e-6f));
    Time->Pulse(Actor, TEXT("Vision"), 1.f, 0.f);
    Time->Tick(0.f);
    TestTrue(TEXT("Last release restores independent original rate"), FMath::IsNearlyEqual(Actor->CustomTimeDilation, .8f, 1.e-6f));
    Time->Pulse(Actor, TEXT("Vision"), .2f, 10.f);
    Time->Tick(0.f);
    Actor->CustomTimeDilation = .6f;
    Time->Tick(0.f);
    TestTrue(TEXT("External absolute rate becomes new baseline"), FMath::IsNearlyEqual(Actor->CustomTimeDilation, .12f, 1.e-6f));
    Time->RestoreAll();
    TestTrue(TEXT("World cleanup preserves the external baseline"), FMath::IsNearlyEqual(Actor->CustomTimeDilation, .6f, 1.e-6f));
    Time->Pulse(Actor,TEXT("ExtremeVision"),.2f,2.5f);
    auto* Bullet=World->SpawnActor<AReelEnemyProjectile>();
    auto* Unrelated=World->SpawnActor<AActor>();
    Time->Tick(0.f);
    TestTrue(TEXT("Evasive vision covers projectiles spawned during its lease"),FMath::IsNearlyEqual(Bullet->CustomTimeDilation,.2f));
    TestEqual(TEXT("Evasive vision does not slow unrelated actors/UI"),Unrelated->CustomTimeDilation,1.f);
    Time->Pulse(Actor,TEXT("ExtremeVision"),1.f,0.f); Time->Tick(0.f);
    TestEqual(TEXT("Hostile projectile rate is restored after vision"),Bullet->CustomTimeDilation,1.f);
    World->DestroyWorld(false);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelCombatFeedbackTest, "REEL.Camera.CombatFeedbackLifetime",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelCombatFeedbackTest::RunTest(const FString&)
{
    TestEqual(TEXT("Feedback begins neutral"), UReelCombatFeedbackComponent::Envelope(0,.25,.5,1.5), 0.f);
    TestEqual(TEXT("Parry holds at source blend boundary"), UReelCombatFeedbackComponent::Envelope(.25,.25,.5,1.5), 1.f);
    TestEqual(TEXT("Expired parry cannot leave a lens override"), UReelCombatFeedbackComponent::Envelope(3,.25,.5,1.5), 0.f);
    TestTrue(TEXT("Selection reaches source rate independently of actor scale"), FMath::IsNearlyEqual(UReelCombatTimeSubsystem::BlendRate(1.f,.015f,.375f,.375f), .015f));
    TestEqual(TEXT("Selection releases completely"), UReelCombatTimeSubsystem::BlendRate(.015f,1.f,.375f,.375f), 1.f);
    const float H = FReelCameraSelectionLensRuntime::VerticalToHorizontal(60,16.f/9.f);
    TestTrue(TEXT("Source vertical FOV is converted before lens arbitration"), FMath::IsNearlyEqual(H,91.4928f,.01f));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelParryPresentationLifetimeTest, "REEL.Camera.ParryPresentationLifetime",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelParryPresentationLifetimeTest::RunTest(const FString&)
{
    const auto& Settings = *GetDefault<UReelCombatCameraSettings>();
    FReelParryPresentationRuntime Runtime;
    TestEqual(TEXT("An unused parry cannot change the shot"), Runtime.Sample(20., Settings).Shot, 0.f);
    TestEqual(TEXT("An unused parry cannot blur the view"), Runtime.Sample(20., Settings).Blur, 0.f);
    Runtime.Start(20.);
    const auto Impact = Runtime.Sample(20.1, Settings);
    TestTrue(TEXT("A 100 ms render hitch still leaves visible parry framing"), Impact.Shot > .5f);
    TestTrue(TEXT("A 100 ms render hitch does not consume all parry blur"), Impact.Blur > 0.f);
    TestTrue(TEXT("The close-range handoff cannot blend away the impact shot"), Impact.bSuppressHandoff);
    const auto Held = Runtime.Sample(20. + Settings.ParryHitStop + Settings.ParrySlowHold*.90, Settings);
    TestTrue(TEXT("The slow pose remains tilted and sharp after the impact"),
        Held.Shot>.99f && Held.Slow>.99f && Held.Blur==0.f && FMath::IsNearlyEqual(Held.Roll,Settings.ParryShotRoll));
    TestTrue(TEXT("The blur clears during the first third of slow motion"),
        Runtime.Sample(20.2,Settings).Blur==0.f && Runtime.Sample(20.2,Settings).Slow>.99f);
    const auto Restored = Runtime.Sample(20. + Settings.ParryHitStop + Settings.ParrySlowHold +
        Settings.DefenseSlowRelease + .01, Settings);
    TestEqual(TEXT("Slow cue releases with the defense clock"),Restored.Slow,0.f);

    const double ExpiredAt = 20. + Settings.ParryBlendIn + Settings.ParryHold + Settings.ParryBlendOut + 1.;
    const auto Expired = Runtime.Sample(ExpiredAt, Settings);
    TestEqual(TEXT("Shot releases after its own presentation lifetime"), Expired.Shot, 0.f);
    TestEqual(TEXT("Blur releases after its own presentation lifetime"), Expired.Blur, 0.f);
    TestFalse(TEXT("Expired parry releases handoff priority"), Expired.bSuppressHandoff);
    TestTrue(TEXT("Expired parry leaves no camera shake"),
        FMath::IsNearlyZero(Expired.Pitch) && FMath::IsNearlyZero(Expired.Yaw) &&
        FMath::IsNearlyZero(Expired.Roll) && FMath::IsNearlyZero(Expired.Lateral));

    Runtime.Start(ExpiredAt);
    TestTrue(TEXT("A subsequent parry starts a fresh visible impact"), Runtime.Sample(ExpiredAt + .1, Settings).Blur > 0.f);
    Runtime.Reset();
    const auto Cleared = Runtime.Sample(ExpiredAt + .11, Settings);
    TestEqual(TEXT("Travel/reset clears active parry framing"), Cleared.Shot, 0.f);
    TestEqual(TEXT("Travel/reset clears active parry blur"), Cleared.Blur, 0.f);
    TestFalse(TEXT("Travel/reset clears handoff suppression"), Cleared.bSuppressHandoff);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelParryLookProtectionTest, "REEL.Camera.ParryLookProtection",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelParryLookProtectionTest::RunTest(const FString&)
{
    const auto& Settings = *GetDefault<UReelCombatCameraSettings>();
    FReelParryPresentationRuntime Runtime;
    Runtime.Start(30.);
    const double ProtectedTime = 30. + Settings.ParryBlendIn + Settings.ParryHold * .5;
    const float BeforeLook = Runtime.Sample(ProtectedTime, Settings).Shot;
    Runtime.NotifyLook(.25f, ProtectedTime, Settings);
    Runtime.NotifyLook(25.f, ProtectedTime, Settings);
    TestEqual(TEXT("Impact framing survives mouse motion during its protected contact beat"),
        Runtime.Sample(ProtectedTime, Settings).Shot, BeforeLook);

    const double ReleasedTime = 30. + Settings.ParryBlendIn + Settings.ParryHold + .01;
    const float BeforeJitter = Runtime.Sample(ReleasedTime, Settings).Shot;
    Runtime.NotifyLook(.1f, ReleasedTime, Settings);
    TestEqual(TEXT("Protected input is not banked to cancel the next frame"),
        Runtime.Sample(ReleasedTime, Settings).Shot, BeforeJitter);
    Runtime.NotifyLook(100.f, ReleasedTime, Settings);
    TestTrue(TEXT("Deliberate mouse control blends out instead of snapping off"),
        Runtime.Sample(ReleasedTime + .01, Settings).Shot > 0.f);
    TestEqual(TEXT("Deliberate mouse control regains the view promptly"),
        Runtime.Sample(ReleasedTime + .15, Settings).Shot, 0.f);
    TestFalse(TEXT("User-controlled view no longer suppresses future handoffs"),
        Runtime.Sample(ReleasedTime + .15, Settings).bSuppressHandoff);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelParryCadenceTest, "REEL.Camera.ParryRenderCadence",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelParryCadenceTest::RunTest(const FString&)
{
    const auto& Settings = *GetDefault<UReelCombatCameraSettings>();
    for (const int32 Rate : {30, 60, 120})
    {
        FReelParryPresentationRuntime Runtime;
        Runtime.Start(50.);
        float MaximumRotation = 0.f;
        int32 VisibleBlurFrames = 0;
        for (int32 Frame = 1; Frame <= Rate; ++Frame)
        {
            const auto Sample = Runtime.Sample(50. + double(Frame) / Rate, Settings);
            MaximumRotation = FMath::Max(MaximumRotation,
                FMath::Abs(Sample.Pitch) + FMath::Abs(Sample.Yaw) + FMath::Abs(Sample.Roll));
            if (Sample.Blur > 0.f) ++VisibleBlurFrames;
        }
        TestTrue(FString::Printf(TEXT("%d Hz samples retain a visible rotational impact"), Rate), MaximumRotation > .25f);
        TestTrue(FString::Printf(TEXT("%d Hz samples retain blur across multiple frames"), Rate), VisibleBlurFrames >= 3);
    }
    return true;
}
#endif
