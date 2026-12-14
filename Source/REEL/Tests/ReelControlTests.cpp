#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Control/ReelCharacterControl.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyActionAbility.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyPlayerState.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Character/ReelCharacterMovementComponent.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelControlGenerationTest,"REEL.Control.FacingLeaseLifecycle",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FReelControlGenerationTest::RunTest(const FString&)
{
    UObject* A=NewObject<UReelCharacterControlProfile>();UObject* B=NewObject<UReelCharacterControlProfile>();FReelFacingLease Lease;
    TestTrue(TEXT("First phase acquires facing"),Lease.Acquire(A,1,TEXT("Attack")));
    TestTrue(TEXT("Next phase supersedes old phase"),Lease.Acquire(A,2,TEXT("Follow-up")));
    TestFalse(TEXT("Late old phase cannot replace current facing"),Lease.Acquire(A,1,TEXT("Stale")));
    TestFalse(TEXT("Late completion cannot release current phase"),Lease.Release(A,1));
    TestFalse(TEXT("Another ability cannot steal unreleased control"),Lease.Acquire(B,1,TEXT("Other")));
    TestTrue(TEXT("Matching completion releases"),Lease.Release(A,2));
    TestTrue(TEXT("Next action can acquire"),Lease.Acquire(B,1,TEXT("Dodge")));
    Lease.Reset();TestFalse(TEXT("Unbinding clears ownership"),Lease.Owner.IsValid());return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelControlSceneTest,"REEL.Control.SceneProfileAndPrediction",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FReelControlSceneTest::RunTest(const FString&)
{
    UWorld* World=UWorld::CreateWorld(EWorldType::Editor,false);
    auto* Context=World->SpawnActor<AReel3CWorldContext>();Context->Scene=EReelControlScene::City;
    auto* Pawn=World->SpawnActor<AReelPartyCharacter>();auto* Control=Pawn->GetCharacterControl();
    auto* Profile=NewObject<UReelCharacterControlProfile>(Control);Control->Profile=Profile;
    Profile->WalkSpeed=210.f;Profile->RunSpeed=540.f;Profile->SprintMultiplier=1.3f;
    auto* Move=CastChecked<UReelCharacterMovementComponent>(Pawn->GetCharacterMovement()); Move->SetUpdatedComponent(Pawn->GetRootComponent()); Move->SetMovementMode(MOVE_Walking);
    TestTrue(TEXT("City context works without MainWorld map name"),Control->IsCity());
    TestEqual(TEXT("CMC consumes configured walk speed"),Move->GetMaxSpeed(),210.f);
    Control->SetCityRunning(true);TestEqual(TEXT("CMC consumes configured run speed"),Move->GetMaxSpeed(),540.f);
    Context->Scene=EReelControlScene::Combat;
    TestFalse(TEXT("Same level can change context without rename"),Control->IsCity());
    const auto S=Control->SampleLocomotion();TestFalse(TEXT("Animation observes combat context"),S.bCity);
    TestFalse(TEXT("Uncontrolled member cannot play a stop brake"),S.bCanBrake);
    World->DestroyWorld(false);return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelControlFacingTest,"REEL.Control.ActionFacingAndCancellation",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FReelControlFacingTest::RunTest(const FString&)
{
    UWorld* World=UWorld::CreateWorld(EWorldType::Editor,false);
    auto* Pawn=World->SpawnActor<AReelPartyCharacter>();auto* Control=Pawn->GetCharacterControl();
    auto* A=NewObject<UReelPartyActionAbility>();auto* B=NewObject<UReelPartyActionAbility>();
    Pawn->SetAction(A);Control->BeginFacing(A,1,TEXT("Source window"));
    TestTrue(TEXT("Current ability turns through coordinator"),Control->ApplyFacing(A,1,90.f,100.f,.1f));
    TestTrue(TEXT("Original bounded turning is retained"),FMath::IsNearlyEqual(Pawn->GetActorRotation().Yaw,10.f));
    TestFalse(TEXT("Different generation cannot rotate"),Control->ApplyFacing(A,0,180.f,0.f,0.f));
    Control->ReleaseFacing(A,0);TestFalse(TEXT("Old release leaves ability control intact"),Control->AllowsMovementFacing());
    Control->ReleaseFacing(A,1);Pawn->ClearAction(A);
    TestTrue(TEXT("Cancellation restores movement facing"),Control->AllowsMovementFacing());
    Pawn->SetAction(B);Control->BeginFacing(A,2,TEXT("Stale callback"));
    TestFalse(TEXT("Outgoing ability cannot turn incoming action"),Control->ApplyFacing(A,2,180.f,0.f,0.f));
    Control->BeginFacing(B,1,TEXT("Dodge direction"));
    TestTrue(TEXT("Incoming action has independent generation"),Control->ApplyFacing(B,1,-90.f,0.f,0.f));
    Control->ResetControl();Pawn->ClearAction(B);
    TestTrue(TEXT("Detach/reset releases all control"),Control->AllowsMovementFacing());
    World->DestroyWorld(false);return true;
}
#endif


