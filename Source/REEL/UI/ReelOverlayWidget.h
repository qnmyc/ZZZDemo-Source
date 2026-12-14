#pragma once

#include "Blueprint/UserWidget.h"
#include "UI/ReelOverlayController.h"
#include "ReelOverlayWidget.generated.h"

class UTextBlock;
class UProgressBar;
class UBorder;
class UVerticalBox;

/** Presentation only; bound through Aura-style controller injection. */
UCLASS(Blueprintable)
class REEL_API UReelOverlayWidget : public UUserWidget
{
    GENERATED_BODY()
public:
    void SetWidgetController(UReelOverlayController* InController);
    void TogglePanel(FName Panel);
    bool IsPanelOpen() const { return !ActivePanel.IsNone(); }
    UFUNCTION() void Present(const FReelOverlayData& Data);
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeDestruct() override;
    UPROPERTY(EditDefaultsOnly, Category="Style") FLinearColor PanelColor = FLinearColor(.025f,.035f,.05f,.93f);
    UPROPERTY(EditDefaultsOnly, Category="Style") FLinearColor HealthColor = FLinearColor(.15f,.8f,.52f,1.f);
    UPROPERTY(EditDefaultsOnly, Category="Style") FLinearColor RageColor = FLinearColor(1.f,.55f,.12f,1.f);
private:
    UFUNCTION() void ClosePanel();
    void RefreshPanel();
    void RoomsChanged();
    UPROPERTY(Transient) TObjectPtr<class UReelMenuPanel> MenuLayer;
    UPROPERTY(Transient) TObjectPtr<class UButton> CloseButton;
    TWeakObjectPtr<class UReelSessionSubsystem> RoomSubsystem;
    FDelegateHandle RoomsHandle;
    UPROPERTY(Transient) TObjectPtr<UReelOverlayController> Controller;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> CharacterText;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> HealthText;
    UPROPERTY(Transient) TObjectPtr<UProgressBar> HealthBar;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> RageText;
    UPROPERTY(Transient) TObjectPtr<UProgressBar> RageBar;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> WeaponText;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> AmmoText;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> CooldownsText;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> StateText;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> EncounterText;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> Crosshair;
    UPROPERTY(Transient) TObjectPtr<UBorder> Menu;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> MenuTitle;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> MenuBody;
    UPROPERTY(Transient) TObjectPtr<UVerticalBox> ActionRows;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> XPText;
    UPROPERTY(Transient) TObjectPtr<UProgressBar> XPBar;
    FString LastActions;
    FName ActivePanel;
    FReelOverlayData CachedData;
};
