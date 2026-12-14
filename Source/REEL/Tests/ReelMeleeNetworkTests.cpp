#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/NetDriver.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UObject/StrongObjectPtr.h"
#include "Player/ReelPlayerState.h"
#include "Player/ReelGASCharacter.h"
#include "Player/ReelGASPlayerController.h"
#include "Character/ReelEnemyCharacter.h"
#include "Combat/ReelCombatComponent.h"
#include "Equipment/ReelEquipmentComponent.h"
#include "Data/ReelWeaponDefinition.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "AbilitySystem/ReelDamageExecution.h"
#include "GameFramework/CharacterMovementComponent.h"

class FReelMeleeNetworkCheck : public IAutomationLatentCommand
{
public:
    explicit FReelMeleeNetworkCheck(FAutomationTestBase* InTest, bool bInDedicated = false, bool bInImpaired = false)
        : Test(InTest), bDedicated(bInDedicated), bImpaired(bInImpaired) {}
    virtual bool Update() override
    {
        if (Stage == 0)
        {
            if (GEditor->PlayWorld) { Test->AddError(TEXT("Stop PIE before melee test.")); return true; }
            Settings.Reset(NewObject<ULevelEditorPlaySettings>(GetTransientPackage(), NAME_None, RF_Transient,
                GetMutableDefault<ULevelEditorPlaySettings>()));
            Settings->SetPlayNetMode(bDedicated ? PIE_Client : PIE_ListenServer);
            Settings->SetRunUnderOneProcess(true);
            Settings->SetPlayNumberOfClients(2);
            Settings->SetClientWindowSize(FIntPoint(640, 360));
            FRequestPlaySessionParams Params;
            Params.EditorPlaySettings = Settings.Get();
            Params.GlobalMapOverride = TEXT("/Game/ThirdPerson/Lvl_ThirdPerson");
            Params.bAllowOnlineSubsystem = false;
            GEditor->RequestPlaySession(Params);
            Deadline = FPlatformTime::Seconds() + 45.0;
            Stage = 1;
            return false;
        }
        UWorld* Server = nullptr;
        UWorld* Client = nullptr;
        for (const auto& Context : GEngine->GetWorldContexts())
            if (Context.WorldType == EWorldType::PIE && Context.World())
            {
                if (Context.World()->GetNetMode() == (bDedicated ? NM_DedicatedServer : NM_ListenServer)) Server = Context.World();
                if (Context.World()->GetNetMode() == NM_Client) Client = Context.World();
            }
        if (Stage == 8) return !Server && !Client;
        if (FPlatformTime::Seconds() > Deadline)
        {
            Test->AddError(FString::Printf(TEXT("Melee test timed out at stage %d, punches %d."), Stage, Punches));
            GEditor->RequestEndPlayMap();
            return true;
        }
        if (!Server || !Client) return false;
        if (Stage == 1)
        {
            for (TActorIterator<AReelGASPlayerController> It(Client); It; ++It)
                if (It->IsLocalController()) ClientPC = *It;
            if (ClientPC.IsValid())
                if (const auto* ClientPS = ClientPC->GetPlayerState<AReelPlayerState>())
                    for (TActorIterator<AReelGASPlayerController> It(Server); It; ++It)
                        if (const auto* ServerPS = It->GetPlayerState<AReelPlayerState>();
                            ServerPS && ServerPS->GetPlayerId() == ClientPS->GetPlayerId()) ServerPC = *It;
            if (!ServerPC.IsValid() || !ClientPC.IsValid()) return false;
            auto* PS = ClientPC->GetPlayerState<AReelPlayerState>();
            if (!PS || !PS->GetPawn() || PS->GetAttributes()->GetCurrentHealth() != 100.f || PS->GetReelASC()->GetActivatableAbilities().IsEmpty()) return false;
            auto* Character = Cast<AReelGASCharacter>(ServerPC->GetPawn());
            if (!Character) return false;
            const auto* ServerEquipment = Character->FindComponentByClass<UReelEquipmentComponent>();
            const auto* ClientEquipment = PS->GetPawn()->FindComponentByClass<UReelEquipmentComponent>();
            if (!ServerEquipment->GetDefinition() || !ClientEquipment->GetDefinition() ||
                ServerEquipment->GetDefinition()->WeaponId != TEXT("Axe") || ClientEquipment->GetDefinition()->WeaponId != TEXT("Axe"))
            { ClientPC->SelectWeapon(0); return false; }
            // 将战斗样本移到地图上空，隔离关卡障碍；检测仍使用真实服务器骨骼、动画通知和 Pawn 碰撞。
            const FVector Origin = Character->GetActorLocation() + FVector(0.f, 0.f, 3000.f);
            Character->SetActorLocationAndRotation(Origin, FRotator::ZeroRotator, false, nullptr, ETeleportType::TeleportPhysics);
            Character->GetCharacterMovement()->DisableMovement();
            auto* TargetClass = LoadClass<AReelEnemyCharacter>(nullptr, TEXT("/Game/REEL/Combat/BP_TrainingTarget.BP_TrainingTarget_C"));
            if (!TargetClass) { Test->AddError(TEXT("Training target asset is missing.")); GEditor->RequestEndPlayMap(); Stage = 8; return false; }
            FActorSpawnParameters SpawnInfo;
            SpawnInfo.Name = TEXT("ReelNetworkCombatTarget");
            SpawnInfo.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            Target = Server->SpawnActor<AReelEnemyCharacter>(TargetClass, Origin + FVector(135.f, 0.f, 0.f), FRotator(0.f, 180.f, 0.f), SpawnInfo);
            Target->GetCharacterMovement()->DisableMovement();
            PersistentASC = ServerPC->GetPlayerState<AReelPlayerState>()->GetReelASC();
            Stage = 2;
        }
        else if (Stage == 2)
        {
            if (!ClientTarget(Client)) return false;
            if (bDedicated)
            {
                Test->TestEqual(TEXT("Dedicated world has no local player"), Server->GetGameInstance()->GetNumLocalPlayers(), 0);
                Test->TestEqual(TEXT("Dedicated world serves two remote players"), Server->GetNumPlayerControllers(), 2);
            }
            if (bImpaired)
            {
#if DO_ENABLE_NET_TEST
                FPacketSimulationSettings Profile;
                Profile.PktLagMin = 60;
                Profile.PktLagMax = 90;
                Profile.PktLoss = 5;
                for (const auto& Context : GEngine->GetWorldContexts())
                    if (Context.WorldType == EWorldType::PIE && Context.World())
                        if (auto* Driver = Context.World()->GetNetDriver())
                        {
                            Driver->SetPacketSimulationSettings(Profile);
                            Test->TestEqual(TEXT("Driver applies 5 percent outbound packet loss"), Driver->PacketSimulationSettings.PktLoss, 5);
                            Test->TestEqual(TEXT("Driver applies minimum 60ms outbound delay"), Driver->PacketSimulationSettings.PktLagMin, 60);
                        }
                Test->AddInfo(TEXT("All server/client drivers use 60-90ms outbound delay and 5% packet loss; RPC and GAS paths are unchanged."));
#else
                Test->AddError(TEXT("Packet simulation is unavailable in this build."));
                GEditor->RequestEndPlayMap(); Stage = 8; return false;
#endif
            }
            ClientAttack();
            Stage = 3;
        }
        else if (Stage == 3)
        {
            auto* Combat = ServerPC->GetPawn()->FindComponentByClass<UReelCombatComponent>();
            bSawAttackActive |= Combat->IsAttackActive();
            bSawHitWindow |= Combat->IsHitWindowOpen();
            if (Combat->IsAttackActive() || ClientPC->GetPlayerState<AReelPlayerState>()->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Attacking)) return false;
            if (!bSawAttackActive)
            {
                if (FPlatformTime::Seconds() - AttackRequestedAt < 2.0) return false;
                Test->AddError(TEXT("Client attack never became active on the server."));
                GEditor->RequestEndPlayMap(); Stage = 8; return false;
            }
            // 等到整段动作结束再检查，确保窗口内多个 Sweep 没有重复扣血。
            auto* TargetASC = Target->GetAbilitySystemComponent();
            const float Expected = FMath::Max(0.f, 100.f - 30.f * (Punches + 1));
            const float Health = TargetASC->GetNumericAttribute(UReelAttributeSet::GetCurrentHealthAttribute());
            Test->TestTrue(TEXT("Animation notify opened authoritative hit window"), bSawHitWindow);
            if (!Test->TestEqual(TEXT("One punch applies one damage result"), Health, Expected))
            { GEditor->RequestEndPlayMap(); Stage = 8; return false; }
            Test->TestFalse(TEXT("Hit window closes after montage"), Combat->IsHitWindowOpen());
            auto* Replica = ClientTarget(Client);
            if (!Replica || Replica->GetAbilitySystemComponent()->GetNumericAttribute(UReelAttributeSet::GetCurrentHealthAttribute()) != Expected) return false;
            ++Punches;
            if (Punches < 4) ClientAttack();
            else Stage = 4;
        }
        else if (Stage == 4)
        {
            auto* Replica = ClientTarget(Client);
            if (!Replica || !Replica->FindComponentByClass<UReelCombatComponent>()->IsDead() ||
                !Target->FindComponentByClass<UReelCombatComponent>()->IsDead()) return false;
            Test->AddInfo(TEXT("Predicted client punch -> animation notify -> server sweep -> Execution -> replicated health/death succeeded."));
            // 使用服务器伤害 GE 验证玩家死亡、阻止切人和保留 ASC 的重生流程。
            OldPlayerPawn = ServerPC->GetPawn();
            auto Context = PersistentASC->MakeEffectContext();
            auto Spec = PersistentASC->MakeOutgoingSpec(UReelDamageEffect::StaticClass(), 1.f, Context);
            Spec.Data->SetSetByCallerMagnitude(ReelTags::Data_Damage_Base, 1000.f);
            PersistentASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());
            Stage = 5;
        }
        else if (Stage == 5)
        {
            auto* PS = ClientPC->GetPlayerState<AReelPlayerState>();
            if (!PS->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Dead) || PS->GetAttributes()->GetCurrentHealth() != 0.f) return false;
            if (!PS->GetPawn()->FindComponentByClass<UReelCombatComponent>()->IsDead()) return false;
            Stage = 6;
        }
        else if (Stage == 6)
        {
            auto* ServerPS = ServerPC->GetPlayerState<AReelPlayerState>();
            auto* ClientPS = ClientPC->GetPlayerState<AReelPlayerState>();
            if (!ServerPC->GetPawn() || ServerPC->GetPawn() == OldPlayerPawn.Get() || !ClientPS->GetPawn() ||
                ClientPS->GetReelASC()->GetAvatarActor() != ClientPS->GetPawn() || ClientPS->GetAttributes()->GetCurrentHealth() != 100.f ||
                ClientPS->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Dead)) return false;
            Test->TestTrue(TEXT("Respawn preserves PlayerState ASC"), ServerPS->GetReelASC() == PersistentASC.Get());
            Test->TestFalse(TEXT("Respawned pawn is alive"), ClientPS->GetPawn()->FindComponentByClass<UReelCombatComponent>()->IsDead());
            Test->AddInfo(TEXT("Player death and automatic respawn replicated; ASC retained and health restored."));
            GEditor->RequestEndPlayMap();
            Stage = 8;
        }
        return false;
    }
private:
    void ClientAttack()
    {
        bSawAttackActive = bSawHitWindow = false;
        AttackRequestedAt = FPlatformTime::Seconds();
        auto* ASC = ClientPC->GetPlayerState<AReelPlayerState>()->GetReelASC();
        ASC->InputTagPressed(ReelTags::Input_Attack_Light);
        ASC->ProcessAbilityInput(false);
        ASC->InputTagReleased(ReelTags::Input_Attack_Light);
    }
    AReelEnemyCharacter* ClientTarget(UWorld* Client) const
    {
        for (TActorIterator<AReelEnemyCharacter> It(Client); It; ++It)
            if (Target.IsValid() && FVector::DistSquared(It->GetActorLocation(), Target->GetActorLocation()) < 100.f) return *It;
        return nullptr;
    }
    FAutomationTestBase* Test;
    int32 Stage = 0, Punches = 0;
    double Deadline = 0;
    double AttackRequestedAt = 0;
    bool bSawAttackActive = false, bSawHitWindow = false;
    bool bDedicated = false, bImpaired = false;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    TWeakObjectPtr<AReelGASPlayerController> ServerPC, ClientPC;
    TWeakObjectPtr<AReelEnemyCharacter> Target;
    TWeakObjectPtr<UReelAbilitySystemComponent> PersistentASC;
    TWeakObjectPtr<APawn> OldPlayerPawn;
};
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelMeleeNetworkTest, "REEL.Network.LightAttackAndRespawn",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelMeleeNetworkTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FReelMeleeNetworkCheck(this));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelDedicatedMeleeTest, "REEL.Integration.DedicatedCombatAndRespawn",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelDedicatedMeleeTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FReelMeleeNetworkCheck(this, true));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelImpairedMeleeTest, "REEL.Integration.LagAndLossCombat",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelImpairedMeleeTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FReelMeleeNetworkCheck(this, false, true));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelDedicatedImpairedMeleeTest, "REEL.Integration.DedicatedLagAndLossCombat",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelDedicatedImpairedMeleeTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FReelMeleeNetworkCheck(this, true, true));
    return true;
}
#endif
