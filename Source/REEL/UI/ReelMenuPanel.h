// Copyright Epic Games, Inc. All Rights Reserved.
// Adapted from LyraActivatableWidget: input configuration, focus and back handling.
#pragma once
#include "CommonActivatableWidget.h"
#include "ReelMenuPanel.generated.h"

UCLASS()
class REEL_API UReelMenuPanel : public UCommonActivatableWidget
{
    GENERATED_BODY()
public:
    UReelMenuPanel(const FObjectInitializer& ObjectInitializer);
    void SetPanelContent(UWidget* Content);
    void SetFocusTarget(UWidget* Target);
    virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual UWidget* NativeGetDesiredFocusTarget() const override;
    virtual bool NativeOnHandleBackAction() override;
    virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
private:
    UPROPERTY(Transient) TObjectPtr<UWidget> PanelContent;
    UPROPERTY(Transient) TObjectPtr<class USizeBox> Container;
    TWeakObjectPtr<UWidget> FocusTarget;
};
