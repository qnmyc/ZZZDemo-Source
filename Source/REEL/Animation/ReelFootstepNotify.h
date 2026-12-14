#pragma once

#include "Animation/AnimNotifies/AnimNotify.h"
#include "PartyCombat/ReelEnemyHitAudio.h"
#include "ReelFootstepNotify.generated.h"

/** RWBY Step events: local cosmetic audio driven by the actual walk/run pose. */
UCLASS(DisplayName="REEL Source Footstep")
class REEL_API UReelFootstepNotify : public UAnimNotify
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintPure, Category="REEL|Diagnostics") static FString GetPlaybackDiagnostics();
    /** 0: RWBY walk/run, 1: Anbi sprint step, 2: Anbi sprint armor. */
    UPROPERTY(EditAnywhere, Category="Audio", meta=(ClampMin="0", ClampMax="2")) uint8 SoundKind = 0;
    /** Fresh source event variants for this exact walk/run contact. */
    UPROPERTY(EditAnywhere, Category="Audio") FReelEnemyHitSoundLayer SourceAudio;
    virtual void Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
        const FAnimNotifyEventReference& EventReference) override;
};
