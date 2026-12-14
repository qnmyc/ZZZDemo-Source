// Copyright Epic Games, Inc. All Rights Reserved.
// Adapted from LyraGameplayAbility_FromEquipment and LyraGameplayAbility_RangedWeapon.
#include "Equipment/ReelGunAbilities.h"

#include "Equipment/ReelEquipmentComponent.h"
#include "Equipment/ReelEquipmentInstance.h"
#include "Equipment/ReelWeaponActor.h"
#include "Inventory/ReelInventoryItem.h"
#include "Data/ReelWeaponDefinition.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "AbilitySystem/ReelDamageExecution.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "Abilities/Tasks/AbilityTask_WaitDelay.h"
#include "Abilities/Tasks/AbilityTask_WaitInputRelease.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Engine/World.h"
#include "Animation/AnimSequence.h"

namespace
{
FHitResult TraceShot(AActor* Avatar, AReelWeaponActor* Weapon, const FVector& Origin, const FVector& Direction, float Range)
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(ReelGunTrace), true, Avatar);
    Query.AddIgnoredActor(Weapon);
    FCollisionObjectQueryParams Objects;
    Objects.AddObjectTypesToQuery(ECC_WorldStatic);
    Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
    Objects.AddObjectTypesToQuery(ECC_Pawn);
    FHitResult Focus;
    const FVector AimEnd = Origin + Direction * Range;
    Avatar->GetWorld()->LineTraceSingleByObjectType(Focus, Origin, AimEnd, Objects, Query);
    const FVector FocusPoint = Focus.bBlockingHit ? Focus.ImpactPoint : AimEnd;
    const FVector Muzzle = Weapon->GetMuzzleLocation();
    FHitResult Impact;
    Avatar->GetWorld()->LineTraceSingleByObjectType(Impact, Muzzle,
        Muzzle + (FocusPoint - Muzzle).GetSafeNormal() * (FVector::Dist(Muzzle, FocusPoint) + 5.f), Objects, Query);
    if (!Impact.bBlockingHit) { Impact.TraceEnd = FocusPoint; Impact.ImpactPoint = FocusPoint; }
    return Impact;
}
}

UReelGunAbility::UReelGunAbility()
{
    ActivationBlockedTags.AddTag(ReelTags::State_Dodging);
    ActivationBlockedTags.AddTag(ReelTags::State_Blocking);
}
UReelEquipmentInstance* UReelGunAbility::FindEquipment(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info)
{
    auto* ASC = Info ? Info->AbilitySystemComponent.Get() : nullptr;
    auto* Spec = ASC ? ASC->FindAbilitySpecFromHandle(Handle) : nullptr;
    auto* Instance = Spec ? Cast<UReelEquipmentInstance>(Spec->SourceObject.Get()) : nullptr;
    const auto* Avatar = Info ? Info->AvatarActor.Get() : nullptr;
    const auto* Equipment = Avatar ? Avatar->FindComponentByClass<UReelEquipmentComponent>() : nullptr;
    return Equipment && Instance && Equipment->GetCurrentInstance() == Instance ? Instance : nullptr;
}
UReelEquipmentInstance* UReelGunAbility::GetEquipment() const { return FindEquipment(CurrentSpecHandle, CurrentActorInfo); }
bool UReelGunAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    const FGameplayTagContainer* Source, const FGameplayTagContainer* Target, FGameplayTagContainer* Relevant) const
{
    const auto* Instance = FindEquipment(Handle, Info);
    if (!Instance || !Instance->GetInstigator() || !Instance->GetDefinition() || !Instance->GetDefinition()->bRanged || !Instance->GetWeapon()) return false;
    return Super::CanActivateAbility(Handle, Info, Source, Target, Relevant);
}

UReelGunFireAbility::UReelGunFireAbility()
{
    InputPolicy = EReelInputPolicy::WhileHeld;
    SetAssetTags(FGameplayTagContainer(ReelTags::Ability_Weapon_Fire));
    ActivationOwnedTags.AddTag(ReelTags::State_Attacking);
    ActivationBlockedTags.AddTag(ReelTags::State_Attacking);
    ActivationBlockedTags.AddTag(ReelTags::State_Reloading);
}
bool UReelGunFireAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    const FGameplayTagContainer* Source, const FGameplayTagContainer* Target, FGameplayTagContainer* Relevant) const
{
    if (!Super::CanActivateAbility(Handle, Info, Source, Target, Relevant)) return false;
    return FindEquipment(Handle, Info)->GetInstigator()->GetStatTagStackCount(ReelTags::Weapon_Ammo_Magazine) > 0;
}
void UReelGunFireAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
    auto* ASC = GetAbilitySystemComponentFromActorInfo();
    bDataProcessed = false;
    TargetDataDelegate = ASC->AbilityTargetDataSetDelegate(Handle, Activation.GetActivationPredictionKey()).AddUObject(this, &ThisClass::TargetDataReady);
    if (Info->IsLocallyControlled())
    {
        FVector Origin; FRotator Rotation;
        if (auto* PC = Info->PlayerController.Get()) PC->GetPlayerViewPoint(Origin, Rotation);
        else { Origin = GetAvatarActorFromActorInfo()->GetActorLocation(); Rotation = GetAvatarActorFromActorInfo()->GetActorRotation(); }
        auto* Instance = GetEquipment();
        const float Spread = Instance->GetDefinition()->SpreadAngle * (ASC->HasMatchingGameplayTag(ReelTags::State_Aiming) ? .35f : 1.f);
        FRandomStream Random(Activation.GetActivationPredictionKey().Current);
        const FVector Direction = Random.VRandCone(Rotation.Vector(), FMath::DegreesToRadians(Spread * .5f));
        auto* Aim = new FGameplayAbilityTargetData_LocationInfo();
        Aim->SourceLocation.LocationType = EGameplayAbilityTargetingLocationType::LiteralTransform;
        Aim->SourceLocation.LiteralTransform = FTransform(Direction.Rotation(), Origin);
        Aim->TargetLocation.LocationType = EGameplayAbilityTargetingLocationType::LiteralTransform;
        Aim->TargetLocation.LiteralTransform = FTransform(Origin + Direction * Instance->GetDefinition()->MaxDamageRange);
        FGameplayAbilityTargetDataHandle Data(Aim);
        TargetDataReady(Data, FGameplayTag());
    }
    else
    {
        ASC->CallReplicatedTargetDataDelegatesIfSet(Handle, Activation.GetActivationPredictionKey());
        if (IsActive())
        {
            auto* Timeout = UAbilityTask_WaitDelay::WaitDelay(this, 2.f);
            Timeout->OnFinish.AddDynamic(this, &ThisClass::TargetDataTimeout);
            Timeout->ReadyForActivation();
        }
    }
}
void UReelGunFireAbility::TargetDataReady(const FGameplayAbilityTargetDataHandle& Data, FGameplayTag ApplicationTag)
{
    if (!IsActive() || bDataProcessed) return;
    bDataProcessed = true;
    auto* ASC = GetAbilitySystemComponentFromActorInfo();
    FScopedPredictionWindow Prediction(ASC);
    const bool bNotifyServer = CurrentActorInfo->IsLocallyControlled() && !CurrentActorInfo->IsNetAuthority();
    if (bNotifyServer) ASC->CallServerSetReplicatedTargetData(CurrentSpecHandle, CurrentActivationInfo.GetActivationPredictionKey(), Data, ApplicationTag, ASC->ScopedPredictionKey);

    auto* Instance = GetEquipment();
    const auto* Datum = Data.Num() == 1 ? Data.Get(0) : nullptr;
    const bool bCorrectType = Datum && Datum->GetScriptStruct() == FGameplayAbilityTargetData_LocationInfo::StaticStruct();
    if (!Instance || !bCorrectType) { EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true); return; }
    const auto* Aim = static_cast<const FGameplayAbilityTargetData_LocationInfo*>(Datum);
    AActor* Avatar = GetAvatarActorFromActorInfo();
    const FVector Origin = Aim->SourceLocation.GetTargetingTransform().GetLocation();
    const FVector End = Aim->TargetLocation.GetTargetingTransform().GetLocation();
    const FVector Direction = (End - Origin).GetSafeNormal();
    const auto* Definition = Instance->GetDefinition();
    bool bValid = !Origin.ContainsNaN() && !End.ContainsNaN() && !Direction.IsNearlyZero() &&
        FVector::DistSquared(Origin, Avatar->GetActorLocation()) <= FMath::Square(800.f);
    if (HasAuthority(&CurrentActivationInfo))
    {
        const APawn* Pawn = Cast<APawn>(Avatar);
        bValid &= Pawn && FVector::DotProduct(Direction, Pawn->GetBaseAimRotation().Vector()) >= .819f;
    }
    if (!bValid || !CommitAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo) ||
        (HasAuthority(&CurrentActivationInfo) && !Instance->GetInstigator()->TrySpendRound()))
    { EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true); return; }

    // REEL adds authoritative retracing and muzzle obstruction to Lyra's predicted
    // target-data workflow; clients never submit the authoritative victim/damage.
    const FHitResult Hit = TraceShot(Avatar, Instance->GetWeapon(), Origin, Direction, Definition->MaxDamageRange);
    Instance->GetWeapon()->ShowShot(Hit.ImpactPoint);
    if (Definition->FireAnimation) ASC->PlaySlotAnimationAsDynamicMontage(this, CurrentActivationInfo,
        Definition->FireAnimation, TEXT("DefaultSlot"), .02f, .04f, 1.f, 0.f);
    if (HasAuthority(&CurrentActivationInfo))
    {
        const auto* VictimPawn = Cast<APawn>(Hit.GetActor());
        auto* TargetASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(Hit.GetActor());
        if (VictimPawn && !VictimPawn->IsPlayerControlled() && TargetASC)
        {
            auto Spec = MakeOutgoingGameplayEffectSpec(UReelDamageEffect::StaticClass(), GetAbilityLevel());
            if (Spec.IsValid())
            {
                Spec.Data->SetSetByCallerMagnitude(ReelTags::Data_Damage_Base, Definition->BaseDamage);
                auto Context = Spec.Data->GetContext().Duplicate();
                Context.AddHitResult(Hit, true);
                Spec.Data->SetContext(Context);
                ASC->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), TargetASC);
            }
        }
    }
    ASC->ConsumeClientReplicatedTargetData(CurrentSpecHandle, CurrentActivationInfo.GetActivationPredictionKey());
    auto* Recovery = UAbilityTask_WaitDelay::WaitDelay(this, Definition->FireInterval);
    Recovery->OnFinish.AddDynamic(this, &ThisClass::Finished);
    Recovery->ReadyForActivation();
}
void UReelGunFireAbility::Finished()
{
    if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, HasAuthority(&CurrentActivationInfo), false);
}
void UReelGunFireAbility::TargetDataTimeout()
{
    if (IsActive() && !bDataProcessed) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, true);
}
void UReelGunFireAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled)
{
    if (auto* ASC = GetAbilitySystemComponentFromActorInfo())
    {
        ASC->AbilityTargetDataSetDelegate(Handle, Activation.GetActivationPredictionKey()).Remove(TargetDataDelegate);
        ASC->ConsumeClientReplicatedTargetData(Handle, Activation.GetActivationPredictionKey());
    }
    TargetDataDelegate.Reset();
    Super::EndAbility(Handle, Info, Activation, bReplicate, bCancelled);
}

UReelGunReloadAbility::UReelGunReloadAbility()
{
    SetAssetTags(FGameplayTagContainer(ReelTags::Ability_Weapon_Reload));
    ActivationOwnedTags.AddTag(ReelTags::State_Reloading);
    ActivationBlockedTags.AddTag(ReelTags::State_Attacking);
    ActivationBlockedTags.AddTag(ReelTags::State_Reloading);
}
bool UReelGunReloadAbility::CanActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    const FGameplayTagContainer* Source, const FGameplayTagContainer* Target, FGameplayTagContainer* Relevant) const
{
    if (!Super::CanActivateAbility(Handle, Info, Source, Target, Relevant)) return false;
    auto* Instance = FindEquipment(Handle, Info);
    return Instance->GetInstigator()->GetStatTagStackCount(ReelTags::Weapon_Ammo_Magazine) < Instance->GetDefinition()->MagazineSize &&
        Instance->GetInstigator()->GetStatTagStackCount(ReelTags::Weapon_Ammo_Reserve) > 0;
}
void UReelGunReloadAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
    if (!CommitAbility(Handle, Info, Activation)) { EndAbility(Handle, Info, Activation, true, true); return; }
    auto* Reload = UAbilityTask_WaitDelay::WaitDelay(this, GetEquipment()->GetDefinition()->ReloadDuration);
    const auto* Definition = GetEquipment()->GetDefinition();
    if (Definition->ReloadAnimation) GetAbilitySystemComponentFromActorInfo()->PlaySlotAnimationAsDynamicMontage(this, Activation,
        Definition->ReloadAnimation, TEXT("DefaultSlot"), .08f, .08f, Definition->ReloadAnimation->GetPlayLength() / Definition->ReloadDuration, 0.f);
    Reload->OnFinish.AddDynamic(this, &ThisClass::Finished);
    Reload->ReadyForActivation();
}
void UReelGunReloadAbility::Finished()
{
    if (auto* Instance = GetEquipment(); Instance && HasAuthority(&CurrentActivationInfo)) Instance->GetInstigator()->ReloadMagazine();
    EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, HasAuthority(&CurrentActivationInfo), false);
}
void UReelGunReloadAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled)
{
    auto* ASC = GetAbilitySystemComponentFromActorInfo();
    if (ASC && ASC->GetAnimatingAbility() == this) ASC->CurrentMontageStop(.1f);
    Super::EndAbility(Handle, Info, Activation, bReplicate, bCancelled);
}

UReelGunAimAbility::UReelGunAimAbility()
{
    InputPolicy = EReelInputPolicy::WhileHeld;
    SetAssetTags(FGameplayTagContainer(ReelTags::Ability_Weapon_Aim));
    ActivationOwnedTags.AddTag(ReelTags::State_Aiming);
}
void UReelGunAimAbility::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation, const FGameplayEventData* Event)
{
    if (!CommitAbility(Handle, Info, Activation)) { EndAbility(Handle, Info, Activation, true, true); return; }
    if (Info->IsLocallyControlled())
        if (auto* Camera = GetAvatarActorFromActorInfo()->FindComponentByClass<UCameraComponent>())
        { PreviousFOV = Camera->FieldOfView; Camera->SetFieldOfView(65.f); }
    auto* Release = UAbilityTask_WaitInputRelease::WaitInputRelease(this, true);
    Release->OnRelease.AddDynamic(this, &ThisClass::Released);
    Release->ReadyForActivation();
}
void UReelGunAimAbility::Released(float HeldTime)
{
    if (IsActive()) EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, true, false);
}
void UReelGunAimAbility::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* Info,
    FGameplayAbilityActivationInfo Activation, bool bReplicate, bool bCancelled)
{
    if (Info && Info->IsLocallyControlled() && Info->AvatarActor.IsValid())
        if (auto* Camera = Info->AvatarActor->FindComponentByClass<UCameraComponent>()) Camera->SetFieldOfView(PreviousFOV);
    Super::EndAbility(Handle, Info, Activation, bReplicate, bCancelled);
}
