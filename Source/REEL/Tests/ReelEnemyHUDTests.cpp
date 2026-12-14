#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "PartyCombat/ReelPartyHUDViews.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/ProgressBar.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelEnemyHUDIndependenceTest, "REEL.UI.EnemyBarIndependence",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelEnemyHUDIndependenceTest::RunTest(const FString& Parameters)
{
    auto* Tree = NewObject<UWidgetTree>();
    auto* Root = Tree->ConstructWidget<UCanvasPanel>();
    Tree->RootWidget = Root;
    auto* Template = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("TargetPanel"));
    Root->AddChildToCanvas(Template)->SetSize(FVector2D(230, 36));
    auto* Health = Tree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("TargetHealth"));
    Template->AddChildToCanvas(Health)->SetSize(FVector2D(180, 12));
    Health->SetPercent(1.f);
    auto* First = UReelEnemyHUDView::CreatePanel(Template, Tree);
    auto* Second = UReelEnemyHUDView::CreatePanel(Template, Tree);
    if (!TestNotNull(TEXT("First bar"), First) || !TestNotNull(TEXT("Second bar"), Second)) return false;
    TestTrue(TEXT("Distinct parent slots"), First->Slot != Second->Slot && First->Slot != Template->Slot);
    auto* FirstHealth = Cast<UProgressBar>(First->GetChildAt(0));
    auto* SecondHealth = Cast<UProgressBar>(Second->GetChildAt(0));
    if (!TestNotNull(TEXT("First health"), FirstHealth) || !TestNotNull(TEXT("Second health"), SecondHealth)) return false;
    TestEqual(TEXT("Named binding retained"), FirstHealth->GetFName(), FName(TEXT("TargetHealth")));
    FirstHealth->SetPercent(.25f);
    SecondHealth->SetPercent(.75f);
    TestEqual(TEXT("First independent value"), FirstHealth->GetPercent(), .25f);
    TestEqual(TEXT("Second independent value"), SecondHealth->GetPercent(), .75f);
    TestEqual(TEXT("Template untouched"), Health->GetPercent(), 1.f);
    First->RemoveFromParent();
    TestEqual(TEXT("Retiring one enemy retains the other"), Root->GetChildrenCount(), 2);
    TestTrue(TEXT("Second still attached"), Second->GetParent() == Root);
    return true;
}
#endif

