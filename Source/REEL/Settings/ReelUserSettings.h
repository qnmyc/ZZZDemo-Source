#pragma once
#include "GameFramework/GameUserSettings.h"
#include "ReelUserSettings.generated.h"

/** Lyra SettingsLocal pattern: machine preferences are independent of host-owned SaveGame progress. */
UCLASS(Config=GameUserSettings)
class REEL_API UReelUserSettings : public UGameUserSettings
{
    GENERATED_BODY()
public:
    static UReelUserSettings* Get();
    virtual void SetToDefaults() override;
    float GetLookSensitivity() const { return FMath::Clamp(LookSensitivity, .25f, 3.f); }
    void CycleLookSensitivity();
private:
    UPROPERTY(Config) float LookSensitivity = 1.f;
};
