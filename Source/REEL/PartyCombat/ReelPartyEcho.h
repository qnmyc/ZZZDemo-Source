#pragma once
#include "GameFramework/Actor.h"
#include "GameplayEffectTypes.h"
#include "ReelPartyEcho.generated.h"
class USkeletalMesh;
class UAnimSequence;
class USkeletalMeshComponent;
class AReelPartyMemberState;
class UReelCombatActionData;
class UReelSourceCueTimeline;
USTRUCT()
struct FReelEchoPresentation
{
    GENERATED_BODY()
    UPROPERTY() TObjectPtr<USkeletalMesh> Mesh;
    UPROPERTY() TObjectPtr<UAnimSequence> Animation;
    UPROPERTY() float StartedAt = 0.f;
    UPROPERTY() TObjectPtr<UReelSourceCueTimeline> Cues;
    UPROPERTY() FTransform BodyFrame;
};
/** Presentation and trace origin; the member ability retains the authoritative damage spec. */
UCLASS()
class REEL_API AReelPartyEcho : public AActor
{
    GENERATED_BODY()
public:
    AReelPartyEcho();
    void Initialize(USkeletalMeshComponent* Source, UAnimSequence* Animation, UReelSourceCueTimeline* Cues = nullptr);
    void InitializeDamage(AReelPartyMemberState* Source, const FGameplayEffectSpecHandle& Spec,
        const UReelCombatActionData* Data, int32 Phase, uint32 Instance);
    virtual void Tick(float DeltaSeconds) override;
    USkeletalMeshComponent* GetMesh() const { return MeshComponent; }
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
private:
    UFUNCTION() void OnRep_Presentation();
    UPROPERTY(VisibleAnywhere) TObjectPtr<USkeletalMeshComponent> MeshComponent;
    UPROPERTY(ReplicatedUsing=OnRep_Presentation) FReelEchoPresentation Presentation;
    TWeakObjectPtr<AReelPartyMemberState> SourceMember;
    UPROPERTY() TObjectPtr<const UReelCombatActionData> ActionData;
    FGameplayEffectSpecHandle DamageSpec;
    int32 DamagePhase = 0;
    uint32 ActionInstance = 0;
    int32 NextHit = 0;
    int32 NextCue = 0;
    float PresentationAge = 0.f;
    FQuat DamageFacing = FQuat::Identity;
};
