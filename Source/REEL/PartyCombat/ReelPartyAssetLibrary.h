#pragma once
#include "Kismet/BlueprintFunctionLibrary.h"
#include "ReelPartyAssetLibrary.generated.h"
class UReelSourceCueTimeline;
class UReelSourceEffectData;
class UStaticMesh;
class UAnimSequence;
class UAnimMontage;
class UAnimBlueprint;
class UTexture2D;
class UBlueprint;
class UNiagaraSystem;
class USoundBase;
class UCurveFloat;
class USkeletalMesh;
class UReelGroundLocomotionData;

/** Bounded editor authoring, exposed through the project's MCP toolset. */
UCLASS()
class REEL_API UReelPartyAssetLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static UAnimBlueprint* BuildGroundStateMachine(const FString& PackagePath, UReelGroundLocomotionData* Data);
    UFUNCTION(BlueprintPure, Category="REEL|Editor") static FString InspectGroundStateMachine(UAnimBlueprint* Blueprint, UReelGroundLocomotionData* Data);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static UAnimBlueprint* BuildSourceGroundLocomotion(
        const FString& PackagePath, UReelGroundLocomotionData* Data);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static UCurveFloat* BuildSourceGroundCurve(
        const FString& PackagePath, const TArray<FVector4>& Keys);
    UFUNCTION(BlueprintPure, Category="REEL|Editor") static FString InspectSourceGroundLocomotion(
        UAnimBlueprint* Blueprint, UReelGroundLocomotionData* Data);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static FString RunSourceGroundDataChecks();
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static FString RunDevelopmentLoginChecks();
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static UAnimBlueprint* BuildGroundLocomotionV3(
        const FString& PackagePath, const TMap<FName,UAnimSequence*>& Clips);
    /** Attach a freshly decoded source point using the imported mesh's actual reference basis. */
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static bool ConfigureSourceSocket(USkeletalMesh* Mesh,
        FName SocketName,FName BoneName,FTransform ComponentTransform);
    /** Rebase each source clip to its initial motion frame, then transfer travel to the UE root. */
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static UAnimSequence* BuildSourceRootMotion(UAnimSequence* Source,
        const FString& PackagePath, const TArray<FVector>& Positions, const TArray<FQuat>& Rotations, bool bCombat);
    /** Only synchronous data/geometry checks; never creates or plays a world. */
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static FString RunSourceDataChecks();
    /** Author an editable Idle/Start/Move/Stop state machine beneath the full-body skill slot. */
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static UAnimBlueprint* BuildGroundLocomotion(const FString& PackagePath,
        UAnimSequence* Idle, UAnimSequence* Walk, UAnimSequence* Run, UAnimSequence* Sprint, UAnimSequence* Start, UAnimSequence* Stop);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static bool CompilePresentationSystem(UNiagaraSystem* System);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static bool ConfigureSourceFootsteps(UAnimSequence* Sequence, const TArray<float>& Times);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static bool ConfigureAnbiSprintSounds(UAnimSequence* Sequence);
    UFUNCTION(BlueprintPure, Category="REEL|Editor") static TArray<float> GetSourceFootstepTimes(UAnimSequence* Sequence);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static bool ConfigureCityWalk(UAnimBlueprint* Blueprint, UAnimSequence* Walk);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static bool BuildBoxVolume(class AVolume* Volume, FVector Size);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static USkeletalMesh* BuildRetargetMesh(USkeletalMesh* Source, const FString& PackagePath, UAnimSequence* ReferenceAnimation = nullptr);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static bool TrimEnemyAnimationTail(UAnimSequence* Animation, float SourceEndSeconds);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static bool RegisterHUDWidget(UBlueprint* Blueprint, FName WidgetName);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static bool DeleteHUDWidgets(UBlueprint* Blueprint, const TArray<FName>& WidgetNames);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static bool SetActionPresentation(UAnimMontage* Montage, const TArray<UNiagaraSystem*>& Effects, const TArray<USoundBase*>& Sounds, float StartFraction);
    UFUNCTION(BlueprintPure, Category="REEL|Editor") static FString InspectActionPresentation(UAnimMontage* Montage);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static bool ConfigureReactionMontage(UAnimMontage* Montage, bool bLoop, bool bHoldFinalPose);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static bool SetSourcePresentation(UAnimMontage* Montage, UReelSourceCueTimeline* Timeline);
    UFUNCTION(BlueprintPure, Category="REEL|Editor") static bool ValidateSourcePresentation(UAnimMontage* Montage, UReelSourceCueTimeline* Timeline);
    /** Returns repaired frame count, or -1 for non-finite/degenerate source data. */
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static int32 NormalizeSourceEffectFrames(UReelSourceEffectData* Effect);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static UStaticMesh* BuildEffectMesh(const FString& PackagePath, const FString& GeometryJson);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static UAnimBlueprint* BuildLocomotion(const FString& PackagePath, UAnimSequence* Idle, UAnimSequence* Run, UAnimSequence* Jump, UAnimSequence* Fall);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static UAnimMontage* BuildMontage(const FString& PackagePath, UAnimSequence* Animation);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static UBlueprint* BuildHUD(const FString& PackagePath, UTexture2D* AttackIcon, UTexture2D* DodgeIcon, UTexture2D* SpecialIcon, UTexture2D* UltimateIcon, const TMap<FName, UTexture2D*>& Skins);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static FString InspectPartyWorld();
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static bool PreviewInput(FName ActionName);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static FString PrepareRWBYAI();
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static bool UpgradeLocomotion(UAnimBlueprint* Blueprint);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static bool ConfigureSprint(UAnimBlueprint* Blueprint, UAnimSequence* Sprint);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static bool ConfigureJumpReentry(UAnimBlueprint* Blueprint, bool bApply);
    UFUNCTION(BlueprintPure, Category="REEL|Editor") static FString InspectLocomotion(UAnimBlueprint* Blueprint);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static bool ConfigureLanding(UAnimBlueprint* Blueprint, UAnimSequence* Landing);
    UFUNCTION(BlueprintCallable, Category="REEL|Editor") static UCurveFloat* BuildAttackTravel(const FString& PackagePath, const TArray<FVector2D>& Keys);
};
