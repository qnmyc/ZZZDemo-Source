#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "EngineUtils.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UObject/StrongObjectPtr.h"
#include "Player/ReelGASPlayerController.h"
#include "Player/ReelPlayerState.h"
#include "Player/ReelGASCharacter.h"
#include "Character/ReelEnemyCharacter.h"
#include "Equipment/ReelEquipmentComponent.h"
#include "Equipment/ReelEquipmentInstance.h"
#include "Equipment/ReelGunAbilities.h"
#include "Equipment/ReelWeaponActor.h"
#include "Components/SkeletalMeshComponent.h"
#include "Inventory/ReelInventoryComponent.h"
#include "Inventory/ReelInventoryItem.h"
#include "Data/ReelWeaponDefinition.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelDamageExecution.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Camera/CameraComponent.h"

class FReelRifleNetworkCheck : public IAutomationLatentCommand
{
public:
    explicit FReelRifleNetworkCheck(FAutomationTestBase* InTest) : Test(InTest) {}
    bool Update() override
    {
        if (Stage == 0)
        {
            if (GEditor->PlayWorld) { Test->AddError(TEXT("Stop PIE before rifle test")); return true; }
            Settings.Reset(NewObject<ULevelEditorPlaySettings>(GetTransientPackage(), NAME_None, RF_Transient,
                GetMutableDefault<ULevelEditorPlaySettings>()));
            Settings->SetPlayNetMode(PIE_ListenServer);
            Settings->SetRunUnderOneProcess(true);
            Settings->SetPlayNumberOfClients(2);
            FRequestPlaySessionParams Params;
            Params.EditorPlaySettings = Settings.Get();
            Params.GlobalMapOverride = TEXT("/Game/ThirdPerson/Lvl_ThirdPerson");
            Params.bAllowOnlineSubsystem = false;
            GEditor->RequestPlaySession(Params);
            Deadline = FPlatformTime::Seconds() + 45.;
            Next(1);
            return false;
        }
        UWorld* Server = nullptr;
        UWorld* Client = nullptr;
        for (const auto& Context : GEngine->GetWorldContexts())
        {
            if (Context.WorldType != EWorldType::PIE || !Context.World()) continue;
            if (Context.World()->GetNetMode() == NM_ListenServer) Server = Context.World();
            if (Context.World()->GetNetMode() == NM_Client) Client = Context.World();
        }
        if (Stage == 99) return !Server && !Client;
        if (FPlatformTime::Seconds() > Deadline)
        {
            Test->AddError(FString::Printf(TEXT("Rifle network test timed out at stage %d"), Stage));
            GEditor->RequestEndPlayMap();
            return true;
        }
        if (!Server || !Client) return false;
        if (Stage == 1)
        {
            for (TActorIterator<AReelGASPlayerController> It(Server); It; ++It)
                if (!It->IsLocalController()) ServerPC = *It;
            for (TActorIterator<AReelGASPlayerController> It(Client); It; ++It)
                if (It->IsLocalController()) ClientPC = *It;
            if (!ServerPC.IsValid() || !ClientPC.IsValid() || !SPS() || !CPS() || !SPS()->GetPawn() || !CPS()->GetPawn() ||
                !IsRifle(SE()) || !IsRifle(CE()) || !SI() || !CI()) return false;
            Test->TestEqual(TEXT("Spawned with full magazine"), Mag(SI()), 30);
            Test->TestEqual(TEXT("Spawned with reserve ammo"), Reserve(SI()), 90);
            PersistentItem = SI();
            Test->TestNotNull(TEXT("Equipped rifle has imported SCAR mesh"), SE()->GetDefinition()->Mesh.Get());
            auto* Character = Cast<ACharacter>(ServerPC->GetPawn());
            Character->SetActorLocationAndRotation(Character->GetActorLocation() + FVector(0,0,3000), FRotator::ZeroRotator,
                false, nullptr, ETeleportType::TeleportPhysics);
            Character->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
            ServerPC->SetControlRotation(FRotator::ZeroRotator);
            ClientPC->SetControlRotation(FRotator::ZeroRotator);
            auto* Class = LoadClass<AReelEnemyCharacter>(nullptr, TEXT("/Game/REEL/Combat/BP_TrainingTarget.BP_TrainingTarget_C"));
            FActorSpawnParameters Spawn;
            Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            Target = Server->SpawnActor<AReelEnemyCharacter>(Class, Character->GetActorLocation() + FVector(1000,0,0), FRotator(0,180,0), Spawn);
            Target->GetCharacterMovement()->DisableMovement();
            Target->GetAbilitySystemComponent()->SetNumericAttributeBase(UReelAttributeSet::GetMaxHealthAttribute(), 1000);
            Target->GetAbilitySystemComponent()->SetNumericAttributeBase(UReelAttributeSet::GetCurrentHealthAttribute(), 1000);
            Next(2);
        }
        else if (Stage == 2)
        {
            if (FVector::Dist(ClientPC->GetPawn()->GetActorLocation(), ServerPC->GetPawn()->GetActorLocation()) > 10 || Mag(CI()) != 30) return false;
            Press(ReelTags::Input_Weapon_Aim, false);
            Next(3);
        }
        else if (Stage == 3)
        {
            if (!SPS()->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Aiming)) return false;
            Test->TestEqual(TEXT("Local aim narrows camera FOV"), ClientPC->GetPawn()->FindComponentByClass<UCameraComponent>()->FieldOfView, 65.f);
            const auto* Character = Cast<ACharacter>(ServerPC->GetPawn());
            Test->AddInfo(FString::Printf(TEXT("Rifle grip: hand=%s, actor=%s, barrelY=%s"),
                *Character->GetMesh()->GetSocketTransform(TEXT("hand_r")).GetRotation().Rotator().ToString(),
                *SE()->GetWeapon()->GetActorRotation().ToString(),
                *SE()->GetWeapon()->GetActorRightVector().ToString()));
            Press(ReelTags::Input_Weapon_Fire);
            Next(4);
        }
        else if (Stage == 4)
        {
            if (Mag(SI()) != 29 || Mag(CI()) != 29 || SPS()->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Attacking)) return false;
            Test->TestEqual(TEXT("Remote rifle hit uses server damage execution"), Health(), 974.f);
            Release(ReelTags::Input_Weapon_Aim);
            Press(ReelTags::Input_Weapon_Fire, false);
            Next(5);
        }
        else if (Stage == 5 && Age() > .65)
        {
            Release(ReelTags::Input_Weapon_Fire);
            Next(6);
        }
        else if (Stage == 6)
        {
            if (SPS()->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Attacking) || Mag(CI()) != Mag(SI())) return false;
            Test->TestTrue(TEXT("Holding fire shoots multiple rounds"), Mag(SI()) <= 27);
            Test->TestFalse(TEXT("Aim release clears state"), SPS()->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Aiming));
            BeforeReload = Mag(SI());
            HealthBefore = Health();
            Press(ReelTags::Input_Weapon_Reload);
            Next(7);
        }
        else if (Stage == 7)
        {
            if (!SPS()->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Reloading)) return false;
            Press(ReelTags::Input_Weapon_Fire);
            Next(8);
        }
        else if (Stage == 8 && Age() > .25)
        {
            Test->TestEqual(TEXT("Reload blocks shooting without spending ammo"), Mag(SI()), BeforeReload);
            Test->TestEqual(TEXT("Reload blocks shooting without damage"), Health(), HealthBefore);
            Next(9);
        }
        else if (Stage == 9)
        {
            if (SPS()->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Reloading) || Mag(CI()) != 30) return false;
            Test->TestEqual(TEXT("Reload fills magazine"), Mag(SI()), 30);
            Test->TestEqual(TEXT("Reload transfers exact reserve amount"), Reserve(SI()), 90 - (30 - BeforeReload));
            SI()->RemoveStatTagStack(ReelTags::Weapon_Ammo_Magazine, 29);
            Next(10);
        }
        else if (Stage == 10)
        {
            if (Mag(CI()) != 1) return false;
            Press(ReelTags::Input_Weapon_Fire);
            Next(11);
        }
        else if (Stage == 11)
        {
            if (Mag(CI()) != 0 || SPS()->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Attacking)) return false;
            HealthBefore = Health();
            Press(ReelTags::Input_Weapon_Fire);
            SI()->RemoveStatTagStack(ReelTags::Weapon_Ammo_Reserve, Reserve(SI()) - 10);
            Next(12);
        }
        else if (Stage == 12 && Age() > .25)
        {
            Test->TestEqual(TEXT("Empty rifle causes no damage"), Health(), HealthBefore);
            Test->TestEqual(TEXT("Empty rifle does not underflow ammo"), Mag(SI()), 0);
            if (Reserve(CI()) != 10) return false;
            Press(ReelTags::Input_Weapon_Reload);
            Next(13);
        }
        else if (Stage == 13)
        {
            if (Mag(CI()) != 10 || SPS()->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Reloading)) return false;
            Test->TestEqual(TEXT("Partial reload uses remaining reserve"), Reserve(SI()), 0);
            Press(ReelTags::Input_Weapon_Reload);
            Next(14);
        }
        else if (Stage == 14 && Age() > .2)
        {
            Test->TestFalse(TEXT("No reserve prevents reload"), SPS()->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Reloading));
            SI()->AddStatTagStack(ReelTags::Weapon_Ammo_Reserve, 20);
            Next(15);
        }
        else if (Stage == 15)
        {
            if (Reserve(CI()) != 20) return false;
            Press(ReelTags::Input_Weapon_Reload);
            Next(16);
        }
        else if (Stage == 16)
        {
            if (!SPS()->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Reloading)) return false;
            ClientPC->SelectWeapon(0);
            Next(17);
        }
        else if (Stage == 17 && Age() > 1.8)
        {
            if (!SE()->GetDefinition() || SE()->GetDefinition()->WeaponId != TEXT("Axe") || !CE()->GetDefinition() || CE()->GetDefinition()->WeaponId != TEXT("Axe")) return false;
            Test->TestFalse(TEXT("Switch cancels reload"), SPS()->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Reloading));
            Test->TestEqual(TEXT("Cancelled reload preserves magazine"), Mag(PersistentItem.Get()), 10);
            Test->TestEqual(TEXT("Cancelled reload preserves reserve"), Reserve(PersistentItem.Get()), 20);
            Target->SetActorLocation(ServerPC->GetPawn()->GetActorLocation() + FVector(100,0,0));
            Target->GetAbilitySystemComponent()->SetNumericAttributeBase(UReelAttributeSet::GetCurrentHealthAttribute(), 200);
            Press(ReelTags::Input_Attack_Light);
            Next(18);
        }
        else if (Stage == 18 && Age() > 1.3)
        {
            Test->TestEqual(TEXT("Warrior melee still deals damage after gun switch"), Health(), 170.f);
            ClientPC->SelectWeapon(2);
            Next(19);
        }
        else if (Stage == 19)
        {
            if (!IsRifle(SE()) || !IsRifle(CE()) || !SI() || !CI() || !RifleAbilitiesReady()) return false;
            Test->TestTrue(TEXT("Re-equipped rifle uses same inventory item"), SI() == PersistentItem.Get());
            Test->TestEqual(TEXT("Switch does not refill rifle"), Mag(SI()), 10);
            Press(ReelTags::Input_Weapon_Aim, false);
            Press(ReelTags::Input_Weapon_Reload);
            Next(20);
        }
        else if (Stage == 20)
        {
            if (!SPS()->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Reloading)) return false;
            ClientPC->SelectCharacter(1);
            Next(21);
        }
        else if (Stage == 21)
        {
            if (!CPS()->GetPawn() || CPS()->GetSelectedCharacterIndex() != 1 || !IsRifle(CE()) || !SI() || !CI()) return false;
            if (CPS()->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Aiming) || SPS()->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Reloading)) return false;
            Test->TestTrue(TEXT("Quinn switch preserves inventory identity"), SI() == PersistentItem.Get());
            Test->TestEqual(TEXT("Quinn switch preserves ammo"), Mag(SI()), 10);
            OldPawn = ServerPC->GetPawn();
            auto* ASC = SPS()->GetReelASC();
            auto Spec = ASC->MakeOutgoingSpec(UReelDamageEffect::StaticClass(), 1.f, ASC->MakeEffectContext());
            Spec.Data->SetSetByCallerMagnitude(ReelTags::Data_Damage_Base, 1000.f);
            ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
            Next(22);
        }
        else if (Stage == 22)
        {
            if (!SPS()->GetPawn() || !CPS()->GetPawn() || ServerPC->GetPawn() == OldPawn.Get() || !IsRifle(SE()) || !IsRifle(CE()) || !CI()) return false;
            if (CPS()->GetAttributes()->GetCurrentHealth() != 100.f) return false;
            Test->TestTrue(TEXT("Respawn keeps persistent rifle item"), SI() == PersistentItem.Get());
            Test->TestEqual(TEXT("Respawn preserves magazine"), Mag(CI()), 10);
            Test->TestEqual(TEXT("Respawn preserves reserve"), Reserve(CI()), 20);
            Test->AddInfo(TEXT("Remote spawn rifle, fire/aim/reload, empty ammo, cancellation, melee coexistence, Quinn switch and respawn passed."));
            GEditor->RequestEndPlayMap();
            Next(99);
        }
        return false;
    }
private:
    void Next(int32 Value) { Stage = Value; PhaseTime = FPlatformTime::Seconds(); }
    double Age() const { return FPlatformTime::Seconds() - PhaseTime; }
    AReelPlayerState* SPS() const { return ServerPC->GetPlayerState<AReelPlayerState>(); }
    AReelPlayerState* CPS() const { return ClientPC->GetPlayerState<AReelPlayerState>(); }
    UReelEquipmentComponent* SE() const { return ServerPC->GetPawn()->FindComponentByClass<UReelEquipmentComponent>(); }
    UReelEquipmentComponent* CE() const { return ClientPC->GetPawn()->FindComponentByClass<UReelEquipmentComponent>(); }
    UReelInventoryItem* SI() const { auto* I = SE()->GetCurrentInstance(); return I ? I->GetInstigator() : nullptr; }
    UReelInventoryItem* CI() const { auto* I = CE()->GetCurrentInstance(); return I ? I->GetInstigator() : nullptr; }
    int32 Mag(UReelInventoryItem* I) const { return I ? I->GetStatTagStackCount(ReelTags::Weapon_Ammo_Magazine) : -1; }
    int32 Reserve(UReelInventoryItem* I) const { return I ? I->GetStatTagStackCount(ReelTags::Weapon_Ammo_Reserve) : -1; }
    bool IsRifle(UReelEquipmentComponent* E) const { return E->GetDefinition() && E->GetDefinition()->WeaponId == TEXT("SCAR"); }
    bool RifleAbilitiesReady() const
    {
        int32 Ready = 0;
        for (const auto& Spec : CPS()->GetReelASC()->GetActivatableAbilities())
            if (Cast<UReelGunAbility>(Spec.Ability) && UReelGunAbility::FindEquipment(Spec.Handle, CPS()->GetReelASC()->AbilityActorInfo.Get())) ++Ready;
        return Ready == 3;
    }
    float Health() const { return Target->GetAbilitySystemComponent()->GetNumericAttribute(UReelAttributeSet::GetCurrentHealthAttribute()); }
    void Press(FGameplayTag Tag, bool bRelease = true)
    {
        auto* ASC = CPS()->GetReelASC();
        ASC->InputTagPressed(Tag);
        ASC->ProcessAbilityInput(false);
        if (bRelease) ASC->InputTagReleased(Tag);
    }
    void Release(FGameplayTag Tag) { auto* ASC = CPS()->GetReelASC(); ASC->InputTagReleased(Tag); ASC->ProcessAbilityInput(false); }
    FAutomationTestBase* Test;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    TWeakObjectPtr<AReelGASPlayerController> ServerPC, ClientPC;
    TWeakObjectPtr<AReelEnemyCharacter> Target;
    TWeakObjectPtr<UReelInventoryItem> PersistentItem;
    TWeakObjectPtr<APawn> OldPawn;
    int32 Stage = 0, BeforeReload = 0;
    double Deadline = 0., PhaseTime = 0.;
    float HealthBefore = 0.f;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelRifleNetworkTest, "REEL.Rifle.RemoteMixedCombat",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelRifleNetworkTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FReelRifleNetworkCheck(this));
    return true;
}
#endif
