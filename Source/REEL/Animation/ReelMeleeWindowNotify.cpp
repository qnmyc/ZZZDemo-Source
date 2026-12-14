#include "Animation/ReelMeleeWindowNotify.h"
#include "Combat/ReelCombatComponent.h"
#include "Components/SkeletalMeshComponent.h"
namespace
{
UReelCombatComponent* CombatFor(USkeletalMeshComponent* Mesh)
{
    return Mesh && Mesh->GetOwner() ? Mesh->GetOwner()->FindComponentByClass<UReelCombatComponent>() : nullptr;
}
}
void UReelMeleeWindowNotify::NotifyBegin(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation, float Duration, const FAnimNotifyEventReference& Event)
{
    if (auto* Combat = CombatFor(Mesh)) Combat->OpenHitWindow();
}
void UReelMeleeWindowNotify::NotifyTick(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation, float DeltaTime, const FAnimNotifyEventReference& Event)
{
    if (auto* Combat = CombatFor(Mesh)) Combat->TraceHitWindow();
}
void UReelMeleeWindowNotify::NotifyEnd(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& Event)
{
    if (auto* Combat = CombatFor(Mesh)) Combat->CloseHitWindow();
}
