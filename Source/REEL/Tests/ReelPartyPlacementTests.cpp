#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "PartyCombat/ReelPartyPlacement.h"
#include "AI/ReelRWBYBehaviorData.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelPartyPlacementTest, "REEL.Party.SwitchPlacement",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReelPartyPlacementTest::RunTest(const FString& Parameters)
{
    FTransform Position(FRotator(0, 70, 0), FVector(400, -120, 96));
    const FVector Start = Position.GetLocation();
    for (int32 Index = 0; Index < 100; ++Index)
    {
        const float PreviousHalf = Index % 2 ? 110.f : 96.f;
        const float NextHalf = Index % 2 ? 96.f : 110.f;
        TestTrue(TEXT("Repeated switches find the existing footprint"),
            FReelPartyPlacement::Find(Position, PreviousHalf, NextHalf, 42.f,
                [](FVector&) { return true; }, Position));
        TestEqual(TEXT("Capsule bottom remains on the same ground"), Position.GetLocation().Z - NextHalf, 0.);
    }
    TestTrue(TEXT("100 switches do not move the player sideways or vertically"), Position.GetLocation().Equals(Start));

    int32 Attempts = 0;
    const FTransform Before = Position;
    TestFalse(TEXT("No valid floor or blocked capsule rejects the switch"),
        FReelPartyPlacement::Find(Position, 96.f, 96.f, 42.f, [&](FVector& Point)
        {
            ++Attempts;
            TestTrue(TEXT("Fallback stays within two capsule radii"), FVector::Dist2D(Point, Start) <= 84.001);
            return false;
        }, Position));
    TestEqual(TEXT("Search terminates after bounded candidates"), Attempts, 17);
    TestTrue(TEXT("Failure preserves original transform"), Position.Equals(Before));
    TestTrue(TEXT("Valid nearby point may adjust to ground"),
        FReelPartyPlacement::Find(Position, 96.f, 96.f, 42.f, [&](FVector& Point)
        {
            if (FVector::Dist2D(Point, Start) < 20.) return false;
            Point.Z = 100.;
            return true;
        }, Position));
    TestEqual(TEXT("Validated ground height is retained"), Position.GetLocation().Z, 100.);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelEnemyParryWindowTest, "REEL.AI.SourceParryWindow",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReelEnemyParryWindowTest::RunTest(const FString& Parameters)
{
    FReelEnemyActionPhase Phase;
    TestFalse(TEXT("Unconfigured enemy attacks are not counterable"), Phase.IsParryWindowOpen(0.f));
    Phase.ParryWindow = FVector2D(.4, .9);
    TestFalse(TEXT("Telegraph preceding source flag is not a parry window"), Phase.IsParryWindowOpen(.39f));
    TestTrue(TEXT("Window opens at source flag time"), Phase.IsParryWindowOpen(.4f));
    TestTrue(TEXT("Window remains open before source close"), Phase.IsParryWindowOpen(.89f));
    TestFalse(TEXT("Source flag closes before hit processing"), Phase.IsParryWindowOpen(.9f));
    TestFalse(TEXT("Recovery does not reopen the window"), Phase.IsParryWindowOpen(1.2f));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelRearEntryPlacementTest, "REEL.Party.CameraRelativeEntryPlacement",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelRearEntryPlacementTest::RunTest(const FString&)
{
    const FVector Anchor(1000, 500, 96);
    FVector Entry;
    TestTrue(TEXT("A 90-degree view places entry behind the camera's horizontal direction"),
        FReelPartyPlacement::FindBehind(Anchor, 90.f, 600.f, 42.f,
            [](FVector&) { return true; }, Entry));
    TestTrue(TEXT("View yaw gives negative Y, without changing elevation"), Entry.Equals(FVector(1000,-100,96), .001));

    int32 Attempts = 0;
    TestTrue(TEXT("An obstructed rear segment can shorten without moving the destination"),
        FReelPartyPlacement::FindBehind(Anchor, 0.f, 600.f, 42.f, [&](FVector& Point)
        {
            ++Attempts;
            return Point.X >= 600. && FMath::IsNearlyEqual(Point.Y, Anchor.Y);
        }, Entry));
    TestTrue(TEXT("Shortened travel remains behind the original footprint"), Entry.Equals(FVector(604,500,96), .001));
    TestEqual(TEXT("Full-length alternatives were checked before shortening"), Attempts, 4);
    for (int32 Switch = 0; Switch < 100; ++Switch)
    {
        TestTrue(TEXT("Every switch uses the destination, never the previous rear spawn"),
            FReelPartyPlacement::FindBehind(Anchor, 0.f, 600.f, 42.f,
                [](FVector&) { return true; }, Entry));
        TestTrue(TEXT("Repeated entry does not accumulate displacement"), Entry.Equals(FVector(400,500,96), .001));
    }
    const FVector Before = Entry;
    Attempts = 0;
    TestFalse(TEXT("No floor or a blocked path rejects the presentation offset"),
        FReelPartyPlacement::FindBehind(Anchor, 0.f, 600.f, 42.f,
            [&](FVector&) { ++Attempts; return false; }, Entry));
    TestEqual(TEXT("Blocked search is bounded"), Attempts, 9);
    TestTrue(TEXT("Failure preserves caller's safe fallback"), Entry.Equals(Before));
    TestFalse(TEXT("Disabled rear entry does not invoke collision checks"),
        FReelPartyPlacement::FindBehind(Anchor, 0.f, 0.f, 42.f,
            [&](FVector&) { ++Attempts; return true; }, Entry));
    TestEqual(TEXT("Invalid configuration does no collision work"), Attempts, 9);
    TestTrue(TEXT("Rear-side entry avoids crossing the camera axis"),
        FReelPartyPlacement::FindBehind(Anchor,0.f,600.f,42.f,[](FVector&){return true;},Entry,true));
    const FVector AtLens=FMath::Lerp(Anchor,Entry,375.f/600.f);
    TestTrue(TEXT("Incoming body clears the normal lens position"),FMath::Abs(AtLens.Y-Anchor.Y)>140.f);
    return true;
}
#endif
