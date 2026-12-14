#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "PartyCombat/ReelCityWidget.h"
#include "Components/Button.h"
#include "Components/CanvasPanelSlot.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelCityWidgetTest,"REEL.UI.CityOnlineEntry",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FReelCityWidgetTest::RunTest(const FString& Parameters)
{
    auto* Widget=NewObject<UReelCityWidget>();
    Widget->TakeWidget();
    auto* Button=Cast<UButton>(Widget->GetWidgetFromName(TEXT("OnlineButton")));
    TestNotNull(TEXT("City builds an actual clickable online button"),Button);
    if (Button)
    {
        TestTrue(TEXT("Button has its click handler"),Button->OnClicked.IsBound());
        TestFalse(TEXT("Mouse-down must not flush held Alt by moving viewport focus"),Button->GetIsFocusable());
        auto* Slot=Cast<UCanvasPanelSlot>(Button->Slot);
        TestNotNull(TEXT("Online button has explicit canvas placement"),Slot);
        if (Slot) TestEqual(TEXT("Button remains reachable at top right"),Slot->GetAnchors().Minimum,FVector2D(1,0));
    }
    auto* BattleButton = Cast<UButton>(Widget->GetWidgetFromName(TEXT("EnterBattleButton")));
    TestNotNull(TEXT("City has a battle entry button"), BattleButton);
    if (BattleButton)
    {
        TestTrue(TEXT("Battle button invokes its controller handler"), BattleButton->OnClicked.IsBound());
        TestFalse(TEXT("Battle entry retains viewport focus until click commits"),BattleButton->GetIsFocusable());
        auto* Slot = Cast<UCanvasPanelSlot>(BattleButton->Slot);
        TestNotNull(TEXT("Battle button has explicit placement"), Slot);
        TestEqual(TEXT("Battle entry starts hidden until a nearby target is found"), BattleButton->GetVisibility(), ESlateVisibility::Collapsed);
        if (Slot) TestEqual(TEXT("Battle entry uses viewport coordinates for the world anchor"), Slot->GetAnchors().Minimum, FVector2D::ZeroVector);
    }
    return true;
}
#endif
