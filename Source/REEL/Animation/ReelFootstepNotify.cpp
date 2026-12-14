#include "Animation/ReelFootstepNotify.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyActionAbility.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "Components/AudioComponent.h"
#include "Sound/SoundAttenuation.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimNode_SequencePlayer.h"
#include "Animation/AnimSequenceBase.h"
#include "UObject/UnrealType.h"

namespace
{
    int32 MovementNotifyCalls = 0;
    int32 MovementNotifyEligible = 0;
    int32 MovementAudioStarted = 0;
    FString LastMovementAudioResult;
}
FString UReelFootstepNotify::GetPlaybackDiagnostics()
{
    FString Result = FString::Printf(TEXT("calls=%d eligible=%d started=%d last=%s"), MovementNotifyCalls,
        MovementNotifyEligible, MovementAudioStarted, *LastMovementAudioResult);
    if (GEngine)
        for (const auto& Context : GEngine->GetWorldContexts())
        {
            auto* World = Context.World();
            if (!World || !World->IsGameWorld()) continue;
            for (TActorIterator<AReelPartyCharacter> It(World); It; ++It)
            {
                const auto* Mesh = It->GetMesh();
                auto* Anim = Mesh ? Mesh->GetAnimInstance() : nullptr;
                if (!Anim) continue;
                Result += FString::Printf(TEXT("\nPawn=%s hidden=%d speed=%.1f action=%s"), *It->GetName(), It->IsHidden(), It->GetVelocity().Size2D(), *GetNameSafe(It->GetAction()));
                for (TFieldIterator<FStructProperty> Property(Anim->GetClass()); Property; ++Property)
                    if (Property->Struct->IsChildOf(FAnimNode_SequencePlayer::StaticStruct()))
                    {
                        const auto* Node = Property->ContainerPtrToValuePtr<FAnimNode_SequencePlayer>(Anim);
                        const auto* Sequence = Node->GetSequence();
                        Result += FString::Printf(TEXT("\n%s=%s notifies=%d"), *Property->GetName(), *GetPathNameSafe(Sequence), Sequence ? Sequence->Notifies.Num() : 0);
                    }
            }
        }
    return Result;
}

void UReelFootstepNotify::Notify(USkeletalMeshComponent* MeshComp, UAnimSequenceBase* Animation,
    const FAnimNotifyEventReference& EventReference)
{
    Super::Notify(MeshComp, Animation, EventReference);
    ++MovementNotifyCalls;
    auto* Pawn = MeshComp ? Cast<AReelPartyCharacter>(MeshComp->GetOwner()) : nullptr;
    const auto* Member = Pawn ? Pawn->GetMember() : nullptr;
    const auto* Data = Member ? Member->Definition.Get() : nullptr;
    UWorld* World = MeshComp ? MeshComp->GetWorld() : nullptr;
    if (!World || !World->IsGameWorld() || World->GetNetMode() == NM_DedicatedServer ||
        !Pawn || !Data || Pawn->IsHidden() || Pawn->GetAction() ||
        !Pawn->GetCharacterMovement()->IsMovingOnGround() || Pawn->GetVelocity().SizeSquared2D() < 100.f)
    {
        LastMovementAudioResult = TEXT("Rejected by world, owner, action or movement gate");
        return;
    }

    const bool bSourceEvent=!SourceAudio.Clips.IsEmpty();
    const auto& Layer = bSourceEvent ? SourceAudio : SoundKind == 1 ? Data->AnbiSprintFootsteps : SoundKind == 2 ? Data->AnbiSprintArmor : Data->FootstepAudio;
    if (Layer.Clips.IsEmpty() || !Pawn->ConsumeFootstepCue(SoundKind,!bSourceEvent))
    {
        LastMovementAudioResult = Layer.Clips.IsEmpty() ? TEXT("Missing clips") : TEXT("Gait or duplicate cue");
        return;
    }
    ++MovementNotifyEligible;
    USoundBase* Sound = Layer.Clips[FMath::RandHelper(Layer.Clips.Num())];
    if (!Sound) return;
    FSoundAttenuationSettings Settings;
    Settings.bAttenuate = !Pawn->IsLocallyControlled();
    Settings.bSpatialize = !Pawn->IsLocallyControlled();
    Settings.DistanceAlgorithm = EAttenuationDistanceModel::Custom;
    Settings.AttenuationShape = EAttenuationShape::Sphere;
    Settings.AttenuationShapeExtents = FVector::ZeroVector;
    Settings.FalloffDistance = Layer.MaxDistance;
    for (const FVector4& Point : Layer.DistanceCurve)
    {
        auto* Curve = Settings.CustomAttenuationCurve.GetRichCurve();
        auto& Key = Curve->GetKey(Curve->AddKey(Point.X, Point.Y));
        Key.InterpMode = RCIM_Cubic;
        Key.TangentMode = RCTM_User;
        Key.ArriveTangent = Point.Z;
        Key.LeaveTangent = Point.W;
    }
    // Use the same audio-device creation path as action sounds and Aura's attached audio.
    // The component owns the settings reference and stops when this Pawn is destroyed.
    auto* Attenuation = NewObject<USoundAttenuation>(Pawn);
    Attenuation->Attenuation = Settings;
    auto* Audio = UGameplayStatics::SpawnSoundAttached(Sound, MeshComp, NAME_None, FVector::ZeroVector,
        EAttachLocation::KeepRelativeOffset, true, Layer.Volume, Layer.Pitch, 0.f, Attenuation);
    if (Audio && Audio->IsPlaying())
    {
        ++MovementAudioStarted;
        LastMovementAudioResult = Sound->GetName();
        Audio->ComponentTags.Add(TEXT("ReelMovementAudio"));
    }
    else LastMovementAudioResult = TEXT("Audio device did not start component");
}
