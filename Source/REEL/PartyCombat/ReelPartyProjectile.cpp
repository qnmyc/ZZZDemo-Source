#include "PartyCombat/ReelPartyProjectile.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "PartyCombat/ReelPartyHitResolver.h"
#include "PartyCombat/ReelDazeComponent.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "UObject/ConstructorHelpers.h"

AReelPartyProjectile::AReelPartyProjectile()
{
    bReplicates = true;
    SetReplicateMovement(true);
    Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
    SetRootComponent(Collision);
    Collision->InitSphereRadius(8.f);
    Collision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Collision->SetCollisionObjectType(ECC_WorldDynamic);
    Collision->SetCollisionResponseToAllChannels(ECR_Ignore);
    Collision->SetCollisionResponseToChannel(ECC_WorldStatic, ECR_Block);
    Collision->SetCollisionResponseToChannel(ECC_WorldDynamic, ECR_Block);
    Collision->SetCollisionResponseToChannel(ECC_Pawn, ECR_Overlap);
    Collision->OnComponentBeginOverlap.AddDynamic(this, &ThisClass::Overlap);
    Collision->OnComponentHit.AddDynamic(this, &ThisClass::Blocked);
    auto* Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Bullet"));
    Visual->SetupAttachment(Collision);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    Visual->SetStaticMesh(Sphere.Object);
    Visual->SetRelativeScale3D(FVector(.24f, .065f, .065f));
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Movement = CreateDefaultSubobject<UProjectileMovementComponent>(TEXT("Movement"));
    Movement->ProjectileGravityScale = 0.f;
    Movement->bRotationFollowsVelocity = true;
    Movement->bForceSubStepping = true;
}

void AReelPartyProjectile::Initialize(AReelPartyMemberState* Source, const FGameplayEffectSpecHandle& Spec,
    const UReelCombatActionData* Data, int32 Phase, uint32 Instance, int32 InHitOrdinal)
{
    SourceMember = Source;
    DamageSpec = Spec;
    ActionData = Data;
    PhaseIndex = Phase;
    HitOrdinal = InHitOrdinal;
    ActionInstance = Instance;
    const auto& Step = Data->Steps[Phase];
    const auto* Event=Step.HitEvents.IsValidIndex(HitOrdinal/16) ? &Step.HitEvents[HitOrdinal/16] : nullptr;
    const float Speed=Event && Event->ProjectileSpeed>0.f ? Event->ProjectileSpeed : Step.ProjectileSpeed;
    const float Range=Event && Event->ProjectileRange>0.f ? Event->ProjectileRange : Step.ShotRange;
    Collision->SetSphereRadius(Event && Event->ProjectileRadius>0.f ? Event->ProjectileRadius : Step.ProjectileRadius);
    Collision->SetCollisionResponseToChannel(ECC_WorldStatic, Step.bProjectileBlocksWorld ? ECR_Block : ECR_Ignore);
    Collision->SetCollisionResponseToChannel(ECC_WorldDynamic, Step.bProjectileBlocksWorld ? ECR_Block : ECR_Ignore);
    Movement->InitialSpeed = Movement->MaxSpeed = Speed;
    Movement->Velocity = GetActorForwardVector() * Speed;
    InitialLifeSpan = Range / FMath::Max(1.f, Speed);
}

void AReelPartyProjectile::BeginPlay()
{
    Super::BeginPlay();
    Collision->IgnoreActorWhenMoving(GetOwner(), true);
    // Clients receive movement only; there is exactly one authority damage path.
    if (!HasAuthority())
    {
        Collision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Movement->Deactivate();
    }
}

void AReelPartyProjectile::Overlap(UPrimitiveComponent* Component, AActor* Other, UPrimitiveComponent* OtherComponent,
    int32 BodyIndex, bool bFromSweep, const FHitResult& Hit)
{
    if (!HasAuthority() || bResolved || !SourceMember.IsValid() || !DamageSpec.IsValid() ||
        !ActionData || !ActionData->Steps.IsValidIndex(PhaseIndex) || !Other || Other == GetOwner() ||
        Other->IsA<AReelPartyCharacter>()) return;
    auto* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Other);
    if (!TargetASC || TargetASC->HasMatchingGameplayTag(ReelTags::State_Dead)) return;
    bResolved = true;
    FReelPartyHitResolver::Apply(SourceMember.Get(), ActionData, PhaseIndex, ActionInstance, Other, DamageSpec, &Hit, HitOrdinal);
    Destroy();
}

void AReelPartyProjectile::Blocked(UPrimitiveComponent* Component, AActor* Other, UPrimitiveComponent* OtherComponent,
    FVector Impulse, const FHitResult& Hit)
{
    if (HasAuthority()) Destroy();
}
