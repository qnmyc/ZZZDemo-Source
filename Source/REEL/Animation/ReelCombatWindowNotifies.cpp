#include "Animation/ReelCombatWindowNotifies.h"
#include "Combat/ReelCombatComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "RootMotionModifier_SkewWarp.h"
namespace
{
UReelCombatComponent* Combat(USkeletalMeshComponent* Mesh) { return Mesh && Mesh->GetOwner() ? Mesh->GetOwner()->FindComponentByClass<UReelCombatComponent>() : nullptr; }
}
void UReelComboWindowNotify::NotifyBegin(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Anim, float Duration, const FAnimNotifyEventReference& Event)
{ if (auto* C = Combat(Mesh)) C->SetComboWindow(true); }
void UReelComboWindowNotify::NotifyEnd(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Anim, const FAnimNotifyEventReference& Event)
{ if (auto* C = Combat(Mesh)) C->SetComboWindow(false); }
void UReelCancelWindowNotify::NotifyBegin(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Anim, float Duration, const FAnimNotifyEventReference& Event)
{ if (auto* C = Combat(Mesh)) C->SetCancelWindow(true); }
void UReelCancelWindowNotify::NotifyEnd(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Anim, const FAnimNotifyEventReference& Event)
{ if (auto* C = Combat(Mesh)) C->SetCancelWindow(false); }
UReelAttackWarpNotify::UReelAttackWarpNotify(const FObjectInitializer& Initializer) : Super(Initializer)
{
    auto* Warp = CreateDefaultSubobject<URootMotionModifier_SkewWarp>(TEXT("AttackWarpModifier"));
    Warp->WarpTargetName = TEXT("AttackTarget");
    Warp->bWarpTranslation = true; Warp->bWarpRotation = true;
    RootMotionModifier = Warp;
}
