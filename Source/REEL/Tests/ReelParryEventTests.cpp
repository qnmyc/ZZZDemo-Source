#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "PartyCombat/ReelPartyTags.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelParryEventRoutingTest, "REEL.Party.ParryEventRouting",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReelParryEventRoutingTest::RunTest(const FString&)
{
    const FGameplayTag AttackerNotice = ReelPartyTags::Event_AttackParried;
    const FGameplayTag DefenderResolution = ReelTags::Event_Parried;
    TestTrue(TEXT("Party attacker notification is registered"), AttackerNotice.IsValid());
    TestTrue(TEXT("Generic defender resolution remains registered"), DefenderResolution.IsValid());
    TestFalse(TEXT("Opposite event recipients cannot share a tag"), AttackerNotice == DefenderResolution);
    TestFalse(TEXT("Party notice cannot match the defender's event hierarchy"),
        AttackerNotice.MatchesTag(DefenderResolution));

    // Exercise GAS's actual callback dispatch. OnResolution listens to the
    // generic defender event; sending the attacker notice there would stun
    // the assisting character and synchronously cancel its Counter ability.
    auto* ASC = NewObject<UAbilitySystemComponent>();
    int32 AttackerCalls = 0;
    int32 DefenderCalls = 0;
    ASC->GenericGameplayEventCallbacks.FindOrAdd(AttackerNotice).AddLambda(
        [&AttackerCalls](const FGameplayEventData*) { ++AttackerCalls; });
    ASC->GenericGameplayEventCallbacks.FindOrAdd(DefenderResolution).AddLambda(
        [&DefenderCalls](const FGameplayEventData*) { ++DefenderCalls; });

    FGameplayEventData Notice;
    Notice.EventTag = AttackerNotice;
    ASC->HandleGameplayEvent(Notice.EventTag, &Notice);
    TestEqual(TEXT("Confirmed assist reaches the attacker-specific listener"), AttackerCalls, 1);
    TestEqual(TEXT("Confirmed assist never invokes the self-stunning generic route"), DefenderCalls, 0);

    Notice.EventTag = DefenderResolution;
    ASC->HandleGameplayEvent(Notice.EventTag, &Notice);
    TestEqual(TEXT("Generic blocking/parrying still reaches its original listener"), DefenderCalls, 1);
    TestEqual(TEXT("Generic resolution does not notify a party attacker twice"), AttackerCalls, 1);
    ASC->GenericGameplayEventCallbacks.Reset();
    return true;
}
#endif
