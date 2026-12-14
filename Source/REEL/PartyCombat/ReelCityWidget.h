#pragma once
#include "PartyCombat/ReelGameplayInputWidget.h"
#include "Components/Button.h"
#include "ReelCityWidget.generated.h"
/** Pointer-only city affordance; keyboard shortcuts remain on the controller. */
UCLASS()
class REEL_API UReelCityPointerButton : public UButton
{
    GENERATED_BODY()
public:
    UReelCityPointerButton(const FObjectInitializer& ObjectInitializer=FObjectInitializer::Get());
};

UCLASS()
class REEL_API UReelCityWidget : public UReelGameplayInputWidget
{
    GENERATED_BODY()
public:
    UReelCityWidget(const FObjectInitializer& ObjectInitializer=FObjectInitializer::Get());
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
private:
    UFUNCTION() void OpenOnline();
    UFUNCTION() void EnterBattle();
};
