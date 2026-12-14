// Copyright Epic Games, Inc. All Rights Reserved.

#include "ReelCharacterMovementComponent.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystemGlobals.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "PartyCombat/ReelPartyTags.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyActionAbility.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ReelCharacterMovementComponent)

UE_DEFINE_GAMEPLAY_TAG(TAG_Reel_MovementStopped, "State.MovementStopped");

FVector UReelCharacterMovementComponent::CalcAnimRootMotionVelocity(const FVector& Delta, float Seconds, const FVector& Current) const
{
    FVector Result = Super::CalcAnimRootMotionVelocity(Delta, Seconds, Current);
    const auto* Pawn = Cast<AReelPartyCharacter>(CharacterOwner);
    if (Pawn && IsMovingOnGround() && Seconds>0.f && (Pawn->HasAuthority() || Pawn->IsLocallyControlled()))
        if (const auto* Action = Pawn->GetAction(); Action && Action->GetKind()==EReelPartyAction::Chain)
            Result += Action->ChainApproachVelocity(Delta,Seconds);
    return Result;
}

// UE CharacterMovement saved moves retain the speed used by each predicted
// step. Do not combine a walk step with a sprint step across the transition.
class FReelSavedMove : public FSavedMove_Character
{
public:
    bool bSprint = false;
    bool bCityWalk = false;
    FReelGroundState GroundStart;
    FReelSprintState SprintStart;
    virtual void Clear() override { Super::Clear(); bSprint = false; bCityWalk=false; GroundStart.Reset(); SprintStart.Reset(); }
    virtual uint8 GetCompressedFlags() const override
    {
        return Super::GetCompressedFlags() | (bSprint ? FLAG_Custom_0 : 0) | (bCityWalk ? FLAG_Custom_1 : 0);
    }
    virtual bool CanCombineWith(const FSavedMovePtr& Other, ACharacter* Character, float MaxDelta) const override
    {
        const auto* Next=static_cast<const FReelSavedMove*>(Other.Get());
        return GroundStart.Pose==Next->GroundStart.Pose && GroundStart.Generation==Next->GroundStart.Generation &&
            SprintStart.bPendingFromDodge == Next->SprintStart.bPendingFromDodge &&
            bSprint == Next->bSprint && bCityWalk == Next->bCityWalk &&
            Super::CanCombineWith(Other, Character, MaxDelta);
    }
    virtual void SetMoveFor(ACharacter* Character, float Delta, const FVector& Accel,
        FNetworkPredictionData_Client_Character& Data) override
    {
        const auto* Fighter = Cast<AReelPartyCharacter>(Character);
        if (Fighter)
        {
            GroundStart=Fighter->GetCharacterControl()->GetGroundPredictionState();
            SprintStart=Fighter->GetCharacterControl()->GetSprintPredictionState();
        }
        bSprint = Fighter && Fighter->IsSprinting();
        bCityWalk=Fighter && Fighter->IsInMainWorld() && !Fighter->IsCityRunning();
        CastChecked<UReelCharacterMovementComponent>(Character->GetCharacterMovement())->bSavedCityWalk=bCityWalk;
        CastChecked<UReelCharacterMovementComponent>(Character->GetCharacterMovement())->bSavedSprint = bSprint;
        // Super snapshots GetMaxSpeed, which must see this move's gait.
        Super::SetMoveFor(Character, Delta, Accel, Data);
    }
    virtual void PrepMoveFor(ACharacter* Character) override
    {
        Super::PrepMoveFor(Character);
        RestorePrediction(Character);
        CastChecked<UReelCharacterMovementComponent>(Character->GetCharacterMovement())->bSavedCityWalk=bCityWalk;
        CastChecked<UReelCharacterMovementComponent>(Character->GetCharacterMovement())->bSavedSprint = bSprint;
    }
    virtual void CombineWith(const FSavedMove_Character* OldMove,ACharacter* Character,APlayerController* PC,const FVector& OldStartLocation) override
    {
        Super::CombineWith(OldMove,Character,PC,OldStartLocation);
        GroundStart=static_cast<const FReelSavedMove*>(OldMove)->GroundStart;
        SprintStart=static_cast<const FReelSavedMove*>(OldMove)->SprintStart;
        RestorePrediction(Character);
    }
private:
    void RestorePrediction(ACharacter* Character) const
    {
        if (auto* Fighter=Cast<AReelPartyCharacter>(Character))
        {
            Fighter->GetCharacterControl()->GetGroundPredictionState()=GroundStart;
            Fighter->GetCharacterControl()->RestoreSprintPredictionState(SprintStart);
        }
    }
    using Super = FSavedMove_Character;
};

class FReelClientPrediction : public FNetworkPredictionData_Client_Character
{
public:
    explicit FReelClientPrediction(const UCharacterMovementComponent& Move)
        : FNetworkPredictionData_Client_Character(Move) {}
    virtual FSavedMovePtr AllocateNewMove() override { return MakeShared<FReelSavedMove>(); }
};

FNetworkPredictionData_Client* UReelCharacterMovementComponent::GetPredictionData_Client() const
{
    if (!ClientPredictionData)
    {
        auto* MutableThis = const_cast<UReelCharacterMovementComponent*>(this);
        MutableThis->ClientPredictionData = new FReelClientPrediction(*this);
    }
    return ClientPredictionData;
}

void UReelCharacterMovementComponent::UpdateFromCompressedFlags(uint8 Flags)
{
    Super::UpdateFromCompressedFlags(Flags);
    bSavedSprint = (Flags & FSavedMove_Character::FLAG_Custom_0) != 0;
    bSavedCityWalk = (Flags & FSavedMove_Character::FLAG_Custom_1) != 0;
    // Consume the gait at the same timestamp as its acceleration. Replaying a
    // historical move on the owner must never overwrite the latest key state.
    if (auto* Fighter=Cast<AReelPartyCharacter>(CharacterOwner);
        Fighter && Fighter->HasAuthority() && Fighter->IsInMainWorld())
        Fighter->SetCityRunning(!bSavedCityWalk);
}

void UReelCharacterMovementComponent::MoveAutonomous(float Stamp,float Delta,uint8 Flags,const FVector& NewAccel)
{
    TGuardValue<bool> Scope(bProcessingNetworkMove,true);
    Super::MoveAutonomous(Stamp,Delta,Flags,NewAccel);
}

bool UReelCharacterMovementComponent::IsWalkingMove() const
{
    const auto* Fighter=Cast<AReelPartyCharacter>(CharacterOwner);
    if (!Fighter || !Fighter->IsInMainWorld()) return false;
    return bProcessingNetworkMove
        ? bSavedCityWalk : !Fighter->IsCityRunning();
}

bool UReelCharacterMovementComponent::IsSprintMove() const
{
    const auto* Fighter=Cast<AReelPartyCharacter>(CharacterOwner);
    if (!Fighter || Fighter->IsInMainWorld() || Fighter->IsAssistApproaching() || Fighter->GetAction()) return false;
    if (Fighter->GetLocalRole()==ROLE_AutonomousProxy) return bSavedSprint;
    // A received sprint bit requests this gait, it cannot grant eligibility.
    return Fighter->IsSprinting() && (!bProcessingNetworkMove || bSavedSprint);
}

void UReelCharacterMovementComponent::OnClientCorrectionReceived(FNetworkPredictionData_Client_Character& ClientData,
    float Stamp,FVector Location,FVector NewVelocity,FMovementBaseInterfaceData* Base,FName Bone,bool bHasBase,
    bool bRelative,uint8 ServerMode,FVector ServerGravity)
{
    Super::OnClientCorrectionReceived(ClientData,Stamp,Location,NewVelocity,Base,Bone,bHasBase,bRelative,ServerMode,ServerGravity);
    const auto* Fighter=Cast<AReelPartyCharacter>(CharacterOwner);
    if (!Fighter || !GetWorld() || GetWorld()->GetRealTimeSeconds()-LastCorrectionLog<.5) return;
    LastCorrectionLog=GetWorld()->GetRealTimeSeconds();
    UE_LOG(LogTemp,Display,TEXT("ReelMove correction pawn=%s stamp=%.3f client=%s server=%s relative=%d mode=%d/%d speed=%.0f action=%s"),
        *GetNameSafe(Fighter),Stamp,*Fighter->GetActorLocation().ToCompactString(),*Location.ToCompactString(),
        bRelative,int32(MovementMode.GetValue()),int32(ServerMode),GetMaxSpeed(),*GetNameSafe(Fighter->GetAction()));
}

namespace ReelCharacter
{
	static float GroundTraceDistance = 100000.0f;
	FAutoConsoleVariableRef CVar_GroundTraceDistance(TEXT("ReelCharacter.GroundTraceDistance"), GroundTraceDistance, TEXT("Distance to trace down when generating ground information."), ECVF_Cheat);
};


UReelCharacterMovementComponent::UReelCharacterMovementComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
}

void UReelCharacterMovementComponent::SimulateMovement(float DeltaTime)
{
	if (bHasReplicatedAcceleration)
	{
		// Preserve our replicated acceleration
		const FVector OriginalAcceleration = Acceleration;
		Super::SimulateMovement(DeltaTime);
		Acceleration = OriginalAcceleration;
	}
	else
	{
		Super::SimulateMovement(DeltaTime);
	}
}

bool UReelCharacterMovementComponent::CanAttemptJump() const
{
	// REEL keeps its existing jump/crouch eligibility; only the movement data path is ported.
	return Super::CanAttemptJump(); // Falling included for double-jump and non-zero jump hold time, but validated by character.
}

FVector UReelCharacterMovementComponent::NewFallVelocity(const FVector& InitialVelocity, const FVector& Gravity, float DeltaTime) const
{
	if (!bUseSourceGravity || Gravity.IsNearlyZero()) return Super::NewFallVelocity(InitialVelocity, Gravity, DeltaTime);
	const FVector Down = Gravity.GetSafeNormal();
	const double Previous = FVector::DotProduct(InitialVelocity, Down);
	// Continuous-time adaptation of BaseCharacter.Update's per-frame Lerp. No extra state:
	// UE saved moves, gravity substeps and simulated proxies all consume the same velocity.
	const double Next = 6500. + (Previous - 6500.) * FMath::Exp(-FMath::Max(0.f, DeltaTime));
	return InitialVelocity + Down * (Next - Previous);
}

void UReelCharacterMovementComponent::InitializeComponent()
{
	Super::InitializeComponent();
}

const FReelCharacterGroundInfo& UReelCharacterMovementComponent::GetGroundInfo()
{
	if (!CharacterOwner || (GFrameCounter == CachedGroundInfo.LastUpdateFrame))
	{
		return CachedGroundInfo;
	}

	if (MovementMode == MOVE_Walking)
	{
		CachedGroundInfo.GroundHitResult = CurrentFloor.HitResult;
		CachedGroundInfo.GroundDistance = 0.0f;
	}
	else
	{
		const UCapsuleComponent* CapsuleComp = CharacterOwner->GetCapsuleComponent();
		check(CapsuleComp);

		const float CapsuleHalfHeight = CapsuleComp->GetUnscaledCapsuleHalfHeight();
		const ECollisionChannel CollisionChannel = (UpdatedComponent ? UpdatedComponent->GetCollisionObjectType() : ECC_Pawn);
		const FVector TraceStart(GetActorLocation());
		const FVector TraceEnd(TraceStart.X, TraceStart.Y, (TraceStart.Z - ReelCharacter::GroundTraceDistance - CapsuleHalfHeight));

		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ReelCharacterMovementComponent_GetGroundInfo), false, CharacterOwner);
		FCollisionResponseParams ResponseParam;
		InitCollisionParams(QueryParams, ResponseParam);

		FHitResult HitResult;
		GetWorld()->LineTraceSingleByChannel(HitResult, TraceStart, TraceEnd, CollisionChannel, QueryParams, ResponseParam);

		CachedGroundInfo.GroundHitResult = HitResult;
		CachedGroundInfo.GroundDistance = ReelCharacter::GroundTraceDistance;

		if (MovementMode == MOVE_NavWalking)
		{
			CachedGroundInfo.GroundDistance = 0.0f;
		}
		else if (HitResult.bBlockingHit)
		{
			CachedGroundInfo.GroundDistance = FMath::Max((HitResult.Distance - CapsuleHalfHeight), 0.0f);
		}
	}

	CachedGroundInfo.LastUpdateFrame = GFrameCounter;

	return CachedGroundInfo;
}

void UReelCharacterMovementComponent::SetReplicatedAcceleration(const FVector& InAcceleration)
{
	bHasReplicatedAcceleration = true;
	Acceleration = InAcceleration;
}

FRotator UReelCharacterMovementComponent::GetDeltaRotation(float DeltaTime) const
{
    if (const auto* Fighter = Cast<AReelPartyCharacter>(CharacterOwner); Fighter && Fighter->IsCameraEntering())
        return FRotator::ZeroRotator;
	if (UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner()))
	{
        const auto* Fighter=Cast<AReelPartyCharacter>(CharacterOwner);
        const auto* Action=Fighter ? Fighter->GetAction() : nullptr;
        const bool bActionStopped=Fighter ? (Action && Action->HasLocomotionConstraint(TAG_Reel_MovementStopped)) : ASC->HasMatchingGameplayTag(TAG_Reel_MovementStopped);
        if (bActionStopped || ASC->HasMatchingGameplayTag(ReelTags::State_Dead) || ASC->HasMatchingGameplayTag(ReelTags::State_Stunned))
		{
			return FRotator(0,0,0);
		}
	}

	FRotator Result=Super::GetDeltaRotation(DeltaTime);
    if (const auto* Fighter=Cast<AReelPartyCharacter>(CharacterOwner))
    {
        float Step=0.f,Target=0.f;
        const float Desired=Acceleration.IsNearlyZero() ? CharacterOwner->GetActorRotation().Yaw : Acceleration.Rotation().Yaw;
        if (Fighter->GetCharacterControl()->GetGroundRotation(DeltaTime,Desired,Step,Target)) Result.Yaw=Step;
    }
	return Result;
}

FRotator UReelCharacterMovementComponent::ComputeOrientToMovementRotation(const FRotator& CurrentRotation,float DeltaTime,FRotator& DeltaRotation) const
{
    FRotator Result=Super::ComputeOrientToMovementRotation(CurrentRotation,DeltaTime,DeltaRotation);
    if (const auto* Fighter=Cast<AReelPartyCharacter>(CharacterOwner))
    {
        float Step=0.f,Target=0.f;
        if (Fighter->GetCharacterControl()->GetGroundRotation(DeltaTime,Result.Yaw,Step,Target))
        { Result.Yaw=Target; DeltaRotation.Yaw=Step; }
    }
    return Result;
}

float UReelCharacterMovementComponent::GetMaxSpeed() const
{
	if (UAbilitySystemComponent* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner()))
	{
        const auto* Fighter=Cast<AReelPartyCharacter>(CharacterOwner);
        const auto* Action=Fighter ? Fighter->GetAction() : nullptr;
        const bool bActionStopped=Fighter ? (Action && Action->HasLocomotionConstraint(TAG_Reel_MovementStopped)) : ASC->HasMatchingGameplayTag(TAG_Reel_MovementStopped);
        if (bActionStopped || ASC->HasMatchingGameplayTag(ReelTags::State_Dead) || ASC->HasMatchingGameplayTag(ReelTags::State_Stunned))
		{
			return 0;
		}
	}

	const auto* Fighter = Cast<AReelPartyCharacter>(CharacterOwner);
    const float BaseSpeed = Fighter ? Fighter->GetCharacterControl()->GetRunSpeed(Super::GetMaxSpeed()) : Super::GetMaxSpeed();
    if (IsWalkingMove()) return Fighter->GetCharacterControl()->GetWalkSpeed();
    if (IsMovingOnGround() && IsSprintMove())
	{
		return BaseSpeed * Fighter->GetCharacterControl()->GetSprintMultiplier();
	}
	return BaseSpeed;
}

bool UReelCharacterMovementComponent::IsAttackDirectionOnly() const
{
    if (const auto* Fighter = Cast<AReelPartyCharacter>(CharacterOwner))
    {
        if (Fighter->IsCameraEntering()) return true;
        const auto* Action=Fighter->GetAction();
        // Released predicted effects may outlive their action for a replication
        // frame. Only the current action/window may suppress player locomotion.
        return Action && Action->HasLocomotionConstraint(ReelPartyTags::State_AttackDirectionOnly);
    }
	const auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(GetOwner());
	return ASC && ASC->HasMatchingGameplayTag(ReelPartyTags::State_AttackDirectionOnly);
}

void UReelCharacterMovementComponent::CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration)
{
	if (IsAttackDirectionOnly() && HasValidData() && !HasAnimRootMotion() &&
		CharacterOwner->GetLocalRole() != ROLE_SimulatedProxy)
	{
		// Keep acceleration for facing and CharacterMovement prediction. Only locomotion
		// velocity is removed; gravity and subsequent montage/root-motion sources still apply.
		Velocity.X = 0.f;
		Velocity.Y = 0.f;
		return;
	}
    const auto* Fighter = Cast<AReelPartyCharacter>(CharacterOwner);
    const bool bCity = Fighter && Fighter->IsInMainWorld() && IsMovingOnGround() &&
        !Fighter->GetAction() && !HasAnimRootMotion();
    const bool bStopping = bCity && Acceleration.IsNearlyZero() && !bHasRequestedVelocity;
    if (bStopping && Velocity.SizeSquared2D() > FMath::Square(Fighter->GetCharacterControl()->GetWalkSpeed()))
    {
        // Run-end clips plant the foot ahead of the capsule. Carry the capsule
        // forward through the first braking step, including simultaneous key-up.
        // Use only predicted velocity, never a montage clock or a local input timer.
        TGuardValue<float> BrakeScale(BrakingFrictionFactor, .1f);
        Super::CalcVelocity(DeltaTime, Friction, bFluid, FMath::Min(BrakingDeceleration,1300.f));
    }
    else
    {
        Super::CalcVelocity(DeltaTime, Friction, bFluid, BrakingDeceleration);
    }
    if (bCity && !bStopping)
    {
        const FVector Planar = FVector(Velocity.X, Velocity.Y, 0.f).GetClampedToMaxSize(GetMaxSpeed());
        Velocity.X = Planar.X;
        Velocity.Y = Planar.Y;
    }
}

void UReelCharacterMovementComponent::PerformMovement(float DeltaSeconds)
{
	if (auto* Fighter=Cast<AReelPartyCharacter>(CharacterOwner)) Fighter->GetCharacterControl()->AdvanceGroundMovement(DeltaSeconds);
	const bool bPreviousRotation = bAllowPhysicsRotationDuringAnimRootMotion;
	bAllowPhysicsRotationDuringAnimRootMotion = bPreviousRotation || IsAttackDirectionOnly();
	Super::PerformMovement(DeltaSeconds);
	bAllowPhysicsRotationDuringAnimRootMotion = bPreviousRotation;
    if (auto* Fighter=Cast<AReelPartyCharacter>(CharacterOwner); IsValid(Fighter) && Fighter->GetController())
        Fighter->GetCharacterControl()->UpdateLocomotion(DeltaSeconds,Fighter->IsSprintRecoveryActive());
}
