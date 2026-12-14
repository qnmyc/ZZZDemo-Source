#pragma once

#include "Kismet/BlueprintFunctionLibrary.h"
#include "ReelAIAssetLibrary.generated.h"

UCLASS()
class REEL_API UReelAIAssetLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static FString PrepareCombatAI();
};
