#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Combat/ReelTargetingComponent.h"
#include "Character/ReelEnemyCharacter.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "PartyCombat/ReelPartyTags.h"
#include "PartyCombat/ReelSourceTargetingRuntime.h"
#include "AbilitySystemComponent.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelSourceTargetingTest, "REEL.Combat.SourceTargeting",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReelSourceTargetingTest::RunTest(const FString&)
{
    auto* Profile=NewObject<UReelTargetingProfile>();
    Profile->DistanceWeight={FVector2D(0,2),FVector2D(1,0)};
    Profile->FacingWeight={FVector2D(0,.5),FVector2D(1,0)};
    Profile->CameraWeight={FVector2D(0,0),FVector2D(1,0)};
    Profile->OffscreenWeight=.5f;
    Profile->StunBonus=.5f;
    TestEqual(TEXT("Ordinary offscreen candidate retains source penalty"),Profile->EvaluateScore(.5f,0,0,true,false),.75f);
    TestEqual(TEXT("Source exempts a stunned offscreen candidate from penalty"),Profile->EvaluateScore(.5f,0,0,true,true),2.f);
    Profile->bApplyOffscreenWeightToStunned=true;
    TestEqual(TEXT("An explicit profile opt-in restores the stunned penalty"),Profile->EvaluateScore(.5f,0,0,true,true),1.f);
    Profile->bApplyOffscreenWeightToStunned=false;

    // No BeginPlay or PIE: exercise the actual selector and manual entry path.
    UWorld* World=UWorld::CreateWorld(EWorldType::Editor,false);
    auto* Owner=World->SpawnActor<ACharacter>();
    auto* Near=World->SpawnActor<AReelEnemyCharacter>();
    auto* Far=World->SpawnActor<AReelEnemyCharacter>();
    if(!Owner || !Near || !Far){World->DestroyWorld(false);return false;}
    Owner->SetActorEnableCollision(false);
    Near->SetActorEnableCollision(false);
    Far->SetActorEnableCollision(false);
    Near->SetActorLocation(FVector(200,0,0));
    Far->SetActorLocation(FVector(1000,0,0));
    auto* Targeting=NewObject<UReelTargetingComponent>(Owner);
    Targeting->RegisterComponent();
    Targeting->DefaultProfile=Targeting->ManualProfile=Targeting->ManualDeadTargetProfile=Profile;
    Profile->bPreferManual=false;
    Profile->bPreferPrevious=true;
    TestTrue(TEXT("Forced selection still respects the same-target profile"),Targeting->SelectCombatTarget(Profile,Far,true)==Far);
    Profile->bPreferPrevious=false;
    TestTrue(TEXT("A default profile can select a better candidate"),Targeting->SelectCombatTarget(Profile,Far,true)==Near);

    // Exercise the gameplay tag -> selector -> score connection. Calling
    // EvaluateScore(true) alone cannot catch a wrong gameplay-tag mapping.
    Far->SetActorLocation(FVector(600,0,0));
    TestTrue(TEXT("Before daze the nearer enemy wins"),Targeting->SelectCombatTarget(Profile,nullptr)==Near);
    Far->GetAbilitySystemComponent()->AddLooseGameplayTag(ReelPartyTags::State_Dazed);
    TestTrue(TEXT("Actual ZZZ State_Dazed grants the source target-selection bonus"),Targeting->SelectCombatTarget(Profile,nullptr)==Far);
    Far->SetActorLocation(FVector(150,260,0));
    TestTrue(TEXT("Actual ZZZ State_Dazed exempts an offscreen enemy from the penalty"),Targeting->SelectCombatTarget(Profile,nullptr)==Far);
    Profile->bApplyOffscreenWeightToStunned=true;
    TestTrue(TEXT("Enabling the source daze penalty changes the selected enemy"),Targeting->SelectCombatTarget(Profile,nullptr)==Near);
    Profile->bApplyOffscreenWeightToStunned=false;
    Far->GetAbilitySystemComponent()->RemoveLooseGameplayTag(ReelPartyTags::State_Dazed);
    TestTrue(TEXT("Leaving daze restores normal offscreen selection"),Targeting->SelectCombatTarget(Profile,nullptr)==Near);
    Far->SetActorLocation(FVector(600,0,0));
    Far->GetAbilitySystemComponent()->AddLooseGameplayTag(ReelTags::State_Stunned);
    TestTrue(TEXT("Legacy REEL stun remains compatible with target selection"),Targeting->SelectCombatTarget(Profile,nullptr)==Far);
    Far->GetAbilitySystemComponent()->RemoveLooseGameplayTag(ReelTags::State_Stunned);
    Far->SetActorLocation(FVector(1000,0,0));

    Far->GetAbilitySystemComponent()->AddLooseGameplayTag(ReelTags::State_Dead);
    Profile->bPreferPrevious=true;
    TestTrue(TEXT("Previous preference does not retain dead actors"),Targeting->SelectCombatTarget(Profile,Far,true)==Near);
    Far->GetAbilitySystemComponent()->RemoveLooseGameplayTag(ReelTags::State_Dead);
    Profile->bPreferPrevious=false;

    // Invert this test profile's curve so the manual path must honor it, rather
    // than accidentally passing by choosing the nearest actor with its old rule.
    Profile->DistanceWeight={FVector2D(0,0),FVector2D(1,2)};
    Targeting->ToggleLock();
    TestTrue(TEXT("Manual entry executes its configured profile"),Targeting->GetTarget()==Far);
    Profile->bPreferManual=true;
    TestTrue(TEXT("Manual preference remains effective during a forced attack selection"),Targeting->SelectCombatTarget(Profile,Near,true)==Far);
    Profile->bPreferManual=false;
    Targeting->ToggleLock();
    TestTrue(TEXT("Source toggle cooldown suppresses a duplicate same-frame press"),Targeting->GetTarget()==Far);
    Far->GetAbilitySystemComponent()->AddLooseGameplayTag(ReelTags::State_Dead);
    static_cast<UActorComponent*>(Targeting)->TickComponent(0,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Dead manual target reacquires through the source dead-target profile"),Targeting->GetTarget()==Near);
    TestTrue(TEXT("Missing source rotation metadata is not a zero-speed instruction"),FReelTargetingWindow().SourceRotateSpeedRatio<0.f);
    World->DestroyWorld(false);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelSourceTargetingWindowTest,"REEL.Combat.SourceTargetingWindows",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelSourceTargetingWindowTest::RunTest(const FString&)
{
    auto* Profile=NewObject<UReelTargetingProfile>();
    FReelTargetingWindow Short;
    Short.Profile=Profile;
    Short.FromTime=10.f/60.f;
    Short.UntilTime=12.f/60.f;
    Short.bMuteCamera=Short.bForbidRotation=true;
    TArray<FReelTargetingWindow> Windows={Short};
    FReelSourceTargetingRuntime Runtime;
    Runtime.Reset(0.f);
    TestTrue(TEXT("Phase entry does not pre-enter a future source window"),Runtime.Advance(Windows,0.f).EnteredWindows.IsEmpty());
    TestTrue(TEXT("Ellen 10-frame window has not opened at .15 seconds"),Runtime.Advance(Windows,.15f).EnteredWindows.IsEmpty());
    auto Sample=Runtime.Advance(Windows,13.f/60.f);
    TestEqual(TEXT("A tick crossing frames 10 through 12 dispatches the enter once"),Sample.EnteredWindows.Num(),1);
    TestEqual(TEXT("A crossed but ended window cannot steer the current frame"),Sample.ActiveWindow,INDEX_NONE);
    TestFalse(TEXT("An ended window cannot leave its camera muted"),Sample.bMuteCamera);
    TestFalse(TEXT("An ended window cannot leave its rotation forbid active"),Sample.bForbidRotation);
    TestTrue(TEXT("Repeated timestamp cannot replay a source selection"),Runtime.Advance(Windows,13.f/60.f).EnteredWindows.IsEmpty());
    Sample=Runtime.Advance(Windows,11.f/60.f);
    TestTrue(TEXT("Landing clock rewind does not replay an entered selection"),Sample.EnteredWindows.IsEmpty());
    TestEqual(TEXT("A rewound clock still evaluates its live rotation window"),Sample.ActiveWindow,0);

    Runtime.Reset(11.f/60.f);
    Sample=Runtime.Advance(Windows,11.f/60.f);
    TestEqual(TEXT("Montage starting inside a zone enters that zone"),Sample.EnteredWindows.Num(),1);
    TestEqual(TEXT("Current active zone stays separate from entry ownership"),Sample.ActiveWindow,0);
    TestTrue(TEXT("Live zone camera policy is applied"),Sample.bMuteCamera);
    Runtime.Reset(12.f/60.f);
    TestTrue(TEXT("Montage starting exactly at zone end cannot replay historical entry"),Runtime.Advance(Windows,12.f/60.f).EnteredWindows.IsEmpty());
    Runtime.Reset(.3f);
    TestTrue(TEXT("Montage starting after the zone cannot catch up skipped history"),Runtime.Advance(Windows,.4f).EnteredWindows.IsEmpty());

    Runtime.Reset(.1f);
    Runtime.Advance(Windows,.1f);
    Runtime.Advance(Windows,.1f+.025f*2.f);
    TestEqual(TEXT("Source time with a nonzero montage start and 2x play rate catches the zone"),
        Runtime.Advance(Windows,.1f+.06f*2.f).EnteredWindows.Num(),1);
    Runtime.Reset(0.f);
    TestEqual(TEXT("New phase clears previous phase entry ownership"),Runtime.Advance(Windows,11.f/60.f).EnteredWindows.Num(),1);

    FReelTargetingWindow Later;
    Later.Profile=Profile;Later.FromTime=.3f;Later.UntilTime=.5f;
    Windows={Later,Short};
    Runtime.Reset(0.f);
    Sample=Runtime.Advance(Windows,.4f);
    TestEqual(TEXT("One long tick visits both source entry events"),Sample.EnteredWindows.Num(),2);
    if(Sample.EnteredWindows.Num()==2)
    {
        TestEqual(TEXT("Entries follow source time rather than asset array order"),Sample.EnteredWindows[0],1);
        TestEqual(TEXT("The later source entry is applied last"),Sample.EnteredWindows[1],0);
    }
    TestEqual(TEXT("Only the currently active later zone can steer"),Sample.ActiveWindow,0);
    TestFalse(TEXT("Skipped earlier mute does not contaminate the live later zone"),Sample.bMuteCamera);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelConfirmedActionTargetTest,"REEL.Combat.ConfirmedActionTarget",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelConfirmedActionTargetTest::RunTest(const FString&)
{
    UWorld* World=UWorld::CreateWorld(EWorldType::Editor,false);
    auto* Confirmed=World->SpawnActor<AActor>();
    auto* OtherEnemy=World->SpawnActor<AActor>();
    int32 Acquisitions=0;
    const auto Acquire=[&]() -> AActor* { ++Acquisitions;return OtherEnemy; };
    TestTrue(TEXT("Chain retains the coordinator target"),FReelSourceTargetingRuntime::SelectInitialTarget(EReelPartyAction::Chain,Confirmed,Acquire)==Confirmed);
    TestNull(TEXT("Missing chain session target cannot acquire an unrelated enemy"),FReelSourceTargetingRuntime::SelectInitialTarget(EReelPartyAction::Chain,nullptr,Acquire));
    TWeakObjectPtr<AActor> Expired=Confirmed;
    Confirmed->Destroy();
    TestFalse(TEXT("Fixture simulates an expired coordinator target"),Expired.IsValid());
    TestNull(TEXT("Destroyed chain target remains absent at initial phase selection"),FReelSourceTargetingRuntime::SelectInitialTarget(EReelPartyAction::Chain,Expired.Get(),Acquire));
    TestNull(TEXT("Expired parry target uses the same confirmed-target ownership rule"),FReelSourceTargetingRuntime::SelectInitialTarget(EReelPartyAction::DefensiveAssist,Expired.Get(),Acquire));
    TestEqual(TEXT("Confirmed actions never execute general acquisition as a fallback"),Acquisitions,0);
    TestNull(TEXT("Dodge also avoids generic acquisition"),FReelSourceTargetingRuntime::SelectInitialTarget(EReelPartyAction::Dodge,nullptr,Acquire));
    TestTrue(TEXT("Ordinary attacks still execute general acquisition"),FReelSourceTargetingRuntime::SelectInitialTarget(EReelPartyAction::Basic,nullptr,Acquire)==OtherEnemy);
    TestEqual(TEXT("Only the ordinary action acquired a target"),Acquisitions,1);
    TestTrue(TEXT("Chain source-window entry is protected by the same production guard"),FReelSourceTargetingRuntime::RequiresConfirmedTarget(EReelPartyAction::Chain));
    World->DestroyWorld(false);
    return true;
}
#endif
