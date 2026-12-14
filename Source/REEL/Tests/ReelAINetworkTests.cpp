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
#include "Character/ReelEnemyCharacter.h"
#include "AI/ReelAIController.h"
#include "AI/ReelEnemyAIData.h"
#include "AI/ReelEncounterDirector.h"
#include "AI/ReelEnemyProjectile.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelCombatEffects.h"
#include "AbilitySystem/ReelDamageExecution.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Combat/ReelCombatComponent.h"
#include "BehaviorTree/BlackboardComponent.h"
#include "BrainComponent.h"
#include "NavigationSystem.h"
#include "NavMesh/RecastNavMesh.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavigationPath.h"

class FReelAINetworkCheck : public IAutomationLatentCommand
{
public:
    explicit FReelAINetworkCheck(FAutomationTestBase* InTest) : Test(InTest) {}
    bool Update() override
    {
        if (Stage == 0)
        {
            if (GEditor->PlayWorld) { Test->AddError(TEXT("Stop PIE before AI test")); return true; }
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
            Deadline = FPlatformTime::Seconds() + 40.;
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
            Test->AddError(FString::Printf(TEXT("AI test timed out at stage %d: %s"), Stage, *WaitingFor));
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
            for (TActorIterator<AReelEncounterDirector> It(Server); It; ++It) Director = *It;
            if (!ServerPC.IsValid() || !ClientPC.IsValid() || !Director.IsValid() || !ServerPC->GetPawn() || !ClientPC->GetPawn())
            {
                WaitingFor = FString::Printf(TEXT("PC server=%d client=%d director=%d"), ServerPC.IsValid(), ClientPC.IsValid(), Director.IsValid());
                return false;
            }
            auto* ClientState = ClientPC->GetPlayerState<AReelPlayerState>();
            if (ClientPC->HasAuthority() || !ClientState || !SPS() ||
                ClientState->GetReelASC()->GetAvatarActor() != ClientPC->GetPawn())
            {
                WaitingFor = FString::Printf(TEXT("Client player state=%d authority=%d avatar ready=%d"), ClientState != nullptr,
                    ClientPC->HasAuthority(), ClientState && ClientState->GetReelASC()->GetAvatarActor() == ClientPC->GetPawn());
                return false;
            }
            auto* Nav = UNavigationSystemV1::GetCurrent(Server);
            FNavLocation Point;
            if (!Nav || !Nav->GetRandomReachablePointInRadius(ServerPC->GetPawn()->GetActorLocation(), 500.f, Point))
            {
                auto* Data = Nav ? Cast<ARecastNavMesh>(Nav->GetDefaultNavDataInstance(FNavigationSystem::DontCreate)) : nullptr;
                FNavLocation Anywhere;
                const bool bAnyPoint = Nav && Nav->GetRandomPoint(Anywhere);
                int32 BoundsCount = 0;
                for (TActorIterator<ANavMeshBoundsVolume> It(Server); It; ++It) ++BoundsCount;
                FHitResult Floor;
                const FVector Origin = ServerPC->GetPawn()->GetActorLocation();
                FCollisionQueryParams Params(SCENE_QUERY_STAT(ReelAINavDiagnostic), false, ServerPC->GetPawn());
                Server->LineTraceSingleByChannel(Floor, Origin, Origin - FVector(0,0,1000), ECC_Visibility, Params);
                WaitingFor = FString::Printf(TEXT("Navigation system=%d data=%d bounds=%d tiles=%d active=%d any=%d point=%s origin=%s floor=%s at=%s relevant=%d"), Nav != nullptr,
                    Data != nullptr, BoundsCount, Data ? Data->GetNavMeshTilesCount() : 0, Data ? Data->GetNumActiveTiles() : 0, bAnyPoint, *Anywhere.Location.ToString(), *Origin.ToString(),
                    *GetNameSafe(Floor.GetActor()), *Floor.ImpactPoint.ToString(), Floor.GetComponent() && Floor.GetComponent()->CanEverAffectNavigation());
                return false;
            }
            ServerPC->GetPawn()->SetActorLocation(Point.Location + FVector(0,0,96), false, nullptr, ETeleportType::TeleportPhysics);
            auto* ASC = SPS()->GetReelASC();
            ASC->SetNumericAttributeBase(UReelAttributeSet::GetMaxHealthAttribute(), 1000);
            ASC->SetNumericAttributeBase(UReelAttributeSet::GetCurrentHealthAttribute(), 1000);
            for (TActorIterator<AReelGASPlayerController> It(Server); It; ++It)
                if (*It != ServerPC.Get())
                    if (auto* State = It->GetPlayerState<AReelPlayerState>()) State->GetReelASC()->SetLooseGameplayTagCount(ReelTags::State_Dead, 1);
            Next(2);
        }
        else if (Stage == 2)
        {
            if (!ClientPC.IsValid() || !ClientPC->GetPlayerState<AReelPlayerState>() ||
                ClientPC->GetPlayerState<AReelPlayerState>()->GetAttributes()->GetCurrentHealth() != 1000.f) return false;
            ClientPC->StartEncounter();
            Next(3);
        }
        else if (Stage == 3)
        {
            if (Director->GetAliveCount() != 2)
            {
                if (Age() > 1.) { ClientPC->StartEncounter(); PhaseTime = FPlatformTime::Seconds(); }
                return false;
            }
            for (TActorIterator<AReelEnemyCharacter> It(Server); It; ++It)
            {
                if (It->AllowsTrainingCommands() || !It->GetAIData()) continue;
                if (It->GetAIData()->bRanged) Ranged = *It;
                else Melee = *It;
            }
            if (!Melee.IsValid() || !Ranged.IsValid()) return false;
            MeleeStart = Melee->GetActorLocation();
            Test->TestNotNull(TEXT("Melee uses server AIController"), Cast<AReelAIController>(Melee->GetController()));
            Test->TestNotNull(TEXT("Ranged uses server AIController"), Cast<AReelAIController>(Ranged->GetController()));
            Next(4);
        }
        else if (Stage == 4)
        {
            bMeleeAttacked |= Melee->GetAbilitySystemComponent()->HasMatchingGameplayTag(ReelTags::State_Attacking);
            for (TActorIterator<AReelEnemyProjectile> It(Server); It; ++It) bProjectileOnServer = true;
            for (TActorIterator<AReelEnemyProjectile> It(Client); It; ++It) bProjectileOnClient = true;
            bool bMeleeReplica = false, bRangedReplica = false;
            for (TActorIterator<AReelEnemyCharacter> It(Client); It; ++It)
            {
                if (!It->GetAIData()) continue;
                if (It->GetAIData()->bRanged) bRangedReplica = true;
                else bMeleeReplica = true;
            }
            if (!bMeleeAttacked || !bProjectileOnServer || !bProjectileOnClient || !bMeleeReplica || !bRangedReplica ||
                SPS()->GetAttributes()->GetCurrentHealth() >= 1000.f || FVector::DistSquared(MeleeStart, Melee->GetActorLocation()) < 10000.f) return false;
            Test->AddInfo(TEXT("Server perception, navigation chase, GAS melee/ranged attacks and replicated projectiles observed."));
            SPS()->GetReelASC()->SetLooseGameplayTagCount(ReelTags::State_Attacking, 1);
            Next(41);
        }
        else if (Stage == 41)
        {
            auto* ASC = Melee->GetAbilitySystemComponent();
            if (!ASC->HasMatchingGameplayTag(ReelTags::State_Dodging) && !ASC->HasMatchingGameplayTag(ReelTags::State_Blocking)) return false;
            Test->AddInfo(TEXT("Melee enemy selected a defensive GAS action against an incoming attack."));
            SPS()->GetReelASC()->SetLooseGameplayTagCount(ReelTags::State_Attacking, 0);
            auto* Nav = UNavigationSystemV1::GetCurrent(Server);
            bool bFound = false;
            FNavLocation Point;
            for (int32 Index = 0; Index < 8; ++Index)
            {
                const FVector Offset = FRotator(0, Index * 45.f, 0).Vector() * 220.f;
                if (!Nav->ProjectPointToNavigation(ServerPC->GetPawn()->GetActorLocation() + Offset, Point) ||
                    FVector::DistSquared2D(Point.Location, ServerPC->GetPawn()->GetActorLocation()) >= FMath::Square(300.f)) continue;
                // A fixture hidden behind cover cannot exercise sight-driven retreat.
                if (Server->LineTraceTestByObjectType(Point.Location+FVector(0,0,70),
                    ServerPC->GetPawn()->GetActorLocation()+FVector(0,0,20), FCollisionObjectQueryParams(ECC_WorldStatic))) continue;
                const FVector Away = (Point.Location - ServerPC->GetPawn()->GetActorLocation()).GetSafeNormal2D();
                FNavLocation RetreatPoint;
                if (!Nav->ProjectPointToNavigation(Point.Location + Away * 400.f, RetreatPoint)) continue;
                auto* Path = Nav->FindPathToLocationSynchronously(Server, Point.Location, RetreatPoint.Location, Ranged.Get());
                if (!Path || !Path->IsValid() || Path->IsPartial()) continue;
                bFound = true;
                break;
            }
            if (!bFound) { Test->AddError(TEXT("No nearby navigable fixture for ranged retreat")); GEditor->RequestEndPlayMap(); Next(99); return false; }
            Ranged->SetActorLocation(Point.Location + FVector(0,0,96), false, nullptr, ETeleportType::TeleportPhysics);
            const FRotator Facing = (ServerPC->GetPawn()->GetActorLocation()-Ranged->GetActorLocation()).Rotation();
            Ranged->SetActorRotation(FRotator(0.f, Facing.Yaw, 0.f));
            Ranged->GetController()->SetControlRotation(FRotator(0.f, Facing.Yaw, 0.f));
            RangedStart = Ranged->GetActorLocation();
            RetreatStartDistance = FVector::Dist2D(RangedStart, ServerPC->GetPawn()->GetActorLocation());
            Next(42);
        }
        else if (Stage == 42)
        {
            WaitingFor = FString::Printf(TEXT("retreat displacement=%.0f distance=%.0f initial=%.0f"),
                FVector::Dist2D(RangedStart, Ranged->GetActorLocation()),
                FVector::Dist2D(Ranged->GetActorLocation(), ServerPC->GetPawn()->GetActorLocation()), RetreatStartDistance);
            if (FVector::DistSquared(RangedStart, Ranged->GetActorLocation()) < FMath::Square(80.f) ||
                FVector::Dist2D(Ranged->GetActorLocation(), ServerPC->GetPawn()->GetActorLocation()) < RetreatStartDistance + 60.f) return false;
            Test->AddInfo(TEXT("Ranged enemy navigated away when the player was too close."));
            for (AReelEnemyCharacter* Enemy : {Melee.Get(), Ranged.Get()})
            {
                auto* ASC = Enemy->GetAbilitySystemComponent();
                ASC->ApplyGameplayEffectToSelf(GetDefault<UReelStunEffect>(), 1.f, ASC->MakeEffectContext());
            }
            Next(5);
        }
        else if (Stage == 5 && Age() > .15)
        {
            for (AReelEnemyCharacter* Enemy : {Melee.Get(), Ranged.Get()})
            {
                auto* ASC = Enemy->GetAbilitySystemComponent();
                Test->TestTrue(TEXT("Enemy is stunned"), ASC->HasMatchingGameplayTag(ReelTags::State_Stunned));
                Test->TestFalse(TEXT("Stun cancels active attack"), ASC->HasMatchingGameplayTag(ReelTags::State_Attacking));
                Test->TestFalse(TEXT("Stun closes hit window"), Enemy->FindComponentByClass<UReelCombatComponent>()->IsHitWindowOpen());
                Test->TestTrue(TEXT("Stun stops movement"), Enemy->GetVelocity().Size() < 5.f);
            }
            Next(6);
        }
        else if (Stage == 6 && Age() > .8)
        {
            Test->TestFalse(TEXT("Stun expires"), Melee->GetAbilitySystemComponent()->HasMatchingGameplayTag(ReelTags::State_Stunned));
            for (AReelEnemyCharacter* Enemy : {Melee.Get(), Ranged.Get()})
            {
                auto* Source = SPS()->GetReelASC();
                auto Spec = Source->MakeOutgoingSpec(UReelDamageEffect::StaticClass(), 1.f, Source->MakeEffectContext());
                Spec.Data->SetSetByCallerMagnitude(ReelTags::Data_Damage_Base, 1000.f);
                const int32 XPBefore = SPS()->GetProgression()->GetState().XP;
                const int32 Reward = Enemy->GetAIData()->XPReward * Enemy->GetEnemyLevel();
                Source->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), Enemy->GetAbilitySystemComponent());
                Test->TestEqual(TEXT("Authoritative kill grants configured XP"), SPS()->GetProgression()->GetState().XP, XPBefore + Reward);
                Source->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(), Enemy->GetAbilitySystemComponent());
                Test->TestEqual(TEXT("A defeated enemy cannot grant XP twice"), SPS()->GetProgression()->GetState().XP, XPBefore + Reward);
                Test->TestTrue(TEXT("Lethal damage sets dead state"), Enemy->GetAbilitySystemComponent()->HasMatchingGameplayTag(ReelTags::State_Dead));
                auto* AI = Cast<AReelAIController>(Enemy->GetController());
                Test->TestFalse(TEXT("Death stops behavior tree"), AI->GetBrainComponent()->IsRunning());
            }
            Next(7);
        }
        else if (Stage == 7)
        {
            if (Director->GetAliveCount() != 0 || Director->IsActive()) return false;
            AReelEncounterDirector* Replica = nullptr;
            for (TActorIterator<AReelEncounterDirector> It(Client); It; ++It) Replica = *It;
            if (!Replica || Replica->GetWave() != 1 || Replica->GetAliveCount() != 0) return false;
            Test->TestEqual(TEXT("AI controllers stay on server"), TActorIterator<AReelAIController>(Client) ? 1 : 0, 0);
            ClientPC->StartEncounter();
            Next(8);
        }
        else if (Stage == 8)
        {
            if (Director->GetWave() != 2 || Director->GetAliveCount() != 2) return false;
            Test->AddInfo(TEXT("Stun/death gates, encounter completion and next wave passed over the remote client RPC."));
            GEditor->RequestEndPlayMap();
            Next(99);
        }
        return false;
    }
private:
    void Next(int32 Value) { Stage = Value; PhaseTime = FPlatformTime::Seconds(); }
    double Age() const { return FPlatformTime::Seconds() - PhaseTime; }
    AReelPlayerState* SPS() const { return ServerPC->GetPlayerState<AReelPlayerState>(); }
    FAutomationTestBase* Test;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    TWeakObjectPtr<AReelGASPlayerController> ServerPC, ClientPC;
    TWeakObjectPtr<AReelEncounterDirector> Director;
    TWeakObjectPtr<AReelEnemyCharacter> Melee, Ranged;
    FVector MeleeStart;
    FVector RangedStart;
    float RetreatStartDistance = 0.f;
    int32 Stage = 0;
    double Deadline = 0., PhaseTime = 0.;
    bool bMeleeAttacked = false, bProjectileOnServer = false, bProjectileOnClient = false;
    FString WaitingFor;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelAINetworkTest, "REEL.AI.RemoteEncounter",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelAINetworkTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FReelAINetworkCheck(this));
    return true;
}
#endif
