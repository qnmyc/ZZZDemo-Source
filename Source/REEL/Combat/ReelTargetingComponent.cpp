#include "Combat/ReelTargetingComponent.h"
#include "Character/ReelEnemyCharacter.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "Equipment/ReelEquipmentComponent.h"
#include "Data/ReelWeaponDefinition.h"
#include "Camera/ReelCameraComponent.h"
#include "Camera/ReelCombatFeedbackComponent.h"
#include "Combat/ReelAttackRange.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyActionAbility.h"
#include "PartyCombat/ReelPartyTags.h"
UReelTargetingComponent::UReelTargetingComponent()
{
    SetIsReplicatedByDefault(true); PrimaryComponentTick.bCanEverTick = true;
}
bool UReelTargetingComponent::IsValidTarget(AActor* Candidate) const
{
    return IsValidCombatTarget(Candidate,ManualProfile ? ManualProfile->Radius : 2000.f);
}
bool UReelTargetingComponent::IsValidCombatTarget(AActor* Candidate,float Radius) const
{
    if (!IsValid(Candidate) || Candidate == GetOwner() || FVector::DistSquared(Candidate->GetActorLocation(), GetOwner()->GetActorLocation()) > FMath::Square(Radius)) return false;
    auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Candidate);
    if (!ASC || ASC->HasMatchingGameplayTag(ReelTags::State_Dead)) return false;
    if (!FReelAttackRangeQuery::IsEnemy(Candidate) && !Cast<AReelEnemyCharacter>(Candidate)) return false;
    FHitResult Hit; FCollisionQueryParams Query(SCENE_QUERY_STAT(ReelLockSight), false, GetOwner()); Query.AddIgnoredActor(Candidate);
    for(TActorIterator<AReelPartyCharacter> It(GetWorld());It;++It)Query.AddIgnoredActor(*It);
    return !GetWorld()->LineTraceSingleByChannel(Hit, GetOwner()->GetActorLocation(), Candidate->GetActorLocation(), ECC_Visibility, Query);
}
AActor* UReelTargetingComponent::SelectCombatTarget(const UReelTargetingProfile* Profile,AActor* Previous,bool /*bForceReselect*/) const
{
    if(!Profile)Profile=DefaultProfile;
    const float Radius=Profile ? Profile->Radius : 2000.f;
    if(Profile && Profile->bPreferManual && IsValidCombatTarget(LockedTarget,Radius))return LockedTarget;
    // Configuration-consistency adaptation, not a recovered native priority
    // algorithm: selection always runs, while source parry success/assist-follow-
    // up zones combining ForceReselect with SameTarget keep that profile's preference.
    if(Profile && Profile->bPreferPrevious)
    {
        AActor* Retained=Previous ? Previous : CombatTarget.Get();
        if(IsValidCombatTarget(Retained,Radius))return Retained;
    }
    const auto* Pawn=Cast<APawn>(GetOwner());if(!Pawn)return nullptr;
    const auto* Character=Cast<ACharacter>(Pawn);
    FVector Intent=Character ? Character->GetCharacterMovement()->GetCurrentAcceleration().GetSafeNormal2D() : FVector::ZeroVector;
    if(Intent.IsNearlyZero())Intent=Pawn->GetActorForwardVector();
    const FVector View=Pawn->GetBaseAimRotation().Vector();
    AActor* Best=nullptr;float BestScore=-TNumericLimits<float>::Max();
    for(TActorIterator<APawn> It(GetWorld());It;++It)
    {
        if(!IsValidCombatTarget(*It,Radius))continue;
        const FVector Offset=It->GetActorLocation()-Pawn->GetActorLocation();
        const FVector Direction=Offset.GetSafeNormal2D();
        const float FacingAngle=FMath::Acos(FMath::Clamp(FVector::DotProduct(Intent,Direction),-1.,1.))/PI;
        const float CameraAngle=FMath::Acos(FMath::Clamp(FVector::DotProduct(View.GetSafeNormal2D(),Direction),-1.,1.))/PI;
        const auto* ASC=UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(*It);
        // ZZZ's Daze component publishes State_Dazed; generic REEL enemies may
        // still use State_Stunned. Both enter the source stun scoring branch.
        const bool bStunned=ASC && (ASC->HasMatchingGameplayTag(ReelPartyTags::State_Dazed) ||
            ASC->HasMatchingGameplayTag(ReelTags::State_Stunned));
        // Stable camera-frustum approximation also works on a dedicated server.
        const float Score=Profile ? Profile->EvaluateScore(Offset.Size()/FMath::Max(Radius,1.f),FacingAngle,CameraAngle,
            CameraAngle>80.f/360.f,bStunned) : 2.f*(1.f-Offset.Size()/FMath::Max(Radius,1.f))+.5f*(1.f-FacingAngle);
        if(Score>BestScore){Best=*It;BestScore=Score;}
    }
    return Best;
}
void UReelTargetingComponent::SetCombatTarget(AActor* Target,bool bMuteCamera)
{
    CombatTarget=Target;bMuteCombatCamera=bMuteCamera;
}
void UReelTargetingComponent::NotifyManualLook(float Degrees)
{
    if(!LockedTarget || FMath::Abs(Degrees)<KINDA_SMALL_NUMBER)return;
    const double Now=GetWorld()->GetRealTimeSeconds();
    if(Now-MouseWindowStarted>MouseUnlockWindow){MouseWindowStarted=Now;MouseWindowDistance=0.f;}
    MouseWindowDistance+=FMath::Abs(Degrees);
    if(MouseWindowDistance>=MouseUnlockDegrees){ServerSetTarget(nullptr);MouseWindowDistance=0.f;}
}
AActor* UReelTargetingComponent::FindCandidate(int32 Direction) const
{
    // ConfigLockTargetMisc.ManualLockEnterLockTargetID names the selection
    // profile. Only left/right switching retains the separate UE screen-side rule.
    if(Direction==0 && ManualProfile)return SelectCombatTarget(ManualProfile,nullptr);
    const auto* Pawn = Cast<APawn>(GetOwner());
    const auto* PC = Pawn ? Cast<APlayerController>(Pawn->GetController()) : nullptr;
    if (!PC) return nullptr;
    FVector Location; FRotator Rotation; PC->GetPlayerViewPoint(Location, Rotation);
    const FVector Right = FRotationMatrix(Rotation).GetUnitAxis(EAxis::Y);
    AActor* Best = nullptr; float BestScore = TNumericLimits<float>::Max();
    for (TActorIterator<APawn> It(GetWorld()); It; ++It)
    {
        if (!IsValidTarget(*It) || It->GetActorLocation().Equals(GetOwner()->GetActorLocation())) continue;
        const FVector Offset = It->GetActorLocation() - Location;
        if (FVector::DotProduct(Offset.GetSafeNormal(), Rotation.Vector()) < .1f) continue;
        float Score = (1.f - FVector::DotProduct(Offset.GetSafeNormal(), Rotation.Vector())) * 1000.f + Offset.Size() * .1f;
        if (Direction != 0 && LockedTarget)
        {
            if (*It == LockedTarget) continue;
            const float Side = FVector::DotProduct(It->GetActorLocation() - LockedTarget->GetActorLocation(), Right) * Direction;
            if (Side <= 1.f) continue;
            Score = Side + FVector::Dist(It->GetActorLocation(), LockedTarget->GetActorLocation()) * .1f;
        }
        if (Score < BestScore) { BestScore = Score; Best = *It; }
    }
    return Best;
}
void UReelTargetingComponent::ToggleLock()
{
    const double Now=GetWorld()->GetRealTimeSeconds();
    if(LastManualToggleTime>=0. && Now-LastManualToggleTime<ManualToggleCooldown)return;
    LastManualToggleTime=Now;
    if(const auto* Pawn=Cast<APawn>(GetOwner()))
        if(auto* Feedback=UReelCombatFeedbackComponent::Find(Pawn->GetController()))Feedback->NotifyExplicitLock();
    MouseWindowDistance=0.f;MouseWindowStarted=-1.;
    ServerSetTarget(LockedTarget ? nullptr : FindCandidate(0));
}
void UReelTargetingComponent::SwitchTarget(int32 Direction)
{
    if (LockedTarget) if (auto* Next = FindCandidate(FMath::Sign(Direction))) ServerSetTarget(Next);
}
void UReelTargetingComponent::ServerSetTarget_Implementation(AActor* Candidate)
{
    LockedTarget = IsValidTarget(Candidate) ? Candidate : nullptr;
    GetOwner()->ForceNetUpdate();
}
void UReelTargetingComponent::TickComponent(float Delta, ELevelTick Type, FActorComponentTickFunction* Tick)
{
    Super::TickComponent(Delta, Type, Tick);
    auto* Character = Cast<ACharacter>(GetOwner());
    if (!Character) return;
    auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Character);
    if(Character->HasAuthority() && LockedTarget)
    {
        if(ASC && ASC->HasMatchingGameplayTag(ReelTags::State_Dead))LockedTarget=nullptr;
        else if(!IsValidTarget(LockedTarget))
        {
            const auto* TargetASC=IsValid(LockedTarget) ? UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(LockedTarget) : nullptr;
            const bool bTargetDied=!IsValid(LockedTarget) || (TargetASC && TargetASC->HasMatchingGameplayTag(ReelTags::State_Dead));
            LockedTarget=bTargetDied && ManualDeadTargetProfile ? SelectCombatTarget(ManualDeadTargetProfile,nullptr) : nullptr;
            GetOwner()->ForceNetUpdate();
        }
    }
    if (!Character->IsLocallyControlled() && !Character->HasAuthority()) return;
    if(auto* PartyPawn=Cast<AReelPartyCharacter>(Character))
    {
        // GAS source windows own attack facing. Locomotion keeps input-relative
        // turning; camera lock must not rotate a dodge, recovery or moving pawn.
        Character->bUseControllerRotationYaw=false;
        Character->GetCharacterMovement()->bOrientRotationToMovement=PartyPawn->GetCharacterControl()->AllowsMovementFacing();
        if(!PartyPawn->GetAction())bMuteCombatCamera=false;
        return;
    }
    const auto* Equipment = Character->FindComponentByClass<UReelEquipmentComponent>();
    const auto* Weapon = Equipment ? Equipment->GetDefinition() : nullptr;
    const bool bRanged = Weapon && Weapon->bRanged;
    Character->bUseControllerRotationYaw = bRanged && !LockedTarget;
    Character->GetCharacterMovement()->bOrientRotationToMovement = !LockedTarget && !bRanged;
    if (!IsValid(LockedTarget)) return;
    const FVector Direction = LockedTarget->GetActorLocation() - Character->GetActorLocation();
    const FRotator Facing(0.f, Direction.Rotation().Yaw, 0.f);
    Character->SetActorRotation(FMath::RInterpTo(Character->GetActorRotation(), Facing, Delta, 12.f));

}
void UReelTargetingComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps); DOREPLIFETIME_CONDITION(UReelTargetingComponent, LockedTarget, COND_OwnerOnly);
    DOREPLIFETIME_CONDITION(UReelTargetingComponent, CombatTarget, COND_OwnerOnly);
}
