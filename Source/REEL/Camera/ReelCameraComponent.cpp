// Copyright Epic Games, Inc. All Rights Reserved.

#include "ReelCameraComponent.h"

#include "Engine/Canvas.h"
#include "Control/ReelCharacterControl.h"
#include "Engine/Engine.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "ReelCameraMode.h"
#include "ReelCameraAssistInterface.h"
#include "Player/ReelGASPlayerController.h"
#include "Engine/LocalPlayer.h"
#include "Camera/ReelCombatCameraSettings.h"
#include "Camera/ReelCombatFeedbackComponent.h"
#include "Combat/ReelTargetingComponent.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "PartyCombat/ReelPartyActionAbility.h"
#include "PartyCombat/ReelTrainingEnemy.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Animation/AnimInstance.h"
#include "Animation/AnimationAsset.h"
#include "Animation/AnimMontage.h"
#include "EngineUtils.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(ReelCameraComponent)


UReelCameraComponent::UReelCameraComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	CameraModeStack = nullptr;
	FieldOfViewOffset = 0.0f;
}

void UReelCameraComponent::OnRegister()
{
	Super::OnRegister();

	if (!CameraModeStack)
	{
		CameraModeStack = NewObject<UReelCameraModeStack>(this);
		check(CameraModeStack);
	}
}

void UReelCameraComponent::GetCameraView(float DeltaTime, FMinimalViewInfo& DesiredView)
{
	check(CameraModeStack);
	PrepareLocalView(DeltaTime);

	UpdateCameraModes();

	FReelCameraModeView CameraModeView;
	CameraModeStack->EvaluateStack(DeltaTime, CameraModeView);

	// Keep player controller in sync with the latest view.
	if (APawn* TargetPawn = Cast<APawn>(GetTargetActor()))
	{
		if (APlayerController* PC = TargetPawn->GetController<APlayerController>())
		{
			PC->SetControlRotation(CameraModeView.ControlRotation);
		}
	}

	// Apply any offset that was added to the field of view.
	CameraModeView.FieldOfView += FieldOfViewOffset;
	FieldOfViewOffset = 0.0f;

	ApplySelectionLens(CameraModeView);

	// Keep camera component in sync with the latest view.
	SetWorldLocationAndRotation(CameraModeView.Location, CameraModeView.Rotation);
	FieldOfView = CameraModeView.FieldOfView;

	// Fill in desired view.
	DesiredView.Location = CameraModeView.Location;
	DesiredView.Rotation = CameraModeView.Rotation;
	DesiredView.FOV = CameraModeView.FieldOfView;
	DesiredView.OrthoWidth = OrthoWidth;
	DesiredView.OrthoNearClipPlane = OrthoNearClipPlane;
	DesiredView.OrthoFarClipPlane = OrthoFarClipPlane;
	DesiredView.AspectRatio = AspectRatio;
	DesiredView.bConstrainAspectRatio = bConstrainAspectRatio;
	DesiredView.bUseFieldOfViewForLOD = bUseFieldOfViewForLOD;
	DesiredView.ProjectionMode = ProjectionMode;

	// See if the CameraActor wants to override the PostProcess settings used.
	DesiredView.PostProcessBlendWeight = PostProcessBlendWeight;
	if (PostProcessBlendWeight > 0.0f)
	{
		DesiredView.PostProcessSettings = PostProcessSettings;
	}

    FinalizePresentation(DesiredView,DeltaTime);

	if (IsXRHeadTrackedCamera())
	{
		// In XR much of the camera behavior above is irrellevant, but the post process settings are not.
		Super::GetCameraView(DeltaTime, DesiredView);
	}
}

// Ordered pipeline: mode stack/control rotation -> local lens -> feedback/handoff
// -> gameplay clearance -> shot-specific clearance/isolation. Cinematics never write aim.
void UReelCameraComponent::PrepareLocalView(float DeltaTime)
{
	FramingRuntime.Update(FramingProfile, DeltaTime);
    if (const auto* Pawn = Cast<APawn>(GetTargetActor()))
        if (auto* PC = Cast<AReelGASPlayerController>(Pawn->GetController()))
        {
            PC->SetPortraitSubject(nullptr);
            const auto* Fighter=Cast<AReelPartyCharacter>(Pawn);
            const auto* Profile=Fighter ? Fighter->GetCharacterControl()->Profile.Get() : nullptr;
            SmoothedZoomOffset = FMath::FInterpTo(SmoothedZoomOffset, PC->GetCameraZoomOffset(), DeltaTime, Profile ? Profile->ZoomInterpolationSpeed : 12.f);
        }

}
void UReelCameraComponent::ApplySelectionLens(FReelCameraModeView& CameraModeView)
{
	if (const auto* Pawn = Cast<APawn>(GetTargetActor()))
	{
		if (auto* PC = Cast<AReelGASPlayerController>(Pawn->GetController()))
		{
			const auto* Assist = Cast<IReelCameraAssistInterface>(Pawn);
			// Player_QTE ignores world/owner time dilation. The controller retains
			// the exit blend when possession passes from the outgoing Pawn.
			CameraModeView.FieldOfView = PC->GetSelectionLensRuntime().Evaluate(FramingProfile,
				Assist && Assist->IsChainSelectionCameraActive(), GetWorld()->GetRealTimeSeconds(),
				CameraModeView.FieldOfView, GetLensProjectionAspectRatio(PC));
		}
	}

}
void UReelCameraComponent::FinalizePresentation(FMinimalViewInfo& DesiredView,float DeltaTime)
{
    if (const auto* Pawn = Cast<APawn>(GetTargetActor()))
        if (auto* Feedback = UReelCombatFeedbackComponent::Find(Pawn->GetController()))
        {
            auto* PC = Cast<AReelGASPlayerController>(Pawn->GetController());
            Feedback->ApplyPostProcess(DesiredView, PC ? PC->GetSelectionLensRuntime().GetWeight() : 0.f);
            Feedback->ApplyHandoff(DesiredView);
        }
	PreClearanceLocation=DesiredView.Location;
	ApplyGameplayClearance(DesiredView, DeltaTime);
    if (const auto* Pawn=Cast<AReelPartyCharacter>(GetTargetActor()))
    {
        const auto* Feedback=UReelCombatFeedbackComponent::Find(Pawn->GetController());
        // Only city locomotion retains the legacy rear cone after clearance.
        if (Pawn->IsInMainWorld() && (!Feedback || Feedback->GetParryWeight()<=.01f))
        {
            const FVector Body=Pawn->GetActorLocation()+Pawn->GetEntryCameraOffset();
            const FVector Offset=DesiredView.Location-Body;
            const float Facing=Pawn->GetActorRotation().Yaw;
            const float OrbitYaw=(-Offset).Rotation().Yaw;
            const float Yaw=Facing+FMath::Clamp(FMath::FindDeltaAngleDegrees(Facing,OrbitYaw),-30.f,30.f);
            const FVector Flat=FRotator(0,Yaw,0).Vector()*Offset.Size2D();
            FVector Location=Body-Flat+FVector(0,0,Offset.Z);
            FCollisionQueryParams Query(SCENE_QUERY_STAT(ReelRearViewConstraint),false,Pawn);
            TArray<const AActor*> Ignored;Pawn->GetIgnoredActorsForCameraPentration(Ignored);Query.AddIgnoredActors(Ignored);
            FHitResult Hit;
            if (GetWorld()->SweepSingleByChannel(Hit,Body,Location,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(14.f),Query))
                Location=Hit.bStartPenetrating ? Body : Hit.Location;
            DesiredView.Location=Location;
            DesiredView.Rotation.Yaw=Yaw;
        }
    }
	ApplyActionShot(DesiredView);
	FinalViewLocation=DesiredView.Location;
	SetWorldLocationAndRotation(DesiredView.Location, DesiredView.Rotation);

}
void UReelCameraComponent::RequestActionFraming(const UObject* Owner, uint32 Generation, EReelPartyAction Kind)
{
	if (FramingProfile)
	{
		FName State = FramingProfile->OtherActionState;
		if (Kind==EReelPartyAction::Basic || Kind==EReelPartyAction::DashAttack || Kind==EReelPartyAction::DodgeCounter)
			State=FramingProfile->BasicActionState;
		else if (Kind==EReelPartyAction::Dodge && !FramingProfile->DodgeState.IsNone())
			State=FramingProfile->DodgeState;
		else if (Kind==EReelPartyAction::Ranged && !FramingProfile->RangedState.IsNone())
			State=FramingProfile->RangedState;
		else if (Kind==EReelPartyAction::Chain && !FramingProfile->ChainState.IsNone())
			State=FramingProfile->ChainState;
		FramingRuntime.Request(FramingProfile, State, Owner, Generation);
	}
}

void UReelCameraComponent::ReleaseActionFraming(const UObject* Owner, uint32 Generation)
{
	FramingRuntime.Release(FramingProfile, Owner, Generation);
}

void UReelCameraComponent::ApplyActionFraming(FReelCameraModeView& View) const
{
	// Re-evaluate the underlying follow view every frame. Blend corrections, never
	// a frozen world-space shot; movement and manual camera input remain continuous.
	FramingRuntime.ApplyTo(View.Location, View.Rotation, View.FieldOfView);
}

bool UReelCameraComponent::ApplySourceFollow(FVector& Pivot, const FRotator& Rotation,
	FVector& TargetOffset, float DeltaSeconds)
{
	if (Composition.Distance > 0.f)
	{
		// The combat solver owns its arm even when no optional action profile exists.
		TargetOffset=FVector(-Composition.Distance,0.f,0.f);
		return true;
	}
	if (!FramingProfile || !FramingProfile->Follow.bEnabled || FramingProfile->Follow.DistanceCentimeters <= 0.f)
	{
		FollowRuntime.Reset();
		return false;
	}
	if (!bCombatFollowApplied)
		Pivot = FollowRuntime.Update(Pivot, Rotation, DeltaSeconds, FramingProfile->Follow);
	// The recovered middle orbit radius is the nominal UE arm length. Source
	// four-orbit interpolation and anchor bones remain unresolved; retain Lyra's
	// pivot and pitch controls, without claiming to reproduce that private solver.
	TargetOffset = FVector(-(Composition.Distance > 0.f ? Composition.Distance : FramingProfile->Follow.DistanceCentimeters), 0.f, 0.f);
	return true;
}

bool UReelCameraComponent::IsCameraLockSuppressed() const
{
	const auto* Assist = Cast<IReelCameraAssistInterface>(GetTargetActor());
	return FramingProfile && FramingProfile->bMuteLockDuringChainSelection && Assist &&
		Assist->ShouldSuppressCameraLock();
}

void UReelCameraComponent::NotifyViewTargetChanged()
{
	ResetFollowInterpolation();
	if (CameraModeStack) CameraModeStack->ResetInterpolation();
}

float UReelCameraComponent::GetLensProjectionAspectRatio(const APlayerController* PC) const
{
	// Match UE5.8 CameraStackTypes: MaintainY decodes the authored horizontal
	// FOV using the camera aspect. MaintainX uses the player's actual view rect.
	const auto* LocalPlayer = PC ? PC->GetLocalPlayer() : nullptr;
	const EAspectRatioAxisConstraint Axis = LocalPlayer ? LocalPlayer->AspectRatioAxisConstraint.GetValue() : AspectRatio_MaintainYFOV;
	if (bConstrainAspectRatio || Axis == AspectRatio_MaintainYFOV || !PC) return AspectRatio;
	int32 Width = 0;
	int32 Height = 0;
	PC->GetViewportSize(Width, Height);
	const float ViewWidth = Width * (LocalPlayer ? LocalPlayer->Size.X : 1.f);
	const float ViewHeight = Height * (LocalPlayer ? LocalPlayer->Size.Y : 1.f);
	if (ViewHeight <= 0.f || ViewWidth <= 0.f || (Axis == AspectRatio_MajorAxisFOV && ViewWidth <= ViewHeight)) return AspectRatio;
	return ViewWidth / ViewHeight;
}

void UReelCameraComponent::UpdateCameraModes()
{
	check(CameraModeStack);

	if (CameraModeStack->IsStackActivate())
	{
		if (DetermineCameraModeDelegate.IsBound())
		{
			if (const TSubclassOf<UReelCameraMode> CameraMode = DetermineCameraModeDelegate.Execute())
			{
				CameraModeStack->PushCameraMode(CameraMode);
			}
		}
	}
}

void UReelCameraComponent::DrawDebug(UCanvas* Canvas) const
{
	check(Canvas);

	FDisplayDebugManager& DisplayDebugManager = Canvas->DisplayDebugManager;

	DisplayDebugManager.SetFont(GEngine->GetSmallFont());
	DisplayDebugManager.SetDrawColor(FColor::Yellow);
	DisplayDebugManager.DrawString(FString::Printf(TEXT("ReelCameraComponent: %s"), *GetNameSafe(GetTargetActor())));

	DisplayDebugManager.SetDrawColor(FColor::White);
	DisplayDebugManager.DrawString(FString::Printf(TEXT("   Location: %s"), *GetComponentLocation().ToCompactString()));
	DisplayDebugManager.DrawString(FString::Printf(TEXT("   Rotation: %s"), *GetComponentRotation().ToCompactString()));
	DisplayDebugManager.DrawString(FString::Printf(TEXT("   FOV: %f"), FieldOfView));

	check(CameraModeStack);
	CameraModeStack->DrawDebug(Canvas);
}

void UReelCameraComponent::GetBlendInfo(float& OutWeightOfTopLayer, FGameplayTag& OutTagOfTopLayer) const
{
	check(CameraModeStack);
	CameraModeStack->GetBlendInfo(/*out*/ OutWeightOfTopLayer, /*out*/ OutTagOfTopLayer);
}



void UReelCameraComponent::ApplyCombatComposition(FVector& Pivot, FRotator& Rotation, float& FOV, float Delta)
{
    bCombatFollowApplied = false;
    const auto* Pawn = Cast<AReelPartyCharacter>(GetTargetActor());
    auto* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
    auto* Feedback = UReelCombatFeedbackComponent::Find(PC);
    if (!Pawn || !Feedback || !PC->IsLocalController()) return;
    const auto* S = Feedback->GetSettings();
    auto& Rig = Feedback->GetFollowRuntime();
    const float FacingYaw=Pawn->GetActorRotation().Yaw;
    if (Pawn->IsInMainWorld())
    {
        Rotation.Yaw=FacingYaw+FMath::Clamp(FMath::FindDeltaAngleDegrees(FacingYaw,Rotation.Yaw),-30.f,30.f);
        Composition.Distance = FMath::Clamp(S->CityDistance + SmoothedZoomOffset, 275.f, 550.f);
        Pivot.Z -= 30.f;
        Rig.Reset();
        ActionTurn.Reset();
        return;
    }
    bCombatFollowApplied = true;
    Feedback->UpdateChainFraming(Pawn->GetAction() && Pawn->GetAction()->GetKind()==EReelPartyAction::Chain,Delta);
    if (!Rig.bInitialized && !Feedback->IsManualLookRecent()) Rotation.Pitch = S->InitialCombatPitch;
    const float Aspect = GetLensProjectionAspectRatio(PC);
    FOV = FReelCameraSelectionLensRuntime::VerticalToHorizontal(S->CombatVerticalFOV, Aspect);
    const float TanV = FMath::Tan(FMath::DegreesToRadians(S->CombatVerticalFOV)*.5f);
    const FVector EntryOffset = Pawn->GetEntryCameraOffset();
    const FVector PlayerAnchor = Pawn->GetActorLocation()+EntryOffset;
    const float PlayerHalfHeight = Pawn->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const auto* Targeting = Pawn->FindComponentByClass<UReelTargetingComponent>();
    const auto* Action = Pawn->GetAction();
    const bool bDodge = Action && Action->GetKind()==EReelPartyAction::Dodge;
    const bool bCounter = Action && Action->GetKind()==EReelPartyAction::DodgeCounter;
    const bool bSelection = IsCameraLockSuppressed();
    const bool bFinisher = Action &&
        (Action->GetKind()==EReelPartyAction::Chain || Action->GetKind()==EReelPartyAction::Ultimate);
    const bool bExclusive = bSelection || bFinisher;
    Feedback->UpdatePresentation(Pawn,bCounter,bExclusive);
    const bool bMuted = Targeting && Targeting->IsCameraMuted();
    AActor* Locked = Targeting ? Targeting->GetTarget() : nullptr;
    AActor* Soft = Targeting && Action && !bMuted && !bDodge && !bExclusive ? Targeting->GetCombatTarget() : nullptr;
    AActor* Target = Feedback->ResolveFollowTarget(Pawn,Locked,Soft,bDodge);
    const bool bExplicitLock = Target && Target==Locked;
    // Body-only composition is independent of UI offsets. Distance damping
    // filters posed bounds; animation changes never directly drive camera pitch.
    FVector TargetAnchor = Target ? Target->GetActorLocation() : PlayerAnchor;
    float TargetHalfHeight = PlayerHalfHeight;
    float TargetRadius = 40.f;
    if (const auto* Character = Cast<ACharacter>(Target))
    {
        TargetHalfHeight = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        TargetRadius = Character->GetCapsuleComponent()->GetScaledCapsuleRadius();
        TargetAnchor = Character->GetActorLocation();
        if (const auto* Mesh = Character->GetMesh(); Mesh && Mesh->GetSkeletalMeshAsset())
        {
            // Rendered body bounds follow the corrected RWBY animation. The imported
            // bind-pose bounds can be several times taller than the visible mesh.
            // Distance damping absorbs pose changes without feeding them into pitch.
            const FBoxSphereBounds BodyBounds=Mesh->Bounds;
            const float Floor=TargetAnchor.Z-TargetHalfHeight;
            const float VisibleHeight=BodyBounds.Origin.Z+BodyBounds.BoxExtent.Z-Floor;
            TargetHalfHeight=FMath::Clamp(VisibleHeight*.5f,50.f,TargetHalfHeight);
            TargetAnchor.Z=Floor+TargetHalfHeight;
            TargetRadius=FMath::Min(TargetRadius,TargetHalfHeight*.65f);
        }
    }
    const bool bSuppressed = bExclusive || Pawn->IsCameraEntering() || bMuted ||
        (Action && Action->IsWaitingForParryEntry());
    const auto* Move = Pawn->GetCharacterMovement();
    const bool bTravel = !Action && !bSuppressed && Move && Move->IsMovingOnGround() &&
        Move->GetCurrentAcceleration().SizeSquared2D()>1. && Pawn->GetVelocity().SizeSquared2D()>25.;
    const bool bManual = Feedback->IsManualLookRecent();
    // Chain and ultimate keep their exclusive framing, but the gameplay arm
    // must turn with the attack. Use montage motion, not target steering,
    // controller yaw or the posed head. This also tracks local slow motion.
    const auto* Step = bFinisher && !bSelection && !bManual && !bMuted && !Pawn->IsCameraEntering() &&
        !Action->IsWaitingForCameraEntry() && Action->ActionData->Steps.IsValidIndex(Action->PhaseIndex)
        ? &Action->ActionData->Steps[Action->PhaseIndex] : nullptr;
    const auto* Anim = Step && Step->Montage && Pawn->GetMesh() ? Pawn->GetMesh()->GetAnimInstance() : nullptr;
    const auto* Instance = Anim ? Anim->GetActiveInstanceForMontage(Step->Montage) : nullptr;
    const float Time = Instance ? Instance->GetPosition() : 0.f;
    if (Instance && Step->Montage->HasRootMotion() &&
        !Action->ActionData->CameraShots.ContainsByPredicate([Step,Time](const FReelActionCameraShot& Shot)
            { return Shot.Phase==Step->PhaseId && Time>=Shot.StartSeconds && Time<Shot.EndSeconds; }))
    {
        const FTransform Motion = Step->Montage->ExtractRootMotionFromTrackRange(0.f,Time,FAnimExtractContext());
        const float TurnYaw = ActionTurn.Advance(Instance->GetInstanceID(),Time,Motion.Rotator().Yaw,Delta,S->ReversalRate);
        Rotation.Yaw = FRotator::NormalizeAxis(Rotation.Yaw+TurnYaw);
    }
    else ActionTurn.Reset();
    const bool bDodgeHold = Rig.HoldDodge(bDodge,Delta,*S,bCounter);
    float ReturnYaw = 0.f;
    const bool bParry = Feedback->GetParryReturnYaw(ReturnYaw);
    const bool bHoldDirection = bSuppressed || bManual || bDodgeHold || bParry;
    const float BodyYaw = bTravel ? float(Pawn->GetVelocity().Rotation().Yaw) : FacingYaw;
    const bool bAcquire = bExplicitLock && Rig.ExplicitTarget.Get()!=Locked;
    if (!bHoldDirection || !Locked) Rig.ExplicitTarget=Locked;
    Rig.UpdateIntent(Pawn,bTravel,Action && !bExclusive,bManual,bAcquire && !bHoldDirection);
    const FVector Aim = TargetAnchor-PlayerAnchor;
    const float TargetWeight = Target && Aim.SizeSquared2D()>1. ?
        Rig.SubjectWeight(BodyYaw,float(Aim.Rotation().Yaw),bExplicitLock) : 0.f;
    TOptional<float> Orbit;
    float EdgeError = 0.f;
    float Allowance = 0.f;
    if (Target)
    {
        Orbit = Aim.SizeSquared2D()>1. ? float(Aim.Rotation().Yaw) : float(Rotation.Yaw);
        const float Arm = Rig.Distance>0.f ? Rig.Distance : S->NearDistance;
        // MaintainY can use a reference aspect for the lens. Respect narrower viewports.
        int32 Width=0, Height=0;
        PC->GetViewportSize(Width,Height);
        const ULocalPlayer* LocalPlayer=PC->GetLocalPlayer();
        const float ViewW=Width*(LocalPlayer ? LocalPlayer->Size.X : 1.f);
        const float ViewH=Height*(LocalPlayer ? LocalPlayer->Size.Y : 1.f);
        const float TanH=TanV*(ViewW>0.f && ViewH>0.f ? FMath::Min(Aspect,ViewW/ViewH) : Aspect);
        Allowance = FReelCombatFollow::TargetAllowance(Aim.Size2D(),Arm,TanH,S->TargetScreenMargin);
        FVector Local = Rotation.UnrotateVector(Aim-Rig.TargetPan-Rig.Lead)+FVector(Arm,0,0);
        Local.Y=FMath::Abs(Local.Y)+TargetRadius;
        EdgeError = FReelCombatFollow::ScreenError(Local,TanH,S->TargetScreenMargin);
        // A nearby enemy between the camera and the player can project at screen
        // centre but completely hide the player. Slide toward a side view in that case.
        const FVector Relative = Rotation.UnrotateVector(Aim);
        if (Relative.X < -40. && !bDodge)
        {
            const float Separation = FMath::Abs(Relative.Y);
            const float Clearance = TargetRadius+40.f;
            EdgeError = FMath::Max(EdgeError, 7.f * (1.f-FMath::SmoothStep(0.f,Clearance,Separation)));
        }
    }
    const float Turn = Action ? S->AttackTurnWeight : 1.f;
    Rig.ActionWeight = FMath::Lerp(Rig.ActionWeight,Turn,FReelCombatFollow::Alpha(Delta,.08f));
    Rotation.Yaw=Rig.UpdateOrbit(Rotation.Yaw,BodyYaw,Orbit,EdgeError,bTravel,bHoldDirection,Delta,*S,Allowance,bAcquire,bExplicitLock,bCounter);
    if (bParry && !bManual && !bExclusive)
    {
        // The exit follows the same contact line as the shot. Do not queue
        // an independent turn behind the presented view or follow pose yaw.
        Rotation.Yaw=FRotator::NormalizeAxis(Rotation.Yaw +
            FMath::FindDeltaAngleDegrees(float(Rotation.Yaw),ReturnYaw)*FReelCombatFollow::Alpha(Delta,.11f));
    }
    // Ease the underlying view out on the selected contact side. Do not add
    // lateral orbit during free travel, a dodge, or a scripted camera.
    const bool bPair = Target && !bManual && !bDodgeHold && (!bSuppressed || bParry) &&
        !bExclusive && (!bTravel || bExplicitLock);
    Rig.UpdatePairOffset(Rotation.Yaw,Orbit.IsSet() ? Orbit.GetValue() : float(Rotation.Yaw),
        Aim.Size2D(),S->ClosePairAngle,Delta,bPair,bParry);
    if (bExplicitLock && !bHoldDirection && !Feedback->IsManualPitchRecent())
    {
        const float Elevation=FMath::RadiansToDegrees(FMath::Atan2(Aim.Z,Aim.Size2D()+S->NearDistance));
        const float Pitch=FMath::Clamp(S->InitialCombatPitch+.55f*Elevation*TargetWeight,-25.f,12.f);
        Rotation.Pitch=FMath::Lerp(float(FRotator::NormalizeAxis(Rotation.Pitch)),Pitch,FReelCombatFollow::Alpha(Delta,.14f));
    }
    // Share horizontal screen space without lifting the player's framing when
    // the enemy is taller, or moving the pivot forward into a distant enemy.
    const FVector Right=FRotator(0,Rotation.Yaw,0).RotateVector(FVector::RightVector);
    const float Side = TargetWeight*FVector::DotProduct(Aim,Right)*(1.f-S->PlayerWeight);
    const float ScreenWidth = 2.f * FMath::Max(S->NearDistance,Rig.Distance) * TanV * Aspect;
    const float PanLimit = FMath::Min(S->MaximumTargetPan,ScreenWidth *
        FMath::Max(0.f,float(FMath::Min(.5-S->DeadZoneMin.X,S->DeadZoneMax.X-.5))));
    const FVector DesiredPan = Right*FMath::Clamp(Side,-PanLimit,PanLimit);
    if (!bSuppressed && !bManual && !bDodgeHold)
        Rig.TargetPan = FMath::Lerp(Rig.TargetPan,DesiredPan,FReelCombatFollow::Alpha(Delta,.16f));

    // Only locomotion supplies speed. Hold the previous arm during an authored lunge.
    const auto* Control = Pawn->GetCharacterControl();
    const float Run = FMath::Max(1.f,Control->GetRunSpeed(500.f));
    const float Sprint = Run * Control->GetSprintMultiplier();
    const FVector Velocity = bTravel ? Pawn->GetVelocity().GetClampedToMaxSize2D(Sprint) : FVector::ZeroVector;
    const float Speed = Velocity.Size2D();
    const FVector DesiredLead = (FVector(Velocity.X,Velocity.Y,0)*S->MovementLookAhead).GetClampedToMaxSize(S->MaximumLookAhead);
    Rig.Lead = FMath::Lerp(Rig.Lead,DesiredLead,FReelCombatFollow::Alpha(Delta,.14f));
    if (Rig.TravelDistance<=0.f) Rig.TravelDistance = S->NearDistance;
    if (!Action && !bSuppressed && Move && Move->IsMovingOnGround())
    {
        const float RunAlpha = FMath::SmoothStep(FMath::Min(Run*.8f,Control->GetWalkSpeed()),Run,Speed);
        const float SprintAlpha = Control->IsSprinting() ? FMath::SmoothStep(Run,FMath::Max(Run+1.f,Sprint),Speed) : 0.f;
        Rig.TravelDistance = FMath::Lerp(FMath::Lerp(S->NearDistance,S->RunDistance,RunAlpha),S->SprintDistance,SprintAlpha);
    }
    const float BaseDistance = FMath::Clamp(Rig.TravelDistance+SmoothedZoomOffset,300.f,650.f);
    if (Rig.Distance<=0.f) Rig.Distance=BaseDistance;
    FVector DesiredPivot = PlayerAnchor+Rig.TargetPan+Rig.Lead+
        Rotation.RotateVector(FVector(0,0,2.f*Rig.Distance*TanV*(S->BodyScreenY-.5f)));
    Rotation.Roll = 0.f;
    float FitDistance = BaseDistance;
    auto FitBody = [&](const FVector& Center,float HalfHeight,float Radius)
    {
        for (float Z : {-HalfHeight, HalfHeight})
            for (float Side : {-Radius,Radius})
            {
                const FVector Point = Rotation.UnrotateVector(Center+FVector(0,0,Z)-DesiredPivot)+FVector(0,Side,0);
                FitDistance = FMath::Max(FitDistance,FReelCombatFollow::FitPoint(Point,TanV,Aspect));
            }
    };
    FitBody(PlayerAnchor,PlayerHalfHeight,40.f);
    const float PlayerFit=FitDistance;
    if (Target && TargetWeight>0.f)
        FitBody(TargetAnchor,TargetHalfHeight*.8f,TargetRadius);
    const float FitLimit = TargetHalfHeight>PlayerHalfHeight*1.5f ? S->MaximumFitDistance : S->FarDistance;
    // Manual dolly remains effective with a selected enemy; automatic fit still protects body framing.
    FitDistance = FMath::Clamp(FitDistance,BaseDistance,FMath::Max(BaseDistance,FitLimit + SmoothedZoomOffset));
    FitDistance = FMath::Lerp(FMath::Min(PlayerFit,FitDistance),FitDistance,TargetWeight);
    if (!bSuppressed && !bDodgeHold)
        Rig.Distance = FMath::Lerp(Rig.Distance,FitDistance,FReelCombatFollow::Alpha(Delta,
            FitDistance>Rig.Distance ? S->DistanceHalfLife : S->DistanceReturnHalfLife));
    const FVector Damping = Pawn->GetCharacterMovement()->IsFalling() ? S->AirFollowDamping : S->FollowDamping;
    DesiredPivot = PlayerAnchor+Rig.TargetPan+Rig.Lead+
        Rotation.RotateVector(FVector(0,0,2.f*Rig.Distance*TanV*(S->BodyScreenY-.5f)));
    const float Slack = Action && !bSuppressed && !bManual ? FMath::Min(PanLimit,S->ActionLateralSlack) : 0.f;
    Rig.FollowPivot(DesiredPivot,PlayerAnchor,Rotation,Damping,Delta,1000.f,Slack);
    Pivot = Rig.Pivot;
    Composition.Distance = Rig.Distance;
}

void UReelCameraComponent::ApplyGameplayClearance(FMinimalViewInfo& View, float DeltaTime)
{
    const auto* Pawn=Cast<AReelPartyCharacter>(GetTargetActor());
    if (!Pawn) return;
    // Lyra has already swept the parry arm. Allow it to shorten at a wall
    // instead of selecting a longer candidate in front of the fighter.
    if (const auto* Feedback=UReelCombatFeedbackComponent::Find(Pawn->GetController());
        Feedback && Feedback->GetParryWeight()>.01f)
    {
        ClearanceYaw=0.f;
        return;
    }
    const FVector Body=Pawn->GetActorLocation()+Pawn->GetEntryCameraOffset()+FVector(0,0,25);
    const auto* Profile=Pawn->GetCharacterControl()->Profile.Get();
    const float Minimum=Pawn->IsInMainWorld() ? (Profile ? Profile->CityCameraMinimum : 220.f) : (Profile ? Profile->CombatCameraMinimum : 300.f);
    const float Distance=FVector::Dist(View.Location,Body);
    if (Distance>=Minimum && FMath::Abs(ClearanceYaw)<.1f) return;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ReelGameplayClearance),false,Pawn);
    TArray<const AActor*> Ignored;
    Pawn->GetIgnoredActorsForCameraPentration(Ignored); Query.AddIgnoredActors(Ignored);
    const auto Shape=FCollisionShape::MakeSphere(14.f);
    const float Radius=FMath::Max(Minimum+45.f,Distance);
    const FRotator Base(FMath::Clamp(View.Rotation.Pitch,-30.f,20.f),View.Rotation.Yaw,0);
    float BestYaw=0.f, BestScore=-FLT_MAX;
    FVector Best=View.Location;
    for (float Pitch : {static_cast<float>(Base.Pitch),-6.f,-15.f})
    for (float Yaw : {ClearanceYaw,0.f,30.f,-30.f,60.f,-60.f,90.f,-90.f,120.f,-120.f,150.f,-150.f,180.f})
    {
        FVector Candidate=Body-FRotator(Pitch,Base.Yaw+Yaw,0).Vector()*Radius;
        FHitResult Hit;
        if (GetWorld()->SweepSingleByChannel(Hit,Body,Candidate,FQuat::Identity,ECC_Camera,Shape,Query))
        {
            if (Hit.bStartPenetrating) continue;
            Candidate=Hit.Location+Hit.Normal*2.f;
        }
        const float Clear=FVector::Dist(Candidate,Body);
        if (Clear<Minimum) continue;
        // Avoid oscillation at corners. Prefer a nearby azimuth with a clear route.
        const float Score=FMath::Min(Clear,Radius)-FMath::Abs(Yaw)*.65f-FMath::Abs(Yaw-ClearanceYaw)*.25f-FMath::Abs(Pitch-Base.Pitch)*.5f;
        if (Score>BestScore) { Best=Candidate; BestYaw=Yaw; BestScore=Score; }
    }
    if (BestScore==-FLT_MAX) { ClearanceYaw=0.f; return; } // collision wins in a genuinely narrow space
    FVector Candidate=FMath::VInterpTo(View.Location,Best,DeltaTime,12.f);
    FHitResult Hit;
    if (FVector::Dist(Candidate,Body)<Minimum ||
        GetWorld()->SweepSingleByChannel(Hit,Body,Candidate,FQuat::Identity,ECC_Camera,Shape,Query))
        Candidate=Best; // a fresh Lyra wall hit must not restart a permanently too-short blend
    View.Location=Candidate;
    View.Rotation=(Body+FVector(0,0,35)-Candidate).Rotation();
    ClearanceYaw=BestYaw;
}

void UReelCameraComponent::ApplyActionShot(FMinimalViewInfo& View)
{
    const auto* Pawn=Cast<AReelPartyCharacter>(GetTargetActor());
    const auto* Action=Pawn ? Pawn->GetAction() : nullptr;
    if (!Action || !Action->ActionData || !Action->ActionData->Steps.IsValidIndex(Action->PhaseIndex)) return;
    const auto& Step=Action->ActionData->Steps[Action->PhaseIndex];
    auto* Mesh=Pawn->GetMesh(); auto* Anim=Mesh ? Mesh->GetAnimInstance() : nullptr;
    if (!Anim || !Step.Montage || !Anim->Montage_IsPlaying(Step.Montage)) return;
    const float Time=Anim->Montage_GetPosition(Step.Montage);
    for (const auto& Shot : Action->ActionData->CameraShots)
    {
        if (Shot.Phase!=Step.PhaseId || Time<Shot.StartSeconds || Time>=Shot.EndSeconds) continue;
        const float Age=Time-Shot.StartSeconds, Length=Shot.EndSeconds-Shot.StartSeconds;
        const float Weight=FMath::SmoothStep(0.f,1.f,FMath::Min(Age/FMath::Max(.001f,Shot.BlendIn),
            (Length-Age)/FMath::Max(.001f,Shot.BlendOut)));
        const FRotator Basis(0,Pawn->GetActorRotation().Yaw,0);
        const FVector Anchor=!Shot.AnchorBone.IsNone() && Mesh->DoesSocketExist(Shot.AnchorBone) ?
            Mesh->GetSocketLocation(Shot.AnchorBone) : Pawn->GetActorLocation();
        const FVector Aim=Anchor+Basis.RotateVector(Shot.LookOffset);
        FVector Location=Anchor+Basis.RotateVector(FMath::Lerp(Shot.CameraOffset,Shot.EndCameraOffset,
            FMath::SmoothStep(0.f,1.f,Age/FMath::Max(.001f,Length))));
        FCollisionQueryParams Query(SCENE_QUERY_STAT(ReelActionShot),false,Pawn);
        TArray<const AActor*> Ignored; Pawn->GetIgnoredActorsForCameraPentration(Ignored); Query.AddIgnoredActors(Ignored);
        FHitResult Hit;
        if (!Shot.bIsolateSubject && GetWorld()->SweepSingleByChannel(Hit,Aim,Location,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(12.f),Query))
        {
            if (Hit.bStartPenetrating || FVector::Dist(Hit.Location,Aim)<140.f) return;
            Location=Hit.Location+Hit.Normal*2.f;
        }
        // Blend around the subject, not along a chord through its capsule.
        // In particular the front portrait -> rear gameplay handoff must keep
        // the local-body visibility guard from hiding the character for a frame.
        const FVector From=View.Location-Aim, To=Location-Aim;
        const FQuat Orbit=FQuat::Slerp(From.Rotation().Quaternion(),To.Rotation().Quaternion(),Weight);
        FVector BlendedLocation=Aim+Orbit.GetForwardVector()*FMath::Max(Shot.bIsolateSubject ? 65.f : 140.f,FMath::Lerp(From.Size(),To.Size(),Weight));
        FHitResult BlendedHit;
        if (!Shot.bIsolateSubject && GetWorld()->SweepSingleByChannel(BlendedHit,Aim,BlendedLocation,FQuat::Identity,ECC_Camera,FCollisionShape::MakeSphere(12.f),Query))
        {
            if (BlendedHit.bStartPenetrating || FVector::Dist(BlendedHit.Location,Aim)<140.f) return;
            BlendedLocation=BlendedHit.Location+BlendedHit.Normal*2.f;
        }
        View.Location=BlendedLocation;
        View.Rotation=FReelActionTurn::BlendLook(View.Rotation,-From,Aim-BlendedLocation,Weight);
        View.FOV=FMath::Lerp(View.FOV,FReelCameraSelectionLensRuntime::VerticalToHorizontal(Shot.VerticalFOV,
            GetLensProjectionAspectRatio(Cast<APlayerController>(Pawn->GetController()))),Weight);
        if (Shot.bIsolateSubject && Shot.BackgroundMaterial && Weight > .95f)
        {
            if (auto* PC=Cast<AReelGASPlayerController>(Pawn->GetController()))
            {
                PC->SetPortraitSubject(const_cast<AReelPartyCharacter*>(Pawn));
                if (Action->GetKind()==EReelPartyAction::Ultimate)
                {
                    const auto* Feedback=UReelCombatFeedbackComponent::Find(PC);
                    const auto* Settings=Feedback ? Feedback->GetSettings() : GetDefault<UReelCombatCameraSettings>();
                    // Grade the isolated view only. Do not change world exposure or leave
                    // an adaptation history behind when returning to gameplay.
                    auto& PP=View.PostProcessSettings;
                    PP.bOverride_ColorGain=true;
                    PP.ColorGain=FVector4(1,1,1,Settings->PortraitGain);
                    PP.bOverride_ColorGamma=true;
                    PP.ColorGamma=FVector4(1,1,1,Settings->PortraitGamma);
                }
            }
            View.PostProcessBlendWeight=1.f;
            View.PostProcessSettings.AddBlendable(Shot.BackgroundMaterial,1.f);
        }
        // Cinematic view never writes ControlRotation; aim/input resume the underlying Lyra view.
        return;
    }
}
void UReelCameraComponent::ApplyCombatFeedback(FReelCameraModeView& View)
{
    const auto* Pawn = Cast<APawn>(GetTargetActor());
    const auto* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
    auto* Feedback = UReelCombatFeedbackComponent::Find(PC);
    if (!Feedback) return;
    const auto* PartyPC = Cast<AReelGASPlayerController>(PC);
    const float SelectionWeight = PartyPC ? PartyPC->GetSelectionLensRuntime().GetWeight() : 0.f;
    // A chain lens belongs to the stable follow anchor, never to the entering
    // Pawn behind the camera. Selection and entry use the widest requested arm.
    const auto& Rig=Feedback->GetFollowRuntime();
    const FVector Pivot=Rig.bInitialized ? Rig.Pivot : GetTargetActor()->GetActorLocation()+FVector(0,0,60);
    const float ChainWeight=Feedback->GetChainFramingWeight();
    const float Ratio=FMath::Max(FMath::Lerp(1.f,Feedback->GetSettings()->SelectionDistanceRatio,SelectionWeight),
        FMath::Lerp(1.f,Feedback->GetSettings()->ChainDistanceRatio,ChainWeight));
    View.Location=Pivot+(View.Location-Pivot)*Ratio;
    // View.ControlRotation is untouched. The normal Lyra sweep runs after this orbit.
    if (Rig.bInitialized && !FMath::IsNearlyZero(Rig.PairOffset) &&
        !IsCameraLockSuppressed() && ChainWeight<.01f && SelectionWeight<.01f)
    {
        View.Location=Pivot+(View.Location-Pivot).RotateAngleAxis(Rig.PairOffset,FVector::UpVector);
        View.Rotation.Yaw=FRotator::NormalizeAxis(View.Rotation.Yaw+Rig.PairOffset);
    }
    Feedback->ApplyView(View, GetLensProjectionAspectRatio(PC), IsCameraLockSuppressed() ||
        (ChainWeight>.01f && Feedback->GetParryWeight()<=0.f));
}

