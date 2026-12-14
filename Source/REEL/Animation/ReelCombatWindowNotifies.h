#pragma once
#include "Animation/AnimNotifies/AnimNotifyState.h"
#include "AnimNotifyState_MotionWarping.h"
#include "ReelCombatWindowNotifies.generated.h"
UCLASS() class REEL_API UReelComboWindowNotify : public UAnimNotifyState
{
    GENERATED_BODY()
public:
    virtual void NotifyBegin(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Anim, float Duration, const FAnimNotifyEventReference& Event) override;
    virtual void NotifyEnd(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Anim, const FAnimNotifyEventReference& Event) override;
};
UCLASS() class REEL_API UReelCancelWindowNotify : public UAnimNotifyState
{
    GENERATED_BODY()
public:
    virtual void NotifyBegin(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Anim, float Duration, const FAnimNotifyEventReference& Event) override;
    virtual void NotifyEnd(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Anim, const FAnimNotifyEventReference& Event) override;
};
UCLASS() class REEL_API UReelAttackWarpNotify : public UAnimNotifyState_MotionWarping
{
    GENERATED_BODY()
public:
    UReelAttackWarpNotify(const FObjectInitializer& Initializer);
};
