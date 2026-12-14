#include "Animation/ReelSourcePresentation.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimInstance.h"
#include "GameFramework/PlayerController.h"

AReelSourceEffect::AReelSourceEffect()
{
    PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("EffectRoot")));
    SetActorEnableCollision(false);
}
void AReelSourceEffect::PlayCue(USkeletalMeshComponent* Mesh, const FTransform& BodyFrame, const FReelSourceCue& Cue)
{
    if (!Mesh || !Mesh->GetOwner() || !Mesh->GetWorld() || Mesh->GetWorld()->GetNetMode() == NM_DedicatedServer) return;
    if (Cue.bWaitForLanding)
    {
        FActorSpawnParameters Params;
        Params.Owner = Mesh->GetOwner();
        Params.ObjectFlags |= RF_Transient;
        if (auto* Pending = Mesh->GetWorld()->SpawnActor<AReelSourceEffect>(StaticClass(), BodyFrame, Params))
        {
            Pending->PendingCue = Cue;
            Pending->PendingCue.bWaitForLanding = false;
            Pending->PendingMesh = Mesh;
            Pending->bWaitingForLanding = true;
            Pending->SetLifeSpan(10.f);
        }
        return;
    }
    const bool bSocket = !Cue.Socket.IsNone() && Mesh->DoesSocketExist(Cue.Socket);
    FTransform Origin = bSocket ? Mesh->GetSocketTransform(Cue.Socket) : BodyFrame;
    if (bSocket && Cue.bSocketLocationOnly) Origin.SetRotation(BodyFrame.GetRotation());
    Origin.SetScale3D(FVector::OneVector);
    const FTransform WorldTransform = Cue.Transform * Origin;
    if (Cue.Effect && !Cue.Effect->Parts.IsEmpty())
    {
        FActorSpawnParameters Params;
        Params.Owner = Mesh->GetOwner();
        Params.ObjectFlags |= RF_Transient;
        auto* Effect = Mesh->GetWorld()->SpawnActor<AReelSourceEffect>(StaticClass(), WorldTransform, Params);
        if (Effect)
        {
            if (Cue.bAttached)
            {
                const bool bAttachToSocket = bSocket && !Cue.bSocketLocationOnly;
                Effect->AttachToComponent(bAttachToSocket ? Mesh : Mesh->GetOwner()->GetRootComponent(),
                    FAttachmentTransformRules::KeepWorldTransform, bAttachToSocket ? Cue.Socket : NAME_None);
            }
            Effect->Initialize(Cue.Effect, Cue.EmissionSecondsOverride);
        }
    }
    if (!Cue.Sounds.IsEmpty())
    {
        // RWBY's one-shot SoundInstance survives the action's Cancel/recovery boundary.
        UGameplayStatics::SpawnSoundAtLocation(Mesh, Cue.Sounds[FMath::RandHelper(Cue.Sounds.Num())],
            WorldTransform.GetLocation(), FRotator::ZeroRotator, .8f);
    }
}
void AReelSourceEffect::Initialize(UReelSourceEffectData* InData, float InEmissionSecondsOverride)
{
    Data = InData;
    EmissionSecondsOverride = InEmissionSecondsOverride;
    for (const auto& Part : Data->Parts)
    {
        UStaticMeshComponent* Visual = nullptr;
        UNiagaraComponent* Particle = nullptr;
        if (Part.Mesh && Part.Material)
        {
            Visual = NewObject<UStaticMeshComponent>(this);
            Visual->SetupAttachment(GetRootComponent());
            Visual->SetStaticMesh(Part.Mesh);
            Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Visual->SetCastShadow(false);
            Visual->SetCanEverAffectNavigation(false);
            Visual->RegisterComponent();
            Visual->CreateDynamicMaterialInstance(0, Part.Material);
        }
        if (Part.Particle && !Part.Frames.IsEmpty())
        {
            Particle = UNiagaraFunctionLibrary::SpawnSystemAttached(Part.Particle, GetRootComponent(), NAME_None,
                Part.Frames[0].GetLocation(), Part.Frames[0].Rotator(), EAttachLocation::KeepRelativeOffset, false, false);
            if (Particle)
            {
                Particle->SetRelativeScale3D(Part.Frames[0].GetScale3D());
                Particle->Activate(true);
            }
        }
        Meshes.Add(Visual);
        Particles.Add(Particle);
        StoppedEmission.Add(false);
    }
    SetLifeSpan(FMath::Clamp(Data->Lifetime, .01f, 10.f));
    Tick(0.f);
}
void AReelSourceEffect::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bWaitingForLanding)
    {
        const auto* Character = Cast<ACharacter>(GetOwner());
        if (!Character || !PendingMesh.IsValid()) { Destroy(); return; }
        const auto* AnimInstance = PendingMesh->GetAnimInstance();
        if (PendingCue.CancelWithMontage && (!AnimInstance || !AnimInstance->Montage_IsPlaying(PendingCue.CancelWithMontage)))
        {
            Destroy();
            return;
        }
        if (!Character->GetCharacterMovement()->IsMovingOnGround()) return;
        LandedSeconds += DeltaSeconds;
        if (LandedSeconds >= .1f)
        {
            PlayCue(PendingMesh.Get(), Character->GetActorTransform(), PendingCue);
            Destroy();
        }
        return;
    }
    if (!Data || !IsValid(GetOwner())) { Destroy(); return; }
    Age += DeltaSeconds;
    for (int32 Index = 0; Index < Data->Parts.Num(); ++Index)
    {
        const auto& Part = Data->Parts[Index];
        if (!Part.Frames.IsEmpty())
        {
            const float Frame = FMath::Clamp(Age * Data->SampleRate, 0.f, float(Part.Frames.Num() - 1));
            const int32 First = FMath::FloorToInt(Frame);
            const int32 Last = FMath::Min(First + 1, Part.Frames.Num() - 1);
            FTransform Transform;
            if(!FReelSourceEffectPart::BlendFrames(Part.Frames[First],Part.Frames[Last],Frame-First,Transform))
            {
                if(auto* Visual=Meshes[Index].Get()) Visual->SetVisibility(false);
                continue;
            }
            if (auto* Visual = Meshes[Index].Get())
            {
                Visual->SetRelativeTransform(Transform);
                if (Part.bFaceCamera)
                    if (auto* PC = GetWorld()->GetFirstPlayerController(); PC && PC->IsLocalController())
                    {
                        FVector CameraLocation; FRotator CameraRotation;
                        PC->GetPlayerViewPoint(CameraLocation, CameraRotation);
                        const FQuat Facing = (CameraLocation - Visual->GetComponentLocation()).Rotation().Quaternion();
                        Visual->SetWorldRotation(Facing * FQuat(FVector::ForwardVector, Transform.Rotator().Roll * PI / 180.f));
                    }
                if (Part.Colors.IsValidIndex(Last))
                    if (auto* Material = Cast<UMaterialInstanceDynamic>(Visual->GetMaterial(0)))
                        Material->SetVectorParameterValue(TEXT("SourceTint"), FMath::Lerp(Part.Colors[First], Part.Colors[Last], Frame - First));
            }
            if (auto* Particle = Particles[Index].Get()) Particle->SetRelativeTransform(Transform);
        }
        const float StopAt = EmissionSecondsOverride >= 0.f ? FMath::Min(Part.EmissionSeconds, EmissionSecondsOverride) : Part.EmissionSeconds;
        if (auto* Particle = Particles[Index].Get(); Particle && Age >= StopAt && !StoppedEmission[Index])
        {
            Particle->Deactivate();
            StoppedEmission[Index] = true;
        }
    }
}
void AReelSourceEffect::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    // Finite effects may outlive their casting montage, but never their local owner.
    for (const auto& Particle : Particles) if (IsValid(Particle)) Particle->DestroyComponent();
    Super::EndPlay(EndPlayReason);
}
void UReelSourcePresentationNotify::Notify(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation,
    const FAnimNotifyEventReference& EventReference)
{
    Super::Notify(Mesh, Animation, EventReference);
    if (Mesh && Mesh->GetOwner())
    {
        FReelSourceCue InstanceCue = Cue;
        if (Cue.bWaitForLanding) InstanceCue.CancelWithMontage = Cast<UAnimMontage>(Animation);
        AReelSourceEffect::PlayCue(Mesh, Mesh->GetOwner()->GetActorTransform(), InstanceCue);
    }
}
