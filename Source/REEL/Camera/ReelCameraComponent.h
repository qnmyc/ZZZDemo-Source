// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "Camera/CameraComponent.h"
#include "GameFramework/Actor.h"
#include "Camera/ReelCameraFramingProfile.h"

#include "Camera/ReelCombatComposition.h"
#include "Camera/ReelActionTurn.h"
#include "ReelCameraComponent.generated.h"

class UCanvas;
enum class EReelPartyAction : uint8;
class APlayerController;
class UReelCameraMode;
class UReelCameraModeStack;
class UObject;
struct FFrame;
struct FGameplayTag;
struct FMinimalViewInfo;
struct FReelCameraModeView;
template <class TClass> class TSubclassOf;

DECLARE_DELEGATE_RetVal(TSubclassOf<UReelCameraMode>, FReelCameraModeDelegate);


/**
 * UReelCameraComponent
 *
 *	The base camera component class used by this project.
 */
UCLASS()
class REEL_API UReelCameraComponent : public UCameraComponent
{
	GENERATED_BODY()

public:

	UReelCameraComponent(const FObjectInitializer& ObjectInitializer);

	// Returns the camera component if one exists on the specified actor.
	UFUNCTION(BlueprintPure, Category = "Reel|Camera")
	static UReelCameraComponent* FindCameraComponent(const AActor* Actor) { return (Actor ? Actor->FindComponentByClass<UReelCameraComponent>() : nullptr); }

	// Returns the target actor that the camera is looking at.
	virtual AActor* GetTargetActor() const { return GetOwner(); }

	// Delegate used to query for the best camera mode.
	FReelCameraModeDelegate DetermineCameraModeDelegate;

	// Add an offset to the field of view.  The offset is only for one frame, it gets cleared once it is applied.
	void AddFieldOfViewOffset(float FovOffset) { FieldOfViewOffset += FovOffset; }

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Reel|Camera")
	TObjectPtr<UReelCameraFramingProfile> FramingProfile;
	void RequestActionFraming(const UObject* Owner, uint32 Generation, EReelPartyAction Kind);
	void ReleaseActionFraming(const UObject* Owner, uint32 Generation);
	void ResetActionFraming() { FramingRuntime.Reset(); }
	void ApplyActionFraming(FReelCameraModeView& View) const;
	bool ApplySourceFollow(FVector& Pivot, const FRotator& Rotation, FVector& TargetOffset, float DeltaSeconds);
	void ResetFollowInterpolation() { FollowRuntime.Reset(); Composition.Reset(); ActionTurn.Reset(); }
	void ApplyCombatComposition(FVector& Pivot, FRotator& Rotation, float& FOV, float Delta);
	void ApplyCombatFeedback(FReelCameraModeView& View);
	void ApplyActionShot(FMinimalViewInfo& View);
	void ApplyGameplayClearance(FMinimalViewInfo& View, float DeltaTime);
	void NotifyViewTargetChanged();
	UFUNCTION(BlueprintPure, Category="Reel|Camera|Debug") float GetDesiredFollowDistance() const { return Composition.Distance; }
	bool IsCameraLockSuppressed() const;

	FVector GetPreClearanceLocation() const { return PreClearanceLocation; }
	FVector GetFinalViewLocation() const { return FinalViewLocation; }
	virtual void DrawDebug(UCanvas* Canvas) const;

	// Gets the tag associated with the top layer and the blend weight of it
	void GetBlendInfo(float& OutWeightOfTopLayer, FGameplayTag& OutTagOfTopLayer) const;
	virtual void GetCameraView(float DeltaTime, FMinimalViewInfo& DesiredView) override;

protected:

	void PrepareLocalView(float DeltaTime);
	void ApplySelectionLens(FReelCameraModeView& View);
	void FinalizePresentation(FMinimalViewInfo& View,float DeltaTime);
	virtual void OnRegister() override;

	virtual void UpdateCameraModes();
	float GetLensProjectionAspectRatio(const APlayerController* PC) const;

protected:

	// Stack used to blend the camera modes.
	UPROPERTY()
	TObjectPtr<UReelCameraModeStack> CameraModeStack;

	// Offset applied to the field of view.  The offset is only for one frame, it gets cleared once it is applied.
	float FieldOfViewOffset;
	FVector PreClearanceLocation=FVector::ZeroVector;
	FVector FinalViewLocation=FVector::ZeroVector;
	FReelCameraFramingRuntime FramingRuntime;
	FReelCameraFollowRuntime FollowRuntime;
	FReelCombatComposition Composition;
	FReelActionTurn ActionTurn;
	bool bCombatFollowApplied = false;
	float ClearanceYaw = 0.f;
    float SmoothedZoomOffset = 0.f;

};
