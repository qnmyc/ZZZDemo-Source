#include "PartyCombat/ReelActionRecovery.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "AbilitySystemComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimMontage.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"

void FReelActionRecovery::Begin(AReelPartyCharacter& Pawn, UAnimMontage* Montage, bool bFinishBeforeLocomotion,
    float MoveExitTime, float MoveExitBlend)
{
    Reset();
    auto* Anim = Pawn.GetMesh()->GetAnimInstance();
    auto* Instance = Anim && Montage ? Anim->GetActiveInstanceForMontage(Montage) : nullptr;
    if (!Instance) return;
    Tail = Montage;
    InstanceId = Instance->GetInstanceID();
    bReleasedInAir = Pawn.GetCharacterMovement()->IsFalling();
    // Gameplay can release before the dodge animation finishes. Preserve its
    // visual motion independently of input locks and invulnerability.
    bPreserveFullClip = bFinishBeforeLocomotion;
    LocomotionExitTime = MoveExitTime;
    LocomotionExitBlend = MoveExitBlend;
}

bool FReelActionRecovery::BlocksSprint(const AReelPartyCharacter& Pawn) const
{
    if (!bPreserveFullClip || !Tail.IsValid()) return false;
    const auto* Anim = Pawn.GetMesh()->GetAnimInstance();
    const auto* Instance = Anim ? Anim->GetActiveInstanceForMontage(Tail.Get()) : nullptr;
    return Instance && Instance->GetInstanceID() == InstanceId &&
        IsDodgeTailPending(Instance->GetPosition(), Tail->GetPlayLength(), LocomotionExitTime);
}

void FReelActionRecovery::Update(AReelPartyCharacter& Pawn)
{
    if (!Tail.IsValid()) return;
    auto* Anim = Pawn.GetMesh()->GetAnimInstance();
    auto* Instance = Anim ? Anim->GetActiveInstanceForMontage(Tail.Get()) : nullptr;
    // Replaying the same asset creates a new instance; an old tail must never stop it.
    if (!Instance || Instance->GetInstanceID() != InstanceId || Pawn.GetAction())
    {
        Reset();
        return;
    }
    const auto* Member = Pawn.GetMember();
    const auto* Move = Pawn.GetCharacterMovement();
    if (!Tail->bEnableAutoBlendOut && Instance->GetPosition() >= Tail->GetPlayLength() - KINDA_SMALL_NUMBER)
    {
        // Landing-held poses must not become permanent after the gameplay owner has finished.
        Stop(Pawn, Move->IsFalling() ? .1f : .3f);
        return;
    }
    if (!Member || !Member->IsAlive() || bReleasedInAir != Move->IsFalling())
    {
        Stop(Pawn, .1f); // Source landing/jump takes priority over the released attack.
    }
    else if (CanReleaseToMovement(!Move->IsFalling(),Pawn.GetCharacterControl()->IsMovementBlocked(),
        Move->GetCurrentAcceleration().SizeSquared2D()>0.f,bPreserveFullClip && BlocksSprint(Pawn)))
    {
        // Crossfade the last part of the dodge directly into locomotion. There is
        // no standing-pose wait between the visual tail and the pending sprint.
        // A root-motion montage with a stationary tail can itself hold Velocity
        // at zero. Waiting for speed before stopping that tail creates a deadlock.
        Stop(Pawn, bPreserveFullClip ? LocomotionExitBlend : .12f);
    }
}

void FReelActionRecovery::Stop(AReelPartyCharacter& Pawn, float BlendSeconds)
{
    auto* Anim = Pawn.GetMesh()->GetAnimInstance();
    auto* Montage = Tail.Get();
    auto* Instance = Anim && Montage ? Anim->GetActiveInstanceForMontage(Montage) : nullptr;
    if (Instance && Instance->GetInstanceID() == InstanceId)
    {
        auto* ASC = Pawn.GetAbilitySystemComponent();
        if (ASC && ASC->GetAvatarActor() == &Pawn && ASC->GetCurrentMontage() == Montage)
            ASC->CurrentMontageStop(BlendSeconds); // Authority publishes the stop to simulated proxies.
        else
            Anim->Montage_Stop(BlendSeconds,Montage); // GAS may already have cleared its montage at ability end.
    }
    Reset();
}

void FReelActionRecovery::Reset()
{
    Tail.Reset();
    InstanceId = INDEX_NONE;
    bReleasedInAir = false;
    bPreserveFullClip = false;
    LocomotionExitTime = -1.f;
    LocomotionExitBlend = DodgeLocomotionBlendSeconds;
}
