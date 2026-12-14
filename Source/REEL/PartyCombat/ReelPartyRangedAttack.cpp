#include "PartyCombat/ReelPartyRangedAttack.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "PartyCombat/ReelPartyProjectile.h"
#include "PartyCombat/ReelPartyHitResolver.h"
#include "PartyCombat/ReelDazeComponent.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "EngineUtils.h"
#include "Components/SkeletalMeshComponent.h"

void FReelPartyRangedAttack::Fire(AReelPartyCharacter* Pawn, AReelPartyMemberState* Member,
    const UReelCombatActionData* Action, int32 Phase, uint32 Instance, const FGameplayEffectSpecHandle& Damage, int32 ShotIndex,
    const TMap<FName,FTransform>* Anchors, AActor* SelectedTarget)
{
    if (!Pawn || !Pawn->HasAuthority() || !Member || !Action || !Action->Steps.IsValidIndex(Phase) || !Damage.IsValid()) return;
    const auto& Step = Action->Steps[Phase];
    const auto* Event=Step.HitEvents.IsValidIndex(ShotIndex) ? &Step.HitEvents[ShotIndex] : nullptr;
    const EReelHitDelivery Delivery=Event ? Event->Delivery : Step.HitDelivery;
    if (Delivery == EReelHitDelivery::Area || Delivery == EReelHitDelivery::MeleeSweep)
    {
        TArray<AActor*> Targets;
        const auto& Ranges=Step.HitEvents.IsValidIndex(ShotIndex) ? Step.HitEvents[ShotIndex].Ranges : Step.AttackRanges;
        FReelAttackRangeQuery::Gather(Pawn->GetWorld(), FReelAttackRangeQuery::FeetFrame(Pawn), Ranges, Step.GetShotTime(ShotIndex), SelectedTarget, Targets, Anchors, Pawn);
        for (AActor* Target : Targets)
            FReelPartyHitResolver::Apply(Member, Action, Phase, Instance, Target, Damage, nullptr, ShotIndex * 16);
        return;
    }
    const FName Muzzle=Event && !Event->MuzzleSocket.IsNone() ? Event->MuzzleSocket : Step.MuzzleSocket;
    const float Range=Event && Event->ProjectileRange>0.f ? Event->ProjectileRange : Step.ShotRange;
    const FVector Start = !Muzzle.IsNone() && Pawn->GetMesh()->DoesSocketExist(Muzzle)
        ? Pawn->GetMesh()->GetSocketLocation(Muzzle) : Pawn->GetActorLocation() + FVector(0.f, 0.f, 35.f);
    FVector Direction = Pawn->GetActorForwardVector();
    FCollisionQueryParams Query(SCENE_QUERY_STAT(PartyShot), false, Pawn);
    TArray<AActor*> Attached;
    Pawn->GetAttachedActors(Attached);
    Query.AddIgnoredActors(Attached);
    // Ignore every party pawn, including a teammate finishing an outgoing action.
    for (TActorIterator<AReelPartyCharacter> It(Pawn->GetWorld()); It; ++It) Query.AddIgnoredActor(*It);
    // The ability's source targeting window is the single aim owner. World
    // traces/projectiles still stop on obstacles; firing never picks another enemy.
    const FVector AimPoint = IsValid(SelectedTarget) && FReelAttackRangeQuery::IsEnemy(SelectedTarget) &&
        FVector::DistSquared(Start,SelectedTarget->GetActorLocation())<=FMath::Square(Range)
        ? SelectedTarget->GetActorLocation() : Start+Direction*Range;
    Direction = (AimPoint - Start).GetSafeNormal();
    if (Delivery == EReelHitDelivery::Hitscan)
    {
        FHitResult Hit;
        FCollisionObjectQueryParams Objects;
        Objects.AddObjectTypesToQuery(ECC_WorldStatic);
        Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
        Objects.AddObjectTypesToQuery(ECC_Pawn);
        if (Pawn->GetWorld()->LineTraceSingleByObjectType(Hit, Start, Start + Direction * Range, Objects, Query) &&
            FReelAttackRangeQuery::IsEnemy(Hit.GetActor()))
            FReelPartyHitResolver::Apply(Member, Action, Phase, Instance, Hit.GetActor(), Damage, &Hit, ShotIndex * 16);
        return;
    }
    for (int32 Index = 0; Index < Step.ProjectileCount; ++Index)
    {
        const FVector Offset = Pawn->GetActorRightVector() * (Index - (Step.ProjectileCount - 1) * .5f) * 18.f;
        const FTransform Transform((AimPoint - Start - Offset).Rotation(), Start + Offset);
        auto* Shot = Pawn->GetWorld()->SpawnActorDeferred<AReelPartyProjectile>(AReelPartyProjectile::StaticClass(),
            Transform, Pawn, Pawn, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if (Shot)
        {
            Shot->Initialize(Member, Damage, Action, Phase, Instance, ShotIndex * 16 + Index);
            Shot->FinishSpawning(Transform);
        }
    }
}
