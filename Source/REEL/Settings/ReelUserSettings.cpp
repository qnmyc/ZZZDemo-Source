#include "Settings/ReelUserSettings.h"
#include "Engine/Engine.h"
UReelUserSettings* UReelUserSettings::Get() { return GEngine ? Cast<UReelUserSettings>(GEngine->GetGameUserSettings()) : nullptr; }
void UReelUserSettings::SetToDefaults()
{
    Super::SetToDefaults();
    LookSensitivity = 1.f;
}
void UReelUserSettings::CycleLookSensitivity()
{
    LookSensitivity = GetLookSensitivity() >= 3.f ? .25f : GetLookSensitivity() + .25f;
}
