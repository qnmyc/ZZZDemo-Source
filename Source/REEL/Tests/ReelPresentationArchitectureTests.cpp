#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Online/ReelServerConnection.h"
#include "AI/ReelRWBYAIController.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/Composites/BTComposite_Selector.h"
#include "BehaviorTree/BlackboardData.h"
#include "BehaviorTree/BTCompositeNode.h"
#include "PartyCombat/ReelPartyCombatData.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelEnemyTreeArchitectureTest,"REEL.AI.SourceEnemyTreeBranches",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FReelEnemyTreeArchitectureTest::RunTest(const FString& Parameters)
{
    auto* Tree=LoadObject<UBehaviorTree>(nullptr,TEXT("/Game/REEL/PartyCombat/Enemies/AI/BT_RWBYEnemy.BT_RWBYEnemy"));
    if (!TestNotNull(TEXT("Saved enemy behavior tree"),Tree)) return false;
    auto* Root=Cast<UBTComposite_Selector>(Tree->RootNode);
    if (!TestNotNull(TEXT("Decision priority belongs to a selector"),Root)) return false;
    TestEqual(TEXT("Eight visible behavior branches"),Root->Children.Num(),8);
    TestEqual(TEXT("One perception/state service"),Root->Services.Num(),1);
    TSet<EReelEnemyTask> Kinds;
    for (int32 I=0;I<Root->Children.Num();++I)
    {
        const auto& Child=Root->Children[I];const auto* Task=Cast<UReelBTTask_RWBYCombat>(Child.ChildTask);
        if (!TestNotNull(TEXT("Independent branch execution task"),Task)) continue;
        Kinds.Add(Task->Branch);
        if (I<7)
        {
            TestTrue(TEXT("Every prioritized branch has a condition"),!Child.Decorators.IsEmpty());
            for (const auto& Decorator : Child.Decorators) TestNotNull(TEXT("Saved branch condition is valid"),Decorator.Get());
        }
    }
    TestEqual(TEXT("Each behavior is represented exactly once"),Kinds.Num(),8);
    TestTrue(TEXT("Runtime service is the new fact collector"),Root->Services.Num()==1 && Root->Services[0]->IsA<UReelBTService_EnemyState>());
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelDevelopmentIdentityTest,"REEL.Server.DevelopmentAdmission",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FReelDevelopmentIdentityTest::RunTest(const FString& Parameters)
{
    TestTrue(TEXT("Local development identity"),UReelServerConnection::IsValidDevelopmentIdentity(TEXT("Dev_Player1")));
    TestFalse(TEXT("No anonymous admission"),UReelServerConnection::IsValidDevelopmentIdentity(TEXT("")));
    TestFalse(TEXT("No travel option injection"),UReelServerConnection::IsValidDevelopmentIdentity(TEXT("Dev_A?listen")));
    return true;
}
#endif
