#pragma once
#include "CommonActivatableWidget.h"
#include "ReelBattleCompleteWidget.generated.h"

/** Non-modal completion prompt: movement remains under the player's control. */
UCLASS()
class REEL_API UReelBattleCompleteWidget : public UCommonActivatableWidget
{
    GENERATED_BODY()
public:
    UReelBattleCompleteWidget(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());
    virtual TOptional<FUIInputConfig> GetDesiredInputConfig() const override;
protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
private:
    UFUNCTION() void ReturnClicked();
};
