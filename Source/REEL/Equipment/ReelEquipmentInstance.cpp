// Copyright Epic Games, Inc. All Rights Reserved.
// Adapted from LyraEquipmentInstance.
#include "Equipment/ReelEquipmentInstance.h"
#include "Equipment/ReelWeaponActor.h"
#include "Equipment/ReelEquipmentComponent.h"
#include "Data/ReelWeaponDefinition.h"
#include "GameFramework/Character.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "Inventory/ReelInventoryItem.h"
#include "Animation/AnimInstance.h"
#include "EnhancedInputSubsystems.h"
#include "Engine/LocalPlayer.h"
#include "GameFramework/PlayerController.h"
#if UE_WITH_IRIS
#include "Iris/ReplicationSystem/ReplicationFragmentUtil.h"
#endif

UWorld* UReelEquipmentInstance::GetWorld() const
{
    const auto* Pawn = Cast<APawn>(GetOuter());
    return Pawn ? Pawn->GetWorld() : nullptr;
}

bool UReelEquipmentInstance::SpawnEquipmentActors(UReelWeaponDefinition* InDefinition)
{
    auto* Character = Cast<ACharacter>(GetOuter());
    if (!Character || !Character->HasAuthority() || !InDefinition || !InDefinition->ActorClass) return false;
    Definition = InDefinition;
    Weapon = GetWorld()->SpawnActorDeferred<AReelWeaponActor>(Definition->ActorClass, FTransform::Identity,
        Character, Character, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!Weapon) return false;
    Weapon->Initialize(Definition);
    Weapon->FinishSpawning(FTransform::Identity);
    Weapon->AttachToComponent(Character->GetMesh(), FAttachmentTransformRules::SnapToTargetNotIncludingScale, Definition->AttachSocket);
    Weapon->SetActorRelativeTransform(Definition->GripTransform);
    return true;
}

void UReelEquipmentInstance::DestroyEquipmentActors()
{
    if (Weapon) Weapon->Destroy();
    Weapon = nullptr;
}

void UReelEquipmentInstance::OnEquipped()
{
    if (!bEquipped) { bEquipped = true; ApplyPresentation(); K2_OnEquipped(); }
}

void UReelEquipmentInstance::OnUnequipped()
{
    if (bEquipped)
    {
        bEquipped = false;
        if (AddedMapping && InputSubsystem.IsValid()) InputSubsystem->RemoveMappingContext(AddedMapping);
        AddedMapping = nullptr;
        InputSubsystem.Reset();
        if (auto* Character = Cast<ACharacter>(GetOuter()); Character && PreviousAnimClass && Definition &&
            Character->GetMesh()->GetAnimClass() == Definition->AnimInstanceClass)
            Character->GetMesh()->SetAnimInstanceClass(PreviousAnimClass);
        K2_OnUnequipped();
    }
}
void UReelEquipmentInstance::OnRep_Definition()
{
    if (bEquipped) ApplyPresentation();
    if (const auto* Pawn = Cast<APawn>(GetOuter()))
        if (auto* Equipment = Pawn->FindComponentByClass<UReelEquipmentComponent>()) Equipment->OnEquipmentChanged.Broadcast();
}
void UReelEquipmentInstance::ApplyPresentation()
{
    if (Definition && Definition->InputMapping)
        if (const auto* Pawn = Cast<APawn>(GetOuter()); Pawn && Pawn->IsLocallyControlled())
            if (const auto* PC = Cast<APlayerController>(Pawn->GetController()))
                if (const auto* Player = PC->GetLocalPlayer())
                    if (auto* Subsystem = Player->GetSubsystem<UEnhancedInputLocalPlayerSubsystem>())
                        if (AddedMapping != Definition->InputMapping || InputSubsystem.Get() != Subsystem)
                        {
                            if (AddedMapping && InputSubsystem.IsValid()) InputSubsystem->RemoveMappingContext(AddedMapping);
                            AddedMapping = Definition->InputMapping;
                            InputSubsystem = Subsystem;
                            Subsystem->AddMappingContext(AddedMapping, 2);
                        }
    if (auto* Character = Cast<ACharacter>(GetOuter()); Character && Definition && Definition->AnimInstanceClass)
    {
        if (Character->GetMesh()->GetAnimClass() != Definition->AnimInstanceClass)
        {
            PreviousAnimClass = Character->GetMesh()->GetAnimClass();
            Character->GetMesh()->SetAnimInstanceClass(Definition->AnimInstanceClass);
        }
    }
}

void UReelEquipmentInstance::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass, Definition);
    DOREPLIFETIME(ThisClass, Weapon);
    DOREPLIFETIME(ThisClass, Instigator);
}

#if UE_WITH_IRIS
void UReelEquipmentInstance::RegisterReplicationFragments(UE::Net::FFragmentRegistrationContext& Context,
    UE::Net::EFragmentRegistrationFlags Flags)
{
    UE::Net::FReplicationFragmentUtil::CreateAndRegisterFragmentsForObject(this, Context, Flags);
}
#endif
