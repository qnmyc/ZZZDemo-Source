#include "PartyCombat/ReelCityWidget.h"
#include "PartyCombat/ReelPartyHUD.h"
#include "PartyCombat/ReelPartyCombatGameMode.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Components/Border.h"
#include "UI/ReelInterfaceStyle.h"
#include "GameFramework/PlayerController.h"
#include "Styling/CoreStyle.h"
#include "PartyCombat/ReelWorldFlow.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Input/CommonUIActionRouterBase.h"
#include "Engine/LocalPlayer.h"
#include "InputCoreTypes.h"

UReelCityPointerButton::UReelCityPointerButton(const FObjectInitializer& Initializer) : Super(Initializer)
{
    // Focus changes flush held Alt before mouse-up, re-capturing the cursor.
    InitIsFocusable(false);
}

UReelCityWidget::UReelCityWidget(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
    bIsBackHandler=false;
    bAutoActivate=false;
}
TSharedRef<SWidget> UReelCityWidget::RebuildWidget()
{
    if (!WidgetTree) WidgetTree=NewObject<UWidgetTree>(this);
    if (!WidgetTree->RootWidget)
    {
        auto* Canvas=WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(),TEXT("CityCanvas"));
        WidgetTree->RootWidget=Canvas;
        auto* Button=WidgetTree->ConstructWidget<UReelCityPointerButton>(UReelCityPointerButton::StaticClass(),TEXT("OnlineButton"));
        ReelInterface::Action(WidgetTree, Button, TEXT("IconGroup"), TEXT("联机"), false, TEXT("Alt + 点击"));
        Button->OnClicked.AddDynamic(this,&ThisClass::OpenOnline);
        auto* CanvasSlot=Canvas->AddChildToCanvas(Button);
        CanvasSlot->SetAnchors(FAnchors(1,0));CanvasSlot->SetAlignment(FVector2D(1,0));
        CanvasSlot->SetPosition(FVector2D(-36,32));CanvasSlot->SetSize(FVector2D(260,62));
        auto* BattleButton = WidgetTree->ConstructWidget<UReelCityPointerButton>(UReelCityPointerButton::StaticClass(), TEXT("EnterBattleButton"));
        ReelInterface::Action(WidgetTree, BattleButton, TEXT("IconHDD"), TEXT("进入战斗"), true, TEXT("F"));
        BattleButton->SetVisibility(ESlateVisibility::Collapsed);
        BattleButton->OnClicked.AddDynamic(this, &ThisClass::EnterBattle);
        auto* BattleSlot = Canvas->AddChildToCanvas(BattleButton);
        BattleSlot->SetAnchors(FAnchors(0, 0));
        BattleSlot->SetAlignment(FVector2D(.5f, .5f));
        BattleSlot->SetPosition(FVector2D::ZeroVector);
        BattleSlot->SetSize(FVector2D(260, 64));
        auto* Help=WidgetTree->ConstructWidget<UBorder>();
        Help->SetBrush(ReelInterface::Sprite(TEXT("BtnBG03"), FVector2D(62,46), .49f));
        Help->SetPadding(FMargin(26,10));
        Help->SetVisibility(ESlateVisibility::HitTestInvisible);
        Help->SetContent(ReelInterface::Label(WidgetTree,
            TEXT("WASD  移动     鼠标  转视角     Ctrl  走 / 跑     按住 Shift 或右键  跑步     按住 Alt  显示鼠标"), 14, FLinearColor::White));
        CanvasSlot=Canvas->AddChildToCanvas(Help);CanvasSlot->SetAnchors(FAnchors(0,1));CanvasSlot->SetAlignment(FVector2D(0,1));CanvasSlot->SetPosition(FVector2D(32,-32));CanvasSlot->SetAutoSize(true);
    }
    return Super::RebuildWidget();
}
void UReelCityWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
    Super::NativeTick(MyGeometry, InDeltaTime);
    auto* Button = Cast<UButton>(GetWidgetFromName(TEXT("EnterBattleButton")));
    auto* Controller = Cast<AReelPartyPlayerController>(GetOwningPlayer());
    if (!Button) return;
    auto* Entrance = Controller ? Controller->FindNearbyBattleEntrance() : nullptr;
    FVector2D Position = FVector2D::ZeroVector;
    const bool bShow = Entrance && UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(
        Controller, Entrance->GetInteractionPoint(), Position, true);
    Button->SetVisibility(bShow ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
    if (bShow)
    {
        if (auto* CanvasSlot = Cast<UCanvasPanelSlot>(Button->Slot))
        {
            const FVector2D HalfSize = CanvasSlot->GetSize() * .5 + FVector2D(8,8);
            const FVector2D Bounds = MyGeometry.GetLocalSize();
            if (Bounds.X > 2*HalfSize.X && Bounds.Y > 2*HalfSize.Y)
            {
                Position.X = FMath::Clamp(Position.X, HalfSize.X, Bounds.X-HalfSize.X);
                Position.Y = FMath::Clamp(Position.Y, HalfSize.Y, Bounds.Y-HalfSize.Y);
            }
            CanvasSlot->SetPosition(Position);
        }
    }
}
void UReelCityWidget::OpenOnline()
{
    if (auto* PC=GetOwningPlayer())
        if (auto* HUD=PC->GetHUD<AReelPartyHUD>()) HUD->OpenOnlineFromButton();
}

void UReelCityWidget::EnterBattle()
{
    if (auto* Controller = Cast<AReelPartyPlayerController>(GetOwningPlayer()))
        Controller->RequestEnterBattle();
}
