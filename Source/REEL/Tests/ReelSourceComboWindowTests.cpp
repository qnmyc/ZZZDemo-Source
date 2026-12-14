#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "Camera/ReelCombatTimeSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelParryInputWindowTest, "REEL.Party.ParryInputWindow",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReelParryInputWindowTest::RunTest(const FString&)
{
    FReelPartyActionStep Step;
    Step.bUseExplicitCancelWindows = true;
    Step.AutoAdvanceTime = .45833f;
    Step.SourceRecoveryEndTime = 40.f / 60.f;
    Step.PlayRate = 1.f;
    FReelDefenseTime Defense;
    Defense.Stop = .08f;
    Defense.Hold = .9f;
    Defense.Rate = .24f;
    Defense.Release = .25f;
    const float Delay = Defense.RemainingDelay(0.f);
    for (const auto Kind : {EReelPartyAction::AssistFollowUp, EReelPartyAction::Special, EReelPartyAction::SpecialEX})
    {
        auto& Window = Step.CancelWindows.AddDefaulted_GetRef();
        Window.Action = Kind;
        Window.FromTime = Kind == EReelPartyAction::AssistFollowUp ? 10.f/60.f : 20.f/60.f;
        Window.UntilTime = Step.SourceRecoveryEndTime;
        const float Lifetime = Step.ParryBufferSeconds(Kind, 0.f, .25f, Delay);
        TestTrue(TEXT("Press at contact survives slow motion through its own opening"), Lifetime > Window.FromTime + Delay);
        TestTrue(TEXT("Press is not held through an unrelated recovery tail"), Lifetime < Step.SourceRecoveryEndTime + Delay);
        TestEqual(TEXT("Expired opening does not extend buffering"), Step.ParryBufferSeconds(Kind, .7f, .25f, Delay), .25f);
    }
    TestEqual(TEXT("Unrelated inputs keep the configured lifetime"),
        Step.ParryBufferSeconds(EReelPartyAction::Dodge, 0.f, .25f, Delay), .25f);
    Step.CancelWindows.Reset();
    TestEqual(TEXT("Missing transition cannot extend the queue"),
        Step.ParryBufferSeconds(EReelPartyAction::Special, 0.f, .25f, Delay), .25f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelSourceComboWindowTest, "REEL.Party.SourceComboWindow",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReelSourceComboWindowTest::RunTest(const FString& Parameters)
{
    FReelPartyActionStep Step;
    Step.bUseSourceTiming = true;
    Step.SourceComboOpenTime = .45f;
    Step.SourceComboCloseTime = Step.SourceRecoveryEndTime = .95f;
    TestFalse(TEXT("Ruby cannot advance before source .45 s"), Step.CanAcceptComboInput(.44f, .9f));
    TestTrue(TEXT("Ruby advances at .45 s while the 1.67 s clip is still early"), Step.CanAcceptComboInput(.45f, .27f));
    TestTrue(TEXT("Ruby accepts throughout the live window"), Step.CanAcceptComboInput(.94f, .56f));
    TestFalse(TEXT("Completion must not reopen a closed window"), Step.CanAcceptComboInput(.95f, .57f));

    Step.SourceComboOpenTime = .25f;
    Step.SourceComboCloseTime = Step.SourceRecoveryEndTime = .4f;
    TestTrue(TEXT("Blake advances at source .25 s, not clip completion"), Step.CanAcceptComboInput(.25f, .2f));
    TestFalse(TEXT("Source window is half open"), Step.CanAcceptComboInput(.4f, .3f));

    // A zero-width window cannot create an unauthored combo extension at completion.
    Step.SourceComboOpenTime = Step.SourceComboCloseTime = Step.SourceRecoveryEndTime = .55f;
    TestFalse(TEXT("Zero-width source window never opens during recovery"), Step.CanAcceptComboInput(.54f, .9f));
    TestFalse(TEXT("Zero-width window is not a normal combo window"), Step.CanAcceptComboInput(.55f, 1.f));
    TestFalse(TEXT("Completion cannot manufacture a new input window"), Step.CanAcceptComboInput(.55f, .8f));
    TestFalse(TEXT("Crossing completion cannot manufacture a new input window"), Step.CanAcceptComboInput(.57f, .8f));

    Step.bUseSourceTiming = false;
    Step.ComboStart = .6f;
    Step.ComboEnd = .9f;
    TestFalse(TEXT("Legacy phases retain their authored progress window"), Step.CanAcceptComboInput(.55f, .5f));
    TestTrue(TEXT("Legacy progress window is independent of source seconds"), Step.CanAcceptComboInput(.1f, .7f));
    return true;
}
#endif
