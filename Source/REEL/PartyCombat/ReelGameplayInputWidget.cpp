#include "PartyCombat/ReelGameplayInputWidget.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Input/CommonUIActionRouterBase.h"
#include "Engine/LocalPlayer.h"

UReelGameplayInputWidget::UReelGameplayInputWidget(const FObjectInitializer& Initializer) : Super(Initializer)
{
    bIsBackHandler=false;
    bAutoActivate=false;
    SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}
TOptional<FUIInputConfig> UReelGameplayInputWidget::GetDesiredInputConfig() const
{
    FUIInputConfig Config(bCursorInteraction ? ECommonInputMode::All : ECommonInputMode::Game,
        bCursorInteraction ? EMouseCaptureMode::NoCapture : EMouseCaptureMode::CapturePermanently_IncludingInitialMouseDown,
        !bCursorInteraction);
    Config.bIgnoreMoveInput=false;
    Config.bIgnoreLookInput=bCursorInteraction;
    return Config;
}
void UReelGameplayInputWidget::SetCursorInteraction(bool bEnabled)
{
    if (bCursorInteraction==bEnabled) return;
    bCursorInteraction=bEnabled;
    // RefreshUIInputConfig reapplies the cached config; it does not query this widget.
    // The HUD calls this only for its active gameplay root, never over a modal prompt.
    if (IsActivated())
        if (auto* Player=GetOwningLocalPlayer())
            if (auto* Router=Player->GetSubsystem<UCommonUIActionRouterBase>())
                Router->SetActiveUIInputConfig(GetDesiredInputConfig().GetValue(),this);
}
TSharedRef<SWidget> UReelGameplayInputWidget::RebuildWidget()
{
    if (!WidgetTree) WidgetTree=NewObject<UWidgetTree>(this);
    if (!WidgetTree->RootWidget)
        WidgetTree->RootWidget=WidgetTree->ConstructWidget<UCanvasPanel>();
    WidgetTree->RootWidget->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
    return Super::RebuildWidget();
}
