#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "AI/ReelRWBYAIController.h"
#include "AI/ReelRWBYBehaviorData.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Character.h"
#include "Navigation/PathFollowingComponent.h"
#include "NavigationData.h"
#include "NavMesh/RecastNavMesh.h"
#include "Engine/World.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelEnemyPursuitTest, "REEL.AI.SourceEnemyPursuit",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReelEnemyPursuitTest::RunTest(const FString&)
{
    // An editor scratch world: no BeginPlay, PIE, navmesh build or gameplay ticks.
    UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false);
    auto* Pawn = World->SpawnActor<ACharacter>();
    auto* Goal = World->SpawnActor<ACharacter>();
    auto* Controller = World->SpawnActor<AReelRWBYAIController>();
    auto* NavData = World->SpawnActor<ARecastNavMesh>();
    if (!Pawn || !Goal || !Controller || !NavData)
    {
        AddError(TEXT("Could not create pursuit scratch actors"));
        World->DestroyWorld(false);
        return false;
    }
    Pawn->SetActorEnableCollision(false);
    Goal->SetActorEnableCollision(false);
    Pawn->GetCapsuleComponent()->SetCapsuleSize(150.f, 180.f);
    Goal->GetCapsuleComponent()->SetCapsuleSize(150.f, 180.f);
    Controller->Possess(Pawn);
    auto* Following = Controller->GetPathFollowingComponent();
    const FAIMoveRequest Request = AReelRWBYAIController::MakePursuitRequest(Goal, 300.f);
    TestTrue(TEXT("Pursuit passes the actor to the engine instead of a stale point"), Request.GetGoalActor() == Goal);
    Goal->SetActorLocation(FVector(310, 0, 0));
    TestFalse(TEXT("Two 150cm capsules do not expand the source 300cm approach threshold"), Following->HasReached(Request));
    Goal->SetActorLocation(FVector(290, 0, 0));
    TestTrue(TEXT("The engine reaches an actor within the configured threshold"), Following->HasReached(Request));

    Goal->SetActorLocation(FVector(1000, 0, 0));
    FNavPathSharedPtr Path = MakeShared<FNavigationPath, ESPMode::ThreadSafe>();
    Path->SetNavigationDataUsed(NavData);
    Path->GetPathPoints().Add(FNavPathPoint(Pawn->GetActorLocation()));
    Path->GetPathPoints().Add(FNavPathPoint(Goal->GetActorLocation()));
    Path->MarkReady();
    Path->SetGoalActorObservation(*Goal, 50.f);
    const FAIRequestID FirstRequest = Controller->RequestMove(Request, Path);
    TestTrue(TEXT("Engine path following accepts the scratch pursuit"), FirstRequest.IsValid());
    TestEqual(TEXT("Scratch path is moving"), Controller->GetMoveStatus(), EPathFollowingStatus::Moving);
    // Record the successful engine submission, as FollowCombatTarget does after MoveTo.
    Controller->Target = Goal;
    Controller->PursuitTarget = Goal;
    Controller->PursuitAcceptanceRadius = 300.f;
    auto* PreviewAction = NewObject<UReelRWBYAttackData>(World);
    TestFalse(TEXT("Attack preview rejects an editor world"), Controller->PreviewAttack(PreviewAction, Pawn));
    TestFalse(TEXT("Attack preview rejects a null action"), Controller->PreviewAttack(nullptr, Goal));
    TestFalse(TEXT("Attack preview rejects a null target"), Controller->PreviewAttack(PreviewAction, nullptr));
    TestFalse(TEXT("Attack preview rejects both null arguments"), Controller->PreviewAttack(nullptr, nullptr));
    TestTrue(TEXT("Rejected preview preserves the combat target"), Controller->GetCombatTarget() == Goal);
    TestEqual(TEXT("Rejected preview preserves the active pursuit request"), Controller->GetCurrentMoveRequestID().GetID(), FirstRequest.GetID());
    Goal->SetActorLocation(FVector(1400, 200, 0));
    TestTrue(TEXT("A moving actor remains the live path goal"), Path->GetGoalLocation().Equals(Goal->GetNavAgentLocation()));
    TestTrue(TEXT("A decision update reuses the active actor pursuit"), Controller->FollowCombatTarget(300.f));
    TestEqual(TEXT("Target travel does not replace the active move request"), Controller->GetCurrentMoveRequestID().GetID(), FirstRequest.GetID());
    TestTrue(TEXT("The path keeps the same observed actor after travel"), Path->GetGoalActor() == Goal && Following->GetMoveGoal() == Goal);
    Controller->StopMovement();
    World->DestroyWorld(false);
    return true;
}
#endif
