#pragma once
#include "Engine/DataAsset.h"
#include "Animation/AnimNotifies/AnimNotify.h"
#include "GameFramework/Actor.h"
#include "ReelSourcePresentation.generated.h"

class UStaticMesh;
class UMaterialInterface;
class UStaticMeshComponent;
class UNiagaraSystem;
class UNiagaraComponent;
class USoundBase;

/** Source prefab hierarchy and Animator/script curves, sampled in effect-local space. */
USTRUCT(BlueprintType)
struct FReelSourceEffectPart
{
    GENERATED_BODY()
    static bool BlendFrames(FTransform First,FTransform Last,float Alpha,FTransform& Out)
    {
        if(First.ContainsNaN() || Last.ContainsNaN() || First.GetRotation().SizeSquared()<=UE_SMALL_NUMBER || Last.GetRotation().SizeSquared()<=UE_SMALL_NUMBER) return false;
        First.NormalizeRotation();Last.NormalizeRotation();
        Out.Blend(First,Last,Alpha);
        return true;
    }
    UPROPERTY(EditAnywhere) TObjectPtr<UStaticMesh> Mesh;
    UPROPERTY(EditAnywhere) TObjectPtr<UMaterialInterface> Material;
    UPROPERTY(EditAnywhere) TObjectPtr<UNiagaraSystem> Particle;
    UPROPERTY(EditAnywhere) TArray<FTransform> Frames;
    UPROPERTY(EditAnywhere) TArray<FLinearColor> Colors;
    UPROPERTY(EditAnywhere) float EmissionSeconds = .1f;
    /** Source billboard renderers face the local player's camera; mesh trails do not. */
    UPROPERTY(EditAnywhere) bool bFaceCamera = false;
};

UCLASS(BlueprintType)
class REEL_API UReelSourceEffectData : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere) FString SourcePrefab;
    UPROPERTY(EditAnywhere) float Lifetime = 1.f;
    UPROPERTY(EditAnywhere) float SampleRate = 60.f;
    UPROPERTY(EditAnywhere) TArray<FReelSourceEffectPart> Parts;
};

USTRUCT(BlueprintType)
struct FReelSourceCue
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) float Time = 0.f;
    UPROPERTY(EditAnywhere) TObjectPtr<UReelSourceEffectData> Effect;
    UPROPERTY(EditAnywhere) TArray<TObjectPtr<USoundBase>> Sounds;
    UPROPERTY(EditAnywhere) FTransform Transform;
    UPROPERTY(EditAnywhere) FName Socket;
    // Some source calls use a bone's position with actor rotation and actor parenting.
    UPROPERTY(EditAnywhere) bool bSocketLocationOnly = false;
    UPROPERTY(EditAnywhere) bool bAttached = true;
    UPROPERTY(EditAnywhere) bool bWaitForLanding = false;
    UPROPERTY(EditAnywhere) float EmissionSecondsOverride = -1.f;
    UPROPERTY(Transient) TObjectPtr<class UAnimMontage> CancelWithMontage;
};

UCLASS(BlueprintType)
class REEL_API UReelSourceCueTimeline : public UDataAsset
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere) TArray<FReelSourceCue> Cues;
};

/** Local presentation spawned by the replicated montage, or by a replicated detached clone. */
UCLASS(NotBlueprintable, Transient)
class REEL_API AReelSourceEffect : public AActor
{
    GENERATED_BODY()
public:
    AReelSourceEffect();
    static void PlayCue(USkeletalMeshComponent* Mesh, const FTransform& BodyFrame, const FReelSourceCue& Cue);
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
private:
    void Initialize(UReelSourceEffectData* InData, float InEmissionSecondsOverride);
    UPROPERTY() TObjectPtr<UReelSourceEffectData> Data;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Meshes;
    UPROPERTY() TArray<TObjectPtr<UNiagaraComponent>> Particles;
    TArray<bool> StoppedEmission;
    float Age = 0.f;
    float EmissionSecondsOverride = -1.f;
    UPROPERTY() FReelSourceCue PendingCue;
    TWeakObjectPtr<USkeletalMeshComponent> PendingMesh;
    bool bWaitingForLanding = false;
    float LandedSeconds = 0.f;
};

UCLASS(meta=(DisplayName="REEL Source Presentation Cue"))
class REEL_API UReelSourcePresentationNotify : public UAnimNotify
{
    GENERATED_BODY()
public:
    UPROPERTY(EditAnywhere) FReelSourceCue Cue;
    virtual void Notify(USkeletalMeshComponent* Mesh, UAnimSequenceBase* Animation, const FAnimNotifyEventReference& EventReference) override;
};
