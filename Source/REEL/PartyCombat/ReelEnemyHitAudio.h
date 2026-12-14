#pragma once
#include "CoreMinimal.h"
#include "ReelEnemyHitAudio.generated.h"

class USoundBase;

/** One original SoundEffect, including its prefab pitch and distance envelope. */
USTRUCT(BlueprintType)
struct FReelEnemyHitSoundLayer
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<TObjectPtr<USoundBase>> Clips;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Volume = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float Pitch = 1.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly) float MaxDistance = 15000.f;
    // Unity curve: normalized distance, volume, arrive slope, leave slope.
    UPROPERTY(EditAnywhere, BlueprintReadOnly) TArray<FVector4> DistanceCurve;
};
