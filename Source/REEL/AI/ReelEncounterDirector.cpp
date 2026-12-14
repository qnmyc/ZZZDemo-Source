#include "AI/ReelEncounterDirector.h"
#include "Character/ReelEnemyCharacter.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "GameFramework/PlayerController.h"
#include "NavigationSystem.h"
#include "Net/UnrealNetwork.h"
#include "Components/SceneComponent.h"

AReelEncounterDirector::AReelEncounterDirector()
{
    bReplicates = true;
    bAlwaysRelevant = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
#if WITH_EDITOR
    SetIsSpatiallyLoaded(false);
#endif
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.TickInterval = .25f;
}
bool AReelEncounterDirector::StartEncounter(APlayerController* Player)
{
    if (!HasAuthority() || bActive || !Player || !Player->GetPawn() || EnemyClasses.IsEmpty()) return false;
    auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Player->GetPawn());
    auto* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
    if (!ASC || ASC->HasMatchingGameplayTag(ReelTags::State_Dead) || !Nav) return false;
    const FVector Origin = Player->GetPawn()->GetActorLocation();
    TArray<FVector> SpawnLocations;
    for (int32 Index = 0; Index < EnemyClasses.Num(); ++Index)
    {
        FNavLocation Point;
        bool bFound = false;
        for (int32 Attempt = 0; Attempt < 30; ++Attempt)
        {
            if (!Nav->GetRandomReachablePointInRadius(Origin, 700.f, Point)) continue;
            if (FVector::DistSquared2D(Point.Location, Origin) < FMath::Square(350.f)) continue;
            FHitResult Obstruction;
            FCollisionQueryParams Sight(SCENE_QUERY_STAT(ReelEncounterSight), false, Player->GetPawn());
            if (GetWorld()->LineTraceSingleByChannel(Obstruction, Point.Location + FVector(0,0,100), Origin, ECC_Visibility, Sight)) continue;
            bool bSeparated = true;
            for (const FVector& Location : SpawnLocations)
                bSeparated &= FVector::DistSquared2D(Location, Point.Location) > FMath::Square(120.f);
            if (bSeparated) { bFound = true; break; }
        }
        if (!bFound || !EnemyClasses[Index]) return false;
        SpawnLocations.Add(Point.Location + FVector(0,0,100));
    }
    Enemies.Reset();
    for (int32 Index = 0; Index < EnemyClasses.Num(); ++Index)
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn;
        const FRotator Facing = (Origin - SpawnLocations[Index]).Rotation();
        auto* Enemy = GetWorld()->SpawnActor<AReelEnemyCharacter>(EnemyClasses[Index], SpawnLocations[Index], FRotator(0,Facing.Yaw,0), Params);
        if (!Enemy)
        {
            for (auto& Spawned : Enemies) if (Spawned.IsValid()) Spawned->Destroy();
            Enemies.Reset();
            return false;
        }
        Enemies.Add(Enemy);
        Enemy->SetEncounterLevel(1+Wave/3);
    }
    ++Wave;
    AliveCount = Enemies.Num();
    bActive = true;
    OnRep_Encounter();
    ForceNetUpdate();
    return true;
}
void AReelEncounterDirector::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!HasAuthority() || !bActive) return;
    const int32 PreviousAliveCount = AliveCount;
    AliveCount = 0;
    for (const auto& Enemy : Enemies)
        if (Enemy.IsValid())
            if (const auto* ASC = Enemy->GetAbilitySystemComponent(); ASC && !ASC->HasMatchingGameplayTag(ReelTags::State_Dead)) ++AliveCount;
    if (AliveCount == 0) bActive = false;
    if (AliveCount != PreviousAliveCount) OnRep_Encounter();
}
void AReelEncounterDirector::OnRep_Encounter() { OnEncounterChanged.Broadcast(); }
void AReelEncounterDirector::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass, AliveCount);
    DOREPLIFETIME(ThisClass, Wave);
    DOREPLIFETIME(ThisClass, bActive);
}
