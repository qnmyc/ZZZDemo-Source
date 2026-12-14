// Copyright Epic Games, Inc. All Rights Reserved.
#include "UI/ReelMenuPanel.h"
#include "Blueprint/WidgetTree.h"
#include "Components/SizeBox.h"
#include "Input/UIActionBindingHandle.h"
#include "InputCoreTypes.h"
UReelMenuPanel::UReelMenuPanel(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
    bIsBackHandler = true;
    bAutoActivate = false;
}
TSharedRef<SWidget> UReelMenuPanel::RebuildWidget()
{
    if (!WidgetTree) WidgetTree = NewObject<UWidgetTree>(this);
    if (!Container)
    {
        Container = WidgetTree->ConstructWidget<USizeBox>();
        WidgetTree->RootWidget = Container;
        if (PanelContent) Container->SetContent(PanelContent);
    }
    return Super::RebuildWidget();
}
void UReelMenuPanel::SetPanelContent(UWidget* Content)
{
    PanelContent = Content;
    if (Container) Container->SetContent(Content);
}
void UReelMenuPanel::SetFocusTarget(UWidget* Target)
{
    FocusTarget = Target;
    if (IsActivated()) RequestRefreshFocus();
}
UWidget* UReelMenuPanel::NativeGetDesiredFocusTarget() const { return FocusTarget.Get(); }
TOptional<FUIInputConfig> UReelMenuPanel::GetDesiredInputConfig() const
{
    FUIInputConfig Config(ECommonInputMode::All, EMouseCaptureMode::NoCapture, false);
    Config.bIgnoreMoveInput = true;
    Config.bIgnoreLookInput = true;
    return Config;
}
bool UReelMenuPanel::NativeOnHandleBackAction()
{
    DeactivateWidget();
    return true;
}
FReply UReelMenuPanel::NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event)
{
    // Keep standard back keys available through the same deactivation path
    // when a focusable child forwards a key instead of the action binding.
    if (Event.GetKey() == EKeys::Escape || Event.GetKey() == EKeys::Gamepad_FaceButton_Right)
    {
        NativeOnHandleBackAction();
        return FReply::Handled();
    }
    return Super::NativeOnKeyDown(Geometry, Event);
}
