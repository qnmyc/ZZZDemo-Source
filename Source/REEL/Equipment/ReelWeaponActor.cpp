#include "Equipment/ReelWeaponActor.h"
#include "Data/ReelWeaponDefinition.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"
#include "Net/UnrealNetwork.h"
#include "DrawDebugHelpers.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/Pawn.h"
AReelWeaponActor::AReelWeaponActor()
{
    bReplicates = true;
    Shaft = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Shaft")); SetRootComponent(Shaft);
    Head = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Head")); Head->SetupAttachment(Shaft);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    Shaft->SetStaticMesh(Cube.Object); Head->SetStaticMesh(Cube.Object);
    Shaft->SetCollisionEnabled(ECollisionEnabled::NoCollision); Head->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
void AReelWeaponActor::Initialize(UReelWeaponDefinition* InDefinition) { Definition = InDefinition; OnRep_Definition(); }
void AReelWeaponActor::OnRep_Definition()
{
    if (!Definition) return;
    if (Definition->bRanged && Definition->Mesh)
    {
        Shaft->SetStaticMesh(Definition->Mesh);
        Shaft->SetRelativeScale3D(FVector::OneVector);
        Head->SetVisibility(false);
        return;
    }
    const bool bSpear = Definition->Shape == EReelWeaponShape::Spear;
    Shaft->SetRelativeScale3D(FVector(.045f, .045f, bSpear ? 1.6f : .7f));
    // Head 使用绝对缩放，避免继承细长柄的比例。几何体是明确的斧/矛占位外观。
    Head->SetAbsolute(false, false, true);
    Head->SetRelativeLocation(FVector(0.f, 0.f, 45.f));
    Head->SetRelativeScale3D(bSpear ? FVector(.1f,.1f,.32f) : FVector(.34f,.08f,.23f));
}
FVector AReelWeaponActor::GetTraceStart() const { return GetActorLocation(); }
FVector AReelWeaponActor::GetMuzzleLocation() const
{
    if (Shaft->DoesSocketExist(TEXT("Muzzle"))) return Shaft->GetSocketLocation(TEXT("Muzzle"));
    return GetActorTransform().TransformPosition(Definition ? Definition->MuzzleOffset : FVector(70,0,8));
}
void AReelWeaponActor::ShowShot(const FVector& EndPoint)
{
    if (HasAuthority()) MulticastShot(EndPoint);
    if (GetNetMode() == NM_DedicatedServer) return;
    DrawDebugLine(GetWorld(), GetMuzzleLocation(), EndPoint, FColor(255,200,75), false, .06f, 0, 1.2f);
    DrawDebugPoint(GetWorld(), GetMuzzleLocation(), 14.f, FColor::Yellow, false, .05f);
    if (Definition && Definition->FireSound) UGameplayStatics::PlaySoundAtLocation(this, Definition->FireSound, GetMuzzleLocation());
}
void AReelWeaponActor::MulticastShot_Implementation(FVector_NetQuantize EndPoint)
{
    if (!HasAuthority() && (!Cast<APawn>(GetOwner()) || !Cast<APawn>(GetOwner())->IsLocallyControlled())) ShowShot(EndPoint);
}
FVector AReelWeaponActor::GetTraceEnd() const
{
    return GetActorLocation() + GetActorUpVector() * (Definition && Definition->Shape == EReelWeaponShape::Spear ? 80.f : 40.f);
}
void AReelWeaponActor::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps); DOREPLIFETIME(AReelWeaponActor, Definition);
}
