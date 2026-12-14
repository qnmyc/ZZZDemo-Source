#pragma once
#include "CommonActivatableWidget.h"
#include "ReelGameplayInputWidget.generated.h"

/** Shared gameplay input root for city and combat; modal widgets retain priority. */
UCLASS()
class REEL_API UReelGameplayInputWidget : public UCommonActivatableWidget
{
    GENERATED_BODY()
public:
    UReelGameplayInputWidget(const FObjectInitializer& ObjectInitializer=FObjectInitializer::Get());
    virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;
    void SetCursorInteraction(bool bEnabled);
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
private:
    bool bCursorInteraction = false;
};
