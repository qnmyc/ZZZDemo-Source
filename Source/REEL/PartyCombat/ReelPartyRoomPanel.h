#pragma once

#include "UI/ReelMenuPanel.h"
#include "ReelPartyRoomPanel.generated.h"

class UReelSessionSubsystem;
class UTextBlock;
class UVerticalBox;
class UButton;

/** CommonUI local room presentation. CommonSession owns network operations. */
UCLASS()
class REEL_API UReelPartyRoomPanel : public UReelMenuPanel
{
    GENERATED_BODY()
public:
    UReelPartyRoomPanel(const FObjectInitializer& ObjectInitializer);
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeConstruct() override;
    virtual void NativeDestruct() override;
    virtual void NativeOnActivated() override;
    virtual void NativeOnDeactivated() override;
    virtual FReply NativeOnKeyDown(const FGeometry& Geometry, const FKeyEvent& Event) override;
private:
    void RefreshRooms();
    UFUNCTION() void CloseRooms();
    UPROPERTY(Transient) TObjectPtr<UTextBlock> StatusText;
    UPROPERTY(Transient) TObjectPtr<UVerticalBox> Actions;
    UPROPERTY(Transient) TObjectPtr<UButton> CloseButton;
    TWeakObjectPtr<UReelSessionSubsystem> Sessions;
    FDelegateHandle ChangedHandle;
};
