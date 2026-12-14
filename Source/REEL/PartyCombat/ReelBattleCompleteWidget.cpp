#include "PartyCombat/ReelBattleCompleteWidget.h"
#include "PartyCombat/ReelPartyCombatGameMode.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Button.h"
#include "Components/TextBlock.h"
#include "Styling/CoreStyle.h"

UReelBattleCompleteWidget::UReelBattleCompleteWidget(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
    bIsBackHandler = false;
    bAutoActivate = false;
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

TOptional<FUIInputConfig> UReelBattleCompleteWidget::GetDesiredInputConfig() const
{
    // Lyra/CommonUI owns capture for the lifetime of the non-modal prompt.
    FUIInputConfig Config(ECommonInputMode::All, EMouseCaptureMode::NoCapture, false);
    Config.bIgnoreMoveInput = false;
    Config.bIgnoreLookInput = false;
    return Config;
}

TSharedRef<SWidget> UReelBattleCompleteWidget::RebuildWidget()
{
    if (!WidgetTree) WidgetTree = NewObject<UWidgetTree>(this);
    if (!WidgetTree->RootWidget)
    {
        auto* Canvas = WidgetTree->ConstructWidget<UCanvasPanel>();
        Canvas->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
        WidgetTree->RootWidget = Canvas;
        auto* Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), TEXT("BattleCompleteButton"));
        auto* Label = WidgetTree->ConstructWidget<UTextBlock>();
        Label->SetText(FText::FromString(TEXT("战斗结束")));
        Label->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 26));
        Label->SetJustification(ETextJustify::Center);
        Button->SetContent(Label);
        Button->OnClicked.AddDynamic(this, &ThisClass::ReturnClicked);
        auto* ButtonSlot = Canvas->AddChildToCanvas(Button);
        ButtonSlot->SetAnchors(FAnchors(.5f, .15f));
        ButtonSlot->SetAlignment(FVector2D(.5f, .5f));
        ButtonSlot->SetSize(FVector2D(240.f, 64.f));
        const auto* PC = Cast<AReelPartyPlayerController>(GetOwningPlayer());
        Button->SetIsEnabled(PC && PC->CanConfirmBattleReturn());
        Button->SetToolTipText(FText::FromString(PC && PC->CanConfirmBattleReturn()
            ? TEXT("返回主世界") : TEXT("等待房主确认返回主世界")));
    }
    return Super::RebuildWidget();
}
void UReelBattleCompleteWidget::ReturnClicked()
{
    UE_LOG(LogTemp,Verbose,TEXT("REEL battle completion return clicked"));
    if (auto* PC = Cast<AReelPartyPlayerController>(GetOwningPlayer())) PC->RequestBattleReturn();
}
