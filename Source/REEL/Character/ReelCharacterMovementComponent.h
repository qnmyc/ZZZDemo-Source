// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "GameFramework/CharacterMovementComponent.h"
#include "NativeGameplayTags.h"

#include "ReelCharacterMovementComponent.generated.h"

#define UE_API REEL_API

class UObject;
struct FFrame;

REEL_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(TAG_Reel_MovementStopped);

/**
 * FReelCharacterGroundInfo
 *
 *	Information about the ground under the character.  It only gets updated as needed.
 */
USTRUCT(BlueprintType)
struct FReelCharacterGroundInfo
{
	GENERATED_BODY()

	FReelCharacterGroundInfo()
		: LastUpdateFrame(0)
		, GroundDistance(0.0f)
	{}

	uint64 LastUpdateFrame;

	UPROPERTY(BlueprintReadOnly)
	FHitResult GroundHitResult;

	UPROPERTY(BlueprintReadOnly)
	float GroundDistance;
};


/**
 * UReelCharacterMovementComponent
 *
 *	The base character movement component class used by this project.
 */
UCLASS(MinimalAPI, Config = Game)
class UReelCharacterMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:

	UE_API UReelCharacterMovementComponent(const FObjectInitializer& ObjectInitializer);

	UE_API virtual void SimulateMovement(float DeltaTime) override;
    virtual FVector CalcAnimRootMotionVelocity(const FVector& Delta, float Seconds, const FVector& Current) const override;

	UE_API virtual bool CanAttemptJump() const override;

	/** RWBY's gravity is a velocity approaching -65 m/s. Enabled only by the adapted roster. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="REEL|Source Movement")
	bool bUseSourceGravity = false;
	UE_API virtual FVector NewFallVelocity(const FVector& InitialVelocity, const FVector& Gravity, float DeltaTime) const override;

	// Returns the current ground info.  Calling this will update the ground info if it's out of date.
	UFUNCTION(BlueprintCallable, Category = "Reel|CharacterMovement")
	UE_API const FReelCharacterGroundInfo& GetGroundInfo();

	UE_API void SetReplicatedAcceleration(const FVector& InAcceleration);

	//~UMovementComponent interface
	UE_API virtual FRotator GetDeltaRotation(float DeltaTime) const override;
	UE_API virtual FRotator ComputeOrientToMovementRotation(const FRotator& CurrentRotation, float DeltaTime, FRotator& DeltaRotation) const override;
	UE_API virtual float GetMaxSpeed() const override;
	UE_API virtual FNetworkPredictionData_Client* GetPredictionData_Client() const override;
	UE_API virtual void UpdateFromCompressedFlags(uint8 Flags) override;
	bool bSavedSprint = false;
    bool bSavedCityWalk = false;
    UE_API bool IsWalkingMove() const;
    UE_API bool IsSprintMove() const;
    UE_API virtual void MoveAutonomous(float ClientTimeStamp, float DeltaTime, uint8 CompressedFlags, const FVector& NewAccel) override;
    UE_API virtual void OnClientCorrectionReceived(FNetworkPredictionData_Client_Character& ClientData, float TimeStamp,
        FVector NewLocation, FVector NewVelocity, FMovementBaseInterfaceData* Base, FName Bone, bool bHasBase,
        bool bRelative, uint8 ServerMode, FVector ServerGravity) override;
	UE_API virtual void CalcVelocity(float DeltaTime, float Friction, bool bFluid, float BrakingDeceleration) override;
	UE_API virtual void PerformMovement(float DeltaSeconds) override;
	//~End of UMovementComponent interface

private:
    bool bProcessingNetworkMove = false;
    double LastCorrectionLog = -1.;
protected:
	bool IsAttackDirectionOnly() const;

	UE_API virtual void InitializeComponent() override;

protected:

	// Cached ground info for the character.  Do not access this directly!  It's only updated when accessed via GetGroundInfo().
	FReelCharacterGroundInfo CachedGroundInfo;

	UPROPERTY(Transient)
	bool bHasReplicatedAcceleration = false;
};

#undef UE_API
