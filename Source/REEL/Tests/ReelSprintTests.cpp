#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "PartyCombat/ReelSprintState.h"
#include "PartyCombat/ReelPartyActionMotion.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelActionRecovery.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelSprintTransitionTest, "REEL.Party.SprintTransition",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReelSprintTransitionTest::RunTest(const FString& Parameters)
{
    for (float Yaw : {-180.f,-90.f,0.f,90.f,179.f})
        for (bool Moving : {false,true})
        {
            float Heading=0.f;
            bool bDecoded=false;
            TestTrue(TEXT("Dodge input decodes"),FReelDodgeIntent::Decode(FReelDodgeIntent::Encode(Yaw,Moving),Heading,bDecoded));
            TestTrue(TEXT("Prediction and authority agree on dodge direction and phase"),
                Moving==bDecoded && FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw,Heading))<.01f);
        }
    float Heading=0.f;
    bool bMoving=false;
    TestFalse(TEXT("Invalid input cannot select a heading"),FReelDodgeIntent::Decode(550.f,Heading,bMoving));
    FReelSprintState State;
    const auto* Defaults = GetDefault<AReelPartyCharacter>();
    TestEqual(TEXT("Base roster delay follows both decoded Player_Default versions"), Defaults->SprintRunSeconds, 2.f);
    TestEqual(TEXT("Sprint increases movement speed by twenty percent"), Defaults->SprintSpeedMultiplier, 1.2f);
    State.Advance(1.99f, true, false, Defaults->SprintRunSeconds);
    TestFalse(TEXT("Source two-second delay does not activate early"), State.bSprinting);
    State.Advance(.02f, true, false, Defaults->SprintRunSeconds);
    TestTrue(TEXT("Source delay activates after two seconds of running"), State.bSprinting);
    State.ArmFromDodge(true);
    TestTrue(TEXT("Root motion release cannot erase held dodge sprint intent at zero velocity"), State.HasRunningIntent(true, 0.f));
    TestFalse(TEXT("Pending sprint still requires held movement"), State.HasRunningIntent(false, 0.f));
    TestTrue(TEXT("Gameplay release does not discard Ruby dodge animation"), FReelActionRecovery::IsDodgeTailPending(.3f, .8333333f));
    TestTrue(TEXT("Blake short gameplay recovery preserves visual dodge"), FReelActionRecovery::IsDodgeTailPending(.15f, .75f));
    TestFalse(TEXT("Final visual blend can join sprint without an idle wait"), FReelActionRecovery::IsDodgeTailPending(.72f, .8333333f));
    TestTrue(TEXT("Moving dodge preserves motion until its authored exit"), FReelActionRecovery::IsDodgeTailPending(.3f, 3.8f, 22.f/60.f));
    TestFalse(TEXT("Source moving exit skips the long standing tail"), FReelActionRecovery::IsDodgeTailPending(.4f, 3.8f, 22.f/60.f));
    for (int32 Frame = 0; Frame < 90; ++Frame) State.Advance(1.f/60.f, true, true, 1.f);
    TestFalse(TEXT("Movement held through a long dodge cannot truncate its tail"), State.bSprinting);
    TestTrue(TEXT("The forward dodge request survives its remaining animation"), State.bPendingFromDodge);
    State.Advance(1.f/60.f, true, false, 1.f);
    TestTrue(TEXT("Forward dodge enters sprint on the first eligible step after its tail"), State.bSprinting);
    State.Advance(.1f, false, false, 1.f);
    TestFalse(TEXT("Releasing movement resets sprint"), State.bSprinting);
    State.ArmFromDodge(false);
    State.Advance(.99f, true, false, 1.f);
    TestFalse(TEXT("Side/back dodge still needs continuous running"), State.bSprinting);
    State.Advance(.02f, true, false, 1.f);
    TestTrue(TEXT("Continuous running crosses the configured threshold"), State.bSprinting);
    State.Reset();
    State.Advance(.7f, true, false, 1.f);
    State.Advance(.01f, false, false, 1.f);
    State.Advance(.7f, true, false, 1.f);
    TestFalse(TEXT("Separate short runs cannot accumulate into sprint"), State.bSprinting);
    State.ArmFromDodge(true);
    State.Reset();
    State.Advance(.01f, true, false, 1.f);
    TestFalse(TEXT("New actions or possession release clear the pending dodge request"), State.bSprinting);
    return true;
}
#endif
