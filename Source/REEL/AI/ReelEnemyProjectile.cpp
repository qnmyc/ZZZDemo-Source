#include "AI/ReelEnemyProjectile.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "UObject/ConstructorHelpers.h"
#include "AI/ReelRWBYAIController.h"

AReelEnemyProjectile::AReelEnemyProjectile()
{
    bReplicates = true;
    SetReplicateMovement(true);
    InitialLifeSpan = 4.f;
    Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
    SetRootComponent(Collision);
    Collision->InitSphereRadius(12.f);
    Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Collision->SetCollisionObjectType(ECC_WorldDynamic);
    Collision->SetCollisionResponseToAllChannels(ECR_Ignore);
    Collision->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
    Collision->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
    Collision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
    Collision->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::Overlap);
    Collision->OnComponentHit.AddDynamic(this, &ThisClass::Blocked);
    auto* Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Visual"));
    Mesh->SetupAttachment(Collision);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    Mesh->SetStaticMesh(Sphere.Object);
    Mesh->SetRelativeScale3D(FVector(.24f));
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
    Movement->InitialSpeed = 900.f;
    Movement->MaxSpeed = 900.f;
    Movement->ProjectileGravityScale = 0.f;
    Movement->bRotationFollowsVelocity = true;
}
void AReelEnemyProjectile::BeginPlay()
{
    Super::BeginPlay();
    Collision->IgnoreActorWhenMoving(GetOwner(), true);
    if (!HasAuthority()) Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
void AReelEnemyProjectile::InitializeDamage(UAbilitySystemComponent* Source, const FGameplayEffectSpecHandle& Spec)
{
    SourceASC = Source;
    DamageSpec = Spec;
}
void AReelEnemyProjectile::Overlap(UPrimitiveComponent* Component, AActor* Other, UPrimitiveComponent* OtherComponent,
    int32 BodyIndex, bool bFromSweep, const FHitResult& Hit)
{
    const auto* Pawn = Cast<APawn>(Other);
    if (!HasAuthority() || bResolved || !Pawn ||
        (!Pawn->IsPlayerControlled() && !AReelRWBYAIController::IsLivingPartyTarget(Other)) ||
        !DamageSpec.IsValid() || !SourceASC.IsValid()) return;
    auto* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Other);
    if (!TargetASC) return;
    bResolved = true;
    FGameplayEffectSpec Spec(*DamageSpec.Data.Get());
    auto Context = Spec.GetContext().Duplicate();
    Context.AddHitResult(Hit, true);
    Spec.SetContext(Context);
    SourceASC->ApplyGameplayEffectSpecToTarget(Spec, TargetASC);
    Destroy();
}
void AReelEnemyProjectile::Blocked(UPrimitiveComponent* Component, AActor* Other, UPrimitiveComponent* OtherComponent,
    FVector Impulse, const FHitResult& Hit)
{
    if (HasAuthority()) Destroy();
}
