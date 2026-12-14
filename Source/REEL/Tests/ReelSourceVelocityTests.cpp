#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "PartyCombat/ReelRootMotionSource_ActionVelocity.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "PartyCombat/ReelCombatEffectContext.h"
#include "Character/ReelCharacterMovementComponent.h"
#include "Animation/AnimSequence.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Curves/CurveFloat.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelSourceVelocityTest, "REEL.Party.SourceVelocity",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReelSourceVelocityTest::RunTest(const FString& Parameters)
{
    auto* Horizontal = NewObject<UCurveFloat>();
    Horizontal->FloatCurve.AddKey(0.f, 3.f);
    Horizontal->FloatCurve.AddKey(1.f, 3.f);
    auto* Vertical = NewObject<UCurveFloat>();
    Vertical->FloatCurve.AddKey(0.f, 2.f);
    Vertical->FloatCurve.AddKey(1.f, -2.f);
    FReelRootMotionSource_ActionVelocity Source;
    Source.Duration = .5f;
    Source.Force = FVector(200.f, 0.f, 0.f); // 2x animation rate; curves stay in source seconds/metres.
    Source.StrengthOverTime = Horizontal;
    Source.VerticalSpeed = Vertical;
    Source.SetTime(.25f);
    Source.PrepareRootMotion(.02f, .01f, *GetDefault<ACharacter>(), *GetDefault<UCharacterMovementComponent>());
    const FVector Velocity = Source.RootMotionParams.GetRootMotionTransform().GetTranslation();
    TestEqual(TEXT("Horizontal unit/rate/catchup conversion"), Velocity.X, 1200.);
    TestTrue(TEXT("Vertical samples source second .5 at 2x speed"), FMath::IsNearlyZero(Velocity.Z));
    TestTrue(TEXT("Source time advances by simulation time"), FMath::IsNearlyEqual(Source.GetTime(), .27f));
    TUniquePtr<FRootMotionSource> Copy(Source.Clone());
    TestTrue(TEXT("Saved move retains derived source and curve identity"), Source.MatchesAndHasSameState(Copy.Get()));
    static_cast<FReelRootMotionSource_ActionVelocity*>(Copy.Get())->VerticalSpeed = nullptr;
    TestFalse(TEXT("Different vertical curves must not prediction-match"), Source.Matches(Copy.Get()));

    TArray<uint8> Bytes;
    FMemoryWriter Writer(Bytes);
    FObjectAndNameAsStringProxyArchive Output(Writer, false);
    bool bSuccess = false;
    Source.NetSerialize(Output, nullptr, bSuccess);
    TestTrue(TEXT("Serialize source"), bSuccess);
    FMemoryReader Reader(Bytes);
    FObjectAndNameAsStringProxyArchive Input(Reader, false);
    FReelRootMotionSource_ActionVelocity Restored;
    Restored.NetSerialize(Input, nullptr, bSuccess);
    TestTrue(TEXT("Serialized source restores timing and both curves"), bSuccess && Source.MatchesAndHasSameState(&Restored));

    auto* Data = NewObject<UReelCombatActionData>();
    Data->ActionId = TEXT("Test.SourceTiming");
    Data->Steps.AddDefaulted();
    Data->Steps[0].ComboStart = .7f;
    Data->Steps[0].ComboEnd = .3f;
    FString Error;
    TestFalse(TEXT("Reject inverted source window"), Data->Validate(Error));
    TestEqual(TEXT("Report source-window error before missing animation"), Error, FString(TEXT("Invalid source timing window or automatic handoff.")));
    Data->Steps[0].ComboEnd = 1.f;
    Data->Steps[0].bLaunchFromGround = true;
    TestFalse(TEXT("Reject ground lift without a curve"), Data->Validate(Error));
    TestEqual(TEXT("Ground lift validation"), Error, FString(TEXT("Ground lift needs a vertical curve; landing completion also needs source timing.")));

    // Delayed positive velocity must survive source sampling while still walking, so the
    // engine's root-motion liftoff check can transition modes at the authored key.
    Vertical->FloatCurve.Reset();
    Vertical->FloatCurve.AddKey(0.f, 0.f);
    Vertical->FloatCurve.AddKey(.34999f, 0.f);
    Vertical->FloatCurve.AddKey(.35f, 20.f);
    Vertical->FloatCurve.AddKey(.95f, -18.35f);
    Source.Force.X = 100.f;
    Source.Duration = 1.666667f;
    Source.SetTime(.34f);
    Source.PrepareRootMotion(.01f, .01f, *GetDefault<ACharacter>(), *GetDefault<UCharacterMovementComponent>());
    TestTrue(TEXT("Finisher does not lift before authored key"), FMath::IsNearlyZero(Source.RootMotionParams.GetRootMotionTransform().GetTranslation().Z));
    Source.SetTime(.35f);
    Source.PrepareRootMotion(.01f, .01f, *GetDefault<ACharacter>(), *GetDefault<UCharacterMovementComponent>());
    TestEqual(TEXT("Finisher lifts at authored key in centimetres"), Source.RootMotionParams.GetRootMotionTransform().GetTranslation().Z, 2000.);
    Source.SetTime(.95f);
    Source.PrepareRootMotion(.01f, .01f, *GetDefault<ACharacter>(), *GetDefault<UCharacterMovementComponent>());
    TestTrue(TEXT("Finisher resumes descent before recovery ends"), Source.RootMotionParams.GetRootMotionTransform().GetTranslation().Z < 0.);

    auto* Move = NewObject<UReelCharacterMovementComponent>();
    Move->bUseSourceGravity = true;
    const FVector Start(125., -70., 2000.);
    const FVector Gravity(0., 0., -980.);
    const FVector Whole = Move->NewFallVelocity(Start, Gravity, .3f);
    const FVector Split = Move->NewFallVelocity(Move->NewFallVelocity(Start, Gravity, .1f), Gravity, .2f);
    TestTrue(TEXT("Gravity is invariant under movement substeps"), Whole.Equals(Split, .001));
    TestTrue(TEXT("Original jump descends by .3 seconds"), Whole.Z < 0.);
    TestEqual(TEXT("Gravity preserves horizontal movement"), Whole.X, Start.X);
    const FVector LongFall = Move->NewFallVelocity(Start, Gravity, 10.f);
    TestTrue(TEXT("Source terminal speed is approached without overshoot"), LongFall.Z > -6500. && LongFall.Z < -6499.);
    const FVector EnemyApex = Move->NewFallVelocity(FVector(0, 0, 1000), Gravity, .15f);
    TestTrue(TEXT("Small-enemy knockup follows source short arc"), EnemyApex.Z < 0.);

    Data->Steps[0] = FReelPartyActionStep();
    Data->Steps[0].bIndependentEcho = true;
    Data->Steps[0].EchoAnimation = NewObject<UAnimSequence>();
    Data->Steps[0].EchoDamageRadius = 300.f;
    Data->Steps[0].EchoHitTimes = {.65f, .65f};
    TestFalse(TEXT("Reject duplicate clone damage pulses"), Data->Validate(Error));
    TestEqual(TEXT("Clone pulse uniqueness validation"), Error, FString(TEXT("Clone damage times must be ordered, unique and bounded to ten seconds.")));
    Data->Steps[0].KnockUpSpeed = -100.f;
    TestFalse(TEXT("Reject malformed lift speed"), Data->Validate(Error));
    TestEqual(TEXT("Lift validation"), Error, FString(TEXT("Invalid target lift or air recovery configuration.")));
    FReelCombatEffectContext Reaction;
    Reaction.KnockUpSpeed = 1000.f;
    Reaction.bSmashTarget = true;
    Reaction.bRangedReaction = true;
    Reaction.bCounterReaction = true;
    TArray<uint8> ReactionBytes;
    FMemoryWriter ReactionWriter(ReactionBytes);
    FObjectAndNameAsStringProxyArchive ReactionOutput(ReactionWriter, false);
    Reaction.NetSerialize(ReactionOutput, nullptr, bSuccess);
    TestTrue(TEXT("Reaction context serializes"), bSuccess);
    FReelCombatEffectContext ReactionRead;
    FMemoryReader ReactionReader(ReactionBytes);
    FObjectAndNameAsStringProxyArchive ReactionInput(ReactionReader, false);
    ReactionRead.NetSerialize(ReactionInput, nullptr, bSuccess);
    TestTrue(TEXT("Hit event retains lift, smash and ranged branch across serialization"),
        bSuccess && ReactionRead.KnockUpSpeed == 1000.f && ReactionRead.bSmashTarget && ReactionRead.bRangedReaction && ReactionRead.bCounterReaction);
    return true;
}
#endif
