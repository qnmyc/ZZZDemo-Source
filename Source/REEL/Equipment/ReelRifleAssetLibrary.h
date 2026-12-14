#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "ReelRifleAssetLibrary.generated.h"

/** Bounded editor operation exposed to the project's MCP authoring tools. */
UCLASS()
class REEL_API UReelRifleAssetLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category="REEL|Editor")
    static FString ImportLyraRifle();
    UFUNCTION(BlueprintCallable, Category="REEL|Editor")
    static FString BuildRifleAnimationBlueprint();
};
