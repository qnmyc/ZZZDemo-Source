#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "PartyCombat/ReelPartyCombatData.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelSourceHitScheduleTest, "REEL.Party.SourceHitSchedule",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReelSourceHitScheduleTest::RunTest(const FString& Parameters)
{
    FReelPartyActionStep Step;
    FReelPartyHitEvent First,Second,Third;
    First.Time=12.f/60.f;Second.Time=14.f/60.f;Third.Time=14.f/60.f;
    Step.HitEvents={First,Second,Third};
    TestTrue(TEXT("Melee events use the source schedule"),Step.UsesShotSchedule());
    TestEqual(TEXT("Same-frame events remain separate hits"),Step.GetShotCount(),3);
    int32 Next=0;
    const float LowFrameRateClock=.25f;
    while(Next<Step.GetShotCount() && LowFrameRateClock>=Step.GetShotTime(Next))++Next;
    TestEqual(TEXT("A late clock settles every crossed event exactly once"),Next,3);
    while(Next<Step.GetShotCount() && .3f>=Step.GetShotTime(Next))++Next;
    TestEqual(TEXT("A later clock does not repeat previous hits"),Next,3);

    FReelAttackRange Sector;
    Sector.Shape=EReelAttackShape::Sector;Sector.Radius=200.f;Sector.Height=160.f;Sector.FanAngle=90.f;
    TestTrue(TEXT("Source sector is valid"),Sector.HasValidGeometry());
    TestTrue(TEXT("Forward capsule intersects sector"),Sector.ContainsSectorVolume(FVector(170.f,0.f,0.f),30.f,80.f));
    TestFalse(TEXT("Behind caster is outside a forward sector"),Sector.ContainsSectorVolume(FVector(-170.f,0.f,0.f),30.f,80.f));
    TestFalse(TEXT("Far above is outside sector height"),Sector.ContainsSectorVolume(FVector(100.f,0.f,180.f),30.f,80.f));
    TestTrue(TEXT("Capsule radius counts at the outer boundary"),Sector.ContainsSectorVolume(FVector(225.f,0.f,0.f),30.f,80.f));
    TestFalse(TEXT("Outside radius plus capsule is excluded"),Sector.ContainsSectorVolume(FVector(231.f,0.f,0.f),30.f,80.f));
    Sector.Shape=EReelAttackShape::Box;Sector.BoxExtent=FVector(100.f,40.f,80.f);Sector.Radius=0.f;
    TestTrue(TEXT("Box geometry does not require a sphere radius"),Sector.HasValidGeometry());
    FReelPhaseInputBranch Perfect;
    Perfect.Signal=EReelPhaseInputSignal::Pressed;Perfect.FromTime=41.f/60.f;Perfect.UntilTime=62.f/60.f;
    TestFalse(TEXT("Perfect press branch cannot start one frame early"),Perfect.Matches(40.f/60.f,true,false));
    TestTrue(TEXT("Perfect press branch opens at the authored frame"),Perfect.Matches(41.f/60.f,true,false));
    TestFalse(TEXT("Expired press is not a held signal"),Perfect.Matches(42.f/60.f,false,true));
    Perfect.Signal=EReelPhaseInputSignal::Held;Perfect.FromTime=40.f/60.f;
    TestTrue(TEXT("Held branch accepts sustained input at its own frame"),Perfect.Matches(40.f/60.f,false,true));
    TestFalse(TEXT("Released input cannot take a held branch"),Perfect.Matches(40.f/60.f,true,false));
    Perfect.Signal=EReelPhaseInputSignal::Released;
    TestTrue(TEXT("Released input takes its authored recovery branch"),Perfect.Matches(40.f/60.f,false,false));
    TestFalse(TEXT("Branch close is exclusive"),Perfect.Matches(62.f/60.f,false,false));
    Perfect.Signal=EReelPhaseInputSignal::Always;
    Perfect.HeldGate=EReelPhaseInputGate::Forbidden;
    Perfect.RecentClickGate=EReelPhaseInputGate::Forbidden;
    TestFalse(TEXT("Ellen keeps spinning after a recent tap even when released"),Perfect.Matches(.8f,false,false,true));
    TestFalse(TEXT("Ellen keeps spinning while held after the click expires"),Perfect.Matches(.8f,false,true,false));
    TestTrue(TEXT("Ellen recovery needs both release and expired click"),Perfect.Matches(.8f,false,false,false));
    FReelAttackRange Wave;
    Wave.Shape=EReelAttackShape::Sector;Wave.Height=150.f;Wave.RadiusKeys={FVector2D(1.,0.),FVector2D(1.1,600.)};
    TestTrue(TEXT("Zero-start wave retains valid animated geometry"),Wave.HasValidGeometry());
    TestTrue(TEXT("Wave radius follows source time"),FMath::IsNearlyEqual(Wave.AtTime(1.05f).Radius,300.f,.001f));
    TestFalse(TEXT("Wave has not reached a distant victim"),Wave.AtTime(1.025f).ContainsSectorVolume(FVector(300.,0.,0.),30.f,80.f));
    TestTrue(TEXT("Expanded wave reaches the same victim"),Wave.AtTime(1.075f).ContainsSectorVolume(FVector(300.,0.,0.),30.f,80.f));
    return true;
}
#endif
