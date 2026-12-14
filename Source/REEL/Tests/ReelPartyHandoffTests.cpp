#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "PartyCombat/ReelPartyHandoffAbility.h"
#include "PartyCombat/ReelPartyPlayerState.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyComponent.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/RootMotionSource.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelPartyHandoffLifecycleTest, "REEL.Party.CameraEntryCancellation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelPartyHandoffLifecycleTest::RunTest(const FString&)
{
    TestFalse(TEXT("Normal switching does not add a rear approach"),ReelUsesHandoffPresentation(EReelPartySwitchReason::Normal));
    TestFalse(TEXT("Quick assist does not inherit a rear entry"),ReelUsesHandoffPresentation(EReelPartySwitchReason::QuickAssist));
    TestTrue(TEXT("Chain owns the rear entry and retreat presentation"),ReelUsesHandoffPresentation(EReelPartySwitchReason::Chain));
    TestTrue(TEXT("Perfect assist retains its entry and retreat presentation"),ReelUsesHandoffPresentation(EReelPartySwitchReason::PerfectAssist));
    // No BeginPlay, world tick, viewport or game session. Exercise the real GAS
    // grant/event/cancellation path in an editor-only scratch world.
    UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
    auto* Player = World->SpawnActor<AReelPartyPlayerState>();
    auto* Member = World->SpawnActor<AReelPartyMemberState>();
    auto* Data = NewObject<UReelPartyMemberDefinition>(Member);
    Member->Initialize(Player, Data);
    Member->Initialize(Player, Data);
    auto* ASC = Member->GetASC();
    TestEqual(TEXT("Repeated binding grants the transition once"), ASC->GetActivatableAbilities().Num(), 1);
    auto* Spec = ASC->FindAbilitySpecFromClass(UReelPartyHandoffAbility::StaticClass());
    if (!TestNotNull(TEXT("Member owns its persistent handoff grant"), Spec)) { World->DestroyWorld(false); return false; }
    TestTrue(TEXT("Grant retains member configuration as SourceObject"), Spec->SourceObject.Get() == Data);
    TestTrue(TEXT("Logical ASC owner remains PlayerState"), ASC->GetOwnerActor() == Player);
    Player->GetParty()->Members.Add(Member);
    Player->GetParty()->CurrentIndex = 0;
    Member->SetPresence(EReelMemberPresence::Controlled);
    auto* Pawn = World->SpawnActor<AReelPartyCharacter>();
    Pawn->SetMember(Member);
    Member->AttachAvatar(Pawn);
    auto* Move = Pawn->GetCharacterMovement();
    const FTransform Destination(FRotator(0,90,0), Pawn->GetActorLocation()+FVector(0,600,0));
    auto OtherMotion = MakeShared<FRootMotionSource_ConstantForce>();
    OtherMotion->InstanceName = TEXT("IndependentTestMotion");
    OtherMotion->Duration = 10.f;
    const uint16 OtherId = Move->ApplyRootMotionSource(OtherMotion);
    TestTrue(TEXT("Authority entry event activates the grant"), Member->StartHandoff(Destination, false));
    TestTrue(TEXT("Entry pins camera to the destination while the pawn approaches"),
        Pawn->IsCameraEntering() && Pawn->GetEntryCameraOffset().Equals(FVector(0,600,0)));
    TestFalse(TEXT("A second switch cannot replace unfinished entry"), Pawn->CanSwitchOut());
    TestTrue(TEXT("Entry has a separately named movement source"), Move->GetRootMotionSource(TEXT("PartyEntry")).IsValid());
    ASC->CancelAbilityHandle(Spec->Handle);
    TestFalse(TEXT("Cancellation releases camera and control state"), Pawn->IsCameraEntering());
    TestTrue(TEXT("A later switch is no longer locked"), Pawn->CanSwitchOut());
    const auto EntryMotion = Move->GetRootMotionSource(TEXT("PartyEntry"));
    TestTrue(TEXT("Cancelled entry removes only its own movement source"), !EntryMotion.IsValid() ||
        EntryMotion->Status.HasFlag(ERootMotionSourceStatusFlags::MarkedForRemoval));
    const auto RemainingMotion = Move->GetRootMotionSourceByID(OtherId);
    TestTrue(TEXT("Unrelated root motion survives transition cancellation"), RemainingMotion.IsValid() &&
        !RemainingMotion->Status.HasFlag(ERootMotionSourceStatusFlags::MarkedForRemoval));
    TestTrue(TEXT("Detaching avatar preserves the persistent grant and owner"), ASC->FindAbilitySpecFromHandle(Spec->Handle) != nullptr);
    Member->DetachAvatar(Pawn);
    TestNull(TEXT("Avatar binding is cleared"), ASC->GetAvatarActor());
    TestTrue(TEXT("PlayerState ownership survives detach"), ASC->GetOwnerActor() == Player);
    TestEqual(TEXT("Detach does not grant or revoke unrelated specs"), ASC->GetActivatableAbilities().Num(), 1);
    World->DestroyWorld(false);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelStunnedRetreatTest,"REEL.Party.QuickAssistRetreatWhileStunned",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelStunnedRetreatTest::RunTest(const FString&)
{
    UWorld* World=UWorld::CreateWorld(EWorldType::Editor,false);
    auto* Player=World->SpawnActor<AReelPartyPlayerState>();
    auto* Member=World->SpawnActor<AReelPartyMemberState>();
    auto* Data=NewObject<UReelPartyMemberDefinition>(Member);
    Member->Initialize(Player,Data);
    Player->GetParty()->Members.Add(Member);Player->GetParty()->CurrentIndex=0;
    auto* Pawn=World->SpawnActor<AReelPartyCharacter>();Pawn->SetMember(Member);Member->AttachAvatar(Pawn);
    auto* ASC=Member->GetASC();ASC->AddLooseGameplayTag(ReelTags::State_Stunned);
    const FTransform Destination(FVector(0,100,0));
    Member->SetPresence(EReelMemberPresence::Controlled);
    TestFalse(TEXT("Hit stun still prevents incoming movement"),Member->StartHandoff(Destination,false));
    Member->SetPresence(EReelMemberPresence::Retiring);
    TestTrue(TEXT("Quick-assist retirement can start during hit stun"),Member->StartHandoff(Destination,true));
    auto* Spec=ASC->FindAbilitySpecFromClass(UReelPartyHandoffAbility::StaticClass());
    auto* Ability=Spec ? Cast<UReelPartyHandoffAbility>(Spec->GetPrimaryInstance()) : nullptr;
    if (TestNotNull(TEXT("Real GAS handoff instance"),Ability))
    {
        Ability->Advance(.01f);
        TestTrue(TEXT("Existing hit stun does not cancel the exit on its first tick"),Ability->IsActive());
        ASC->CancelAbilityHandle(Spec->Handle);
    }
    World->DestroyWorld(false);return true;
}
#endif
