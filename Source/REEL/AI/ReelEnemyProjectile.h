#pragma once

#include "GameFramework/Actor.h"
#include "GameplayEffectTypes.h"
#include "ReelEnemyProjectile.generated.h"

class USphereComponent;
class UProjectileMovementComponent;
class UAbilitySystemComponent;

UCLASS()
class REEL_API AReelEnemyProjectile : public AActor
{
    GENERATED_BODY()
public:
    AReelEnemyProjectile();
    void InitializeDamage(UAbilitySystemComponent* Source, const FGameplayEffectSpecHandle& Spec);
protected:
    virtual void BeginPlay() override;
private:
    UFUNCTION() void Overlap(UPrimitiveComponent* Component, AActor* Other, UPrimitiveComponent* OtherComponent,
        int32 BodyIndex, bool bFromSweep, const FHitResult& Hit);
    UFUNCTION() void Blocked(UPrimitiveComponent* Component, AActor* Other, UPrimitiveComponent* OtherComponent,
        FVector Impulse, const FHitResult& Hit);
    UPROPERTY() TObjectPtr<USphereComponent> Collision;
    UPROPERTY() TObjectPtr<UProjectileMovementComponent> Movement;
    TWeakObjectPtr<UAbilitySystemComponent> SourceASC;
    FGameplayEffectSpecHandle DamageSpec;
    bool bResolved = false;
};
