#pragma once

#include "GameFramework/Actor.h"
#include "GameplayEffectTypes.h"
#include "ReelPartyProjectile.generated.h"

class USphereComponent;
class UProjectileMovementComponent;
class AReelPartyMemberState;
class UReelCombatActionData;

/** An authority-owned shot retains its member and damage snapshot after a pawn switches out. */
UCLASS()
class REEL_API AReelPartyProjectile : public AActor
{
    GENERATED_BODY()
public:
    AReelPartyProjectile();
    void Initialize(AReelPartyMemberState* Source, const FGameplayEffectSpecHandle& Spec,
        const UReelCombatActionData* Data, int32 Phase, uint32 Instance, int32 InHitOrdinal = 0);
protected:
    virtual void BeginPlay() override;
private:
    UFUNCTION() void Overlap(UPrimitiveComponent* Component, AActor* Other, UPrimitiveComponent* OtherComponent,
        int32 BodyIndex, bool bFromSweep, const FHitResult& Hit);
    UFUNCTION() void Blocked(UPrimitiveComponent* Component, AActor* Other, UPrimitiveComponent* OtherComponent,
        FVector Impulse, const FHitResult& Hit);
    UPROPERTY() TObjectPtr<USphereComponent> Collision;
    UPROPERTY() TObjectPtr<UProjectileMovementComponent> Movement;
    UPROPERTY() TObjectPtr<const UReelCombatActionData> ActionData;
    TWeakObjectPtr<AReelPartyMemberState> SourceMember;
    FGameplayEffectSpecHandle DamageSpec;
    int32 PhaseIndex = 0;
    int32 HitOrdinal = 0;
    uint32 ActionInstance = 0;
    bool bResolved = false;
};
