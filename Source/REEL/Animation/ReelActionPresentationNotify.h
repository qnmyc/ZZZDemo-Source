#pragma once
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "ReelActionPresentationNotify.generated.h"
class UNiagaraSystem;
class USoundBase;

/** Presentation follows the GAS replicated montage; no client damage or duplicate multicast. */
UCLASS(meta=(DisplayName="REEL Action FX and SFX"))
class REEL_API UReelActionPresentationNotify : public UAnimNotifyState
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere, Category="Presentation") TArray<TObjectPtr<UNiagaraSystem>> Effects;
    UPROPERTY(EditAnywhere, Category="Presentation") TArray<TObjectPtr<USoundBase>> Sounds;
    UPROPERTY(EditAnywhere, Category="Presentation") FVector Offset = FVector(70,0,20);
    UPROPERTY(EditAnywhere, Category="Presentation") float EffectScale = 1.f;
    virtual void NotifyBegin(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation, float Duration, const FAnimNotifyEventReference& Reference) override;
    virtual void NotifyEnd(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& Reference) override;
private:
    FName ComponentTag() const;
    void Cleanup(USkeletalMeshComponent* Mesh) const;
};
