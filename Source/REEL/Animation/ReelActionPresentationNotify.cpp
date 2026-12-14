// Component-tag lifetime pattern adapted from Epic's AnimNotifyState_TimedNiagaraEffect.
// Copyright Epic Games, Inc. All Rights Reserved.
#include "Animation/ReelActionPresentationNotify.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/AudioComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Engine/World.h"

FName UReelActionPresentationNotify::ComponentTag() const
{
    FName Tag = GetFName();
    Tag.SetNumber(GetUniqueID());
    return Tag;
}
void UReelActionPresentationNotify::Cleanup(USkeletalMeshComponent* Mesh) const
{
    if (!Mesh) return;
    TArray<USceneComponent*> Children;
    Mesh->GetChildrenComponents(false, Children);
    for (USceneComponent* Child : Children)
    {
        if (!Child || !Child->ComponentHasTag(ComponentTag())) continue;
        // Imported draft emitters may loop; destroy at window end, including montage interruption.
        Child->DestroyComponent();
    }
}
void UReelActionPresentationNotify::NotifyBegin(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation,
    float Duration, const FAnimNotifyEventReference& Reference)
{
    Super::NotifyBegin(Mesh, Animation, Duration, Reference);
    if (!Mesh || !Mesh->GetWorld() || Mesh->GetWorld()->GetNetMode() == NM_DedicatedServer) return;
    Cleanup(Mesh);
    // Offset is actor-local: imported RWBY meshes have different corrective mesh rotations.
    const FVector WorldOffset = Mesh->GetOwner() ? Mesh->GetOwner()->GetActorTransform().TransformVectorNoScale(Offset) : Offset;
    const FVector WorldLocation = Mesh->GetOwner() ? Mesh->GetOwner()->GetActorLocation() + WorldOffset : Mesh->GetComponentLocation() + WorldOffset;
    for (UNiagaraSystem* Effect : Effects)
    {
        if (!Effect) continue;
        auto* Component = UNiagaraFunctionLibrary::SpawnSystemAttached(Effect, Mesh, NAME_None,
            Mesh->GetComponentTransform().InverseTransformPosition(WorldLocation), FRotator::ZeroRotator,
            EAttachLocation::KeepRelativeOffset, false, false);
        if (!Component) continue;
        Component->SetWorldScale3D(FVector(EffectScale));
        Component->ComponentTags.AddUnique(ComponentTag());
        Component->Activate(true);
    }
    if (!Sounds.IsEmpty())
    {
        USoundBase* Sound = Sounds[FMath::RandHelper(Sounds.Num())];
        if (auto* Audio = UGameplayStatics::SpawnSoundAttached(Sound, Mesh, NAME_None, FVector::ZeroVector,
            EAttachLocation::KeepRelativeOffset, true, .8f))
            Audio->ComponentTags.AddUnique(ComponentTag());
    }
}
void UReelActionPresentationNotify::NotifyEnd(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation,
    const FAnimNotifyEventReference& Reference)
{
    Cleanup(Mesh);
    Super::NotifyEnd(Mesh, Animation, Reference);
}
