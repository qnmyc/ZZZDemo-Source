#include "PartyCombat/ReelWorldFlow.h"
#include "PartyCombat/ReelPartyPlayerState.h"
#include "PartyCombat/ReelPartyComponent.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelTrainingEnemy.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "NavigationSystem.h"
#include "Components/BoxComponent.h"
#include "Net/UnrealNetwork.h"
#include "PartyCombat/ReelPartyCombatGameMode.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Misc/PackageName.h"

namespace ReelWorldMaps
{
    const FString Main = TEXT("/Game/REEL/Maps/MainWorld");
    const FString Battle = TEXT("/Game/REEL/Maps/PartyCombatYard");
}
bool UReelWorldFlow::Travel(UWorld* World, const FString& Map)
{
    UE_LOG(LogTemp,Verbose,TEXT("World travel request: world=%s destination=%s busy=%d"),*GetNameSafe(World),*Map,bTravelling);
    if (!World || World->GetNetMode() == NM_Client || bTravelling) return false;
    bTravelling = true;
    if (World->GetNetMode()==NM_DedicatedServer)
    {
        PendingMap=Map;PrepareDeadline=FPlatformTime::Seconds()+90.;
        for (auto It=World->GetPlayerControllerIterator();It;++It)
            if (auto* PC=Cast<AReelPartyPlayerController>(It->Get())) {PC->PreparedMap.Reset();PC->ClientPrepareMap(Map);}
        MapLoad=UAssetManager::GetStreamableManager().RequestAsyncLoad(FSoftObjectPath(Map+TEXT(".")+FPackageName::GetShortName(Map)));
        const TWeakObjectPtr<UWorld> WeakWorld=World;
        World->GetTimerManager().SetTimer(PrepareTimer,FTimerDelegate::CreateWeakLambda(this,[this,WeakWorld]{CommitPreparedTravel(WeakWorld);}),.1f,true);
        return true;
    }
    // Lyra's server-led travel: all clients follow; no local OpenLevel on guests.
    if (!World->ServerTravel(Map)) { bTravelling = false; return false; }
    for (auto It = World->GetPlayerControllerIterator(); It; ++It)
        if (auto* PC = It->Get())
            if (auto* PS = PC->GetPlayerState<AReelPartyPlayerState>()) PS->GetParty()->ResetForWorldTravel();
    return true;
}
void UReelWorldFlow::EnterMainWorld(UWorld* World) { Travel(World,ReelWorldMaps::Main); }
void UReelWorldFlow::CommitPreparedTravel(TWeakObjectPtr<UWorld> WeakWorld)
{
    auto* World=WeakWorld.Get();if (!World) return;
    if (FPlatformTime::Seconds()>PrepareDeadline)
    {
        UE_LOG(LogTemp,Error,TEXT("Server map preparation timed out: %s"),*PendingMap);
        World->GetTimerManager().ClearTimer(PrepareTimer);bTravelling=false;MapLoad.Reset();PendingMap.Reset();return;
    }
    if (!MapLoad || !MapLoad->HasLoadCompleted() || !MapLoad->GetLoadedAsset()) return;
    for (auto It=World->GetPlayerControllerIterator();It;++It)
        if (auto* PC=Cast<AReelPartyPlayerController>(It->Get());PC && PC->PreparedMap!=PendingMap) return;
    World->GetTimerManager().ClearTimer(PrepareTimer);
    for (auto It=World->GetPlayerControllerIterator();It;++It)
        if (auto* PC=It->Get()) if (auto* PS=PC->GetPlayerState<AReelPartyPlayerState>()) PS->GetParty()->ResetForWorldTravel();
    UE_LOG(LogTemp,Display,TEXT("Server async map prepared on all peers: %s"),*PendingMap);
    if (!World->ServerTravel(PendingMap)) {bTravelling=false;MapLoad.Reset();PendingMap.Reset();}
}
bool UReelWorldFlow::EnterBattle(UWorld* World)
{
    if (!World || bTravelling || World->GetRealTimeSeconds()<EarliestEntryTime || !World->GetMapName().Contains(TEXT("MainWorld"))) return false;
    Returns.Reset();
    for (auto It = World->GetPlayerControllerIterator(); It; ++It)
        if (auto* PC = It->Get(); PC && PC->GetPawn() && PC->PlayerState)
        {
            FTransform Transform = PC->GetPawn()->GetActorTransform();
            // Return just outside the entry box so loading cannot retrigger it.
            // PlayerId is reassigned during reconnecting travel. The admitted
            // development identity remains stable when peers reconnect out of order.
            Returns.Add(PC->PlayerState->GetPlayerName(), Transform);
        }
    return Travel(World, ReelWorldMaps::Battle);
}
void UReelWorldFlow::ReturnToWorld(UWorld* World) { Travel(World, ReelWorldMaps::Main); }
void UReelWorldFlow::Arrived()
{
    bTravelling=false;
    MapLoad.Reset();PendingMap.Reset();
    EarliestEntryTime=Returns.IsEmpty() ? 0. : (GetWorld() ? GetWorld()->GetRealTimeSeconds()+3. : 3.);
}
bool UReelWorldFlow::FindReturn(const FString& Identity, FTransform& Out) const
{
    if (const auto* Found = Returns.Find(Identity)) { Out = *Found; return true; }
    return false;
}
bool AReelBattleEntrance::IsInsideInteractionBox(const FVector& Point, const FTransform& Transform, const FVector& Extent)
{
    if (Point.ContainsNaN() || Extent.ContainsNaN() || Extent.GetMin() <= 0.f) return false;
    const FVector Local = Transform.InverseTransformPosition(Point).GetAbs();
    return Local.X <= Extent.X && Local.Y <= Extent.Y && Local.Z <= Extent.Z;
}
bool AReelBattleEntrance::CanInteract(const APawn* Pawn) const
{
    const auto* PartyPawn = Cast<AReelPartyCharacter>(Pawn);
    const auto* Box = Cast<UBoxComponent>(GetCollisionComponent());
    return PartyPawn && PartyPawn->GetWorld() == GetWorld() && PartyPawn->IsInMainWorld() &&
        PartyPawn->IsPlayerControlled() && Box &&
        IsInsideInteractionBox(Pawn->GetActorLocation(), Box->GetComponentTransform(), Box->GetUnscaledBoxExtent());
}
FVector AReelBattleEntrance::GetInteractionPoint() const
{
    return GetActorTransform().TransformPosition(PromptOffset);
}
AReelWaveEncounter::AReelWaveEncounter()
{
    bReplicates=true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("WaveOrigin"));
}
bool FReelEncounterWave::IsValid() const
{
    if (Enemies.IsEmpty() || Enemies.Num()!=Counts.Num()) return false;
    for (int32 Index=0;Index<Counts.Num();++Index)
        if (!Enemies[Index] || Counts[Index]<=0 || Counts[Index]>100) return false;
    return true;
}
void AReelWaveEncounter::BeginPlay()
{
    Super::BeginPlay();
    if (HasAuthority() && GetNetMode()!=NM_Client) SpawnWave();
}
void AReelWaveEncounter::SpawnWave()
{
    if (!HasAuthority() || GetNetMode()==NM_Client || IsActorBeingDestroyed()) return;
    if (!Waves.IsValidIndex(WaveIndex))
    {
        bComplete = true;
        ForceNetUpdate();
        return;
    }
    bSpawning = true;
    const auto& Wave = Waves[WaveIndex];
    if (!Wave.IsValid()) { bSpawning=false; UE_LOG(LogTemp,Error,TEXT("Invalid wave configuration")); return; }
    int32 Slot = 0;
    int32 Total=0;float Spacing=350.f;
    for(int32 Type=0;Type<Wave.Enemies.Num();++Type)
    {
        Total+=Wave.Counts[Type];
        if(Wave.Enemies[Type])Spacing=FMath::Max(Spacing,Wave.Enemies[Type]->CapsuleRadius*2.f+100.f);
    }
    const int32 Columns=FMath::CeilToInt(FMath::Sqrt(float(Total)));
    const int32 Rows=FMath::DivideAndRoundUp(Total,Columns);
    auto* Nav = UNavigationSystemV1::GetCurrent(GetWorld());
    for (int32 Type = 0; Type < Wave.Enemies.Num(); ++Type)
    {
        auto* Definition = Wave.Enemies[Type].Get();
        if (!Definition || !Wave.Counts.IsValidIndex(Type)) continue;
        for (int32 Index = 0; Index < Wave.Counts[Type]; ++Index,++Slot)
        {
            // Keep small and large waves centred on the authored encounter, with room for boss capsules.
            FVector Position = GetActorLocation() + FVector((Slot%Columns-(Columns-1)*.5f)*Spacing,(Slot/Columns-(Rows-1)*.5f)*Spacing,0);
            FNavLocation Projected;
            if (Nav && Nav->ProjectPointToNavigation(Position,Projected,FVector(160,160,1500))) Position=Projected.Location;
            Position.Z += Definition->CapsuleHalfHeight + 10.f;
            const FTransform Transform(FRotator::ZeroRotator,Position);
            auto* Enemy=GetWorld()->SpawnActorDeferred<AReelTrainingEnemy>(Definition->EnemyClass ? Definition->EnemyClass.Get() : AReelTrainingEnemy::StaticClass(),Transform,this,nullptr,ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn);
            if (!Enemy) { UE_LOG(LogTemp,Error,TEXT("Wave spawn failed: %d/%d"),WaveIndex,Slot); continue; }
            Enemy->bDestroyImmediatelyOnDeath=true;
            Enemy->Configure(Definition,WaveIndex+1);
            Living.Add(Enemy);
            Enemy->OnTrainingDeath.AddWeakLambda(this,[this,Weak=TWeakObjectPtr<AReelTrainingEnemy>(Enemy)](){EnemyEnded(Weak.Get());});
            Enemy->FinishSpawning(Transform);
        }
    }
    bSpawning=false;
    if (Living.IsEmpty()) UE_LOG(LogTemp,Error,TEXT("Wave has no enemies; holding instead of awarding completion"));
}
void AReelWaveEncounter::EnemyEnded(AReelTrainingEnemy* Enemy)
{
    Living.RemoveAll([Enemy](const auto& Item){return !Item.IsValid() || Item.Get()==Enemy;});
    if (!bSpawning && Living.IsEmpty())
    {
        ++WaveIndex;
        if (!Waves.IsValidIndex(WaveIndex))
        {
            bComplete = true;
            ForceNetUpdate();
            return;
        }
        GetWorldTimerManager().SetTimer(NextWaveTimer,this,&ThisClass::SpawnWave,WaveDelay,false);
    }
}
void AReelWaveEncounter::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass, bComplete);
}
void AReelWaveEncounter::EndPlay(const EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(NextWaveTimer);
    for (auto& Weak : Living) if (auto* Enemy=Weak.Get()) {Enemy->OnTrainingDeath.RemoveAll(this);Enemy->Destroy();}
    Living.Reset();
    Super::EndPlay(Reason);
}
