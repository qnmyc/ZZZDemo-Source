#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/WorldSettings.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Game/ReelGameInstance.h"
#include "PartyCombat/ReelPartyPlayerState.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyActionAbility.h"
#include "PartyCombat/ReelPartyComponent.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "PartyCombat/ReelPartyHitResolver.h"
#include "PartyCombat/ReelFighterAttributeSet.h"
#include "PartyCombat/ReelCombatEffectContext.h"
#include "PartyCombat/ReelPartyEffects.h"
#include "PartyCombat/ReelPartyTags.h"
#include "PartyCombat/ReelDazeComponent.h"
#include "PartyCombat/ReelTrainingEnemy.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelDamageExecution.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Data/ReelPawnData.h"
#include "Data/ReelMeleeData.h"

namespace
{
struct FPartyTestWorld
{
    UWorld* World;
    UReelGameInstance* Instance;
    APlayerController* Controller;
    AReelPartyPlayerState* Player;
    UReelPartyComponent* Party;
    FPartyTestWorld(bool bUseConfiguredAssets = false)
    {
        Instance = NewObject<UReelGameInstance>(GEngine);
        Instance->InitializeStandalone();
        World = Instance->GetWorld();
        World->GetWorldSettings()->bGlobalGravitySet = true;
        World->GetWorldSettings()->GlobalGravityZ = 0.f;
        World->InitializeActorsForPlay(FURL());
        World->BeginPlay();
        World->GetWorldSettings()->NotifyBeginPlay();
        Controller = World->SpawnActor<APlayerController>();
        if (bUseConfiguredAssets)
        {
            // This isolated world has no viewport; the real viewport/input path is covered by PIE tests.
            Controller->SetAsLocalPlayerController();
        }
        FActorSpawnParameters Parameters;
        Parameters.Owner = Controller;
        Player = World->SpawnActor<AReelPartyPlayerState>(Parameters);
        Controller->SetPlayerState(Player);
        Party = Player->GetParty();
        auto* Definition = bUseConfiguredAssets ? LoadObject<UReelPartyDefinition>(nullptr,
            TEXT("/Game/REEL/PartyCombat/ZZZ/DA_ZZZParty.DA_ZZZParty")) : NewObject<UReelPartyDefinition>(Player);
        if (!bUseConfiguredAssets) for (const TCHAR* Id : {TEXT("Ruby"), TEXT("Blake"), TEXT("Yang")})
        {
            auto* Member = NewObject<UReelPartyMemberDefinition>(Definition);
            Member->MemberId = Id;
            Member->PawnClass = AReelPartyCharacter::StaticClass();
            Member->PawnData = NewObject<UReelPawnData>(Member);
            Member->PawnData->CombatData = NewObject<UReelMeleeData>(Member);
            Definition->Members.Add(Member);
        }
        Party->Initialize(Definition);
        Party->SpawnInitial(Controller, FTransform(FVector(0.f, 0.f, 200.f)));
    }
    ~FPartyTestWorld()
    {
        World->EndPlay(EEndPlayReason::Quit);
        Instance->Shutdown();
        GEngine->DestroyWorldContext(World);
        World->DestroyWorld(false);
    }
    void Advance(float Seconds)
    {
        for (int32 Index = 0; Index < FMath::CeilToInt(Seconds / .02f); ++Index)
        {
            // TimerManager gates on the engine frame counter, even in an isolated test world.
            ++GFrameCounter;
            World->Tick(LEVELTICK_All, .02f);
        }
    }
    AReelTrainingEnemy* Enemy(EReelEnemyRank Rank)
    {
        auto* Definition = NewObject<UReelTrainingEnemyDefinition>(Player);
        Definition->Rank = Rank;
        const FTransform Transform(FVector(1000.f, 0.f, 96.f));
        auto* Result = World->SpawnActorDeferred<AReelTrainingEnemy>(AReelTrainingEnemy::StaticClass(), Transform);
        Result->Configure(Definition, 1);
        Result->FinishSpawning(Transform);
        if (!Result->HasActorBegunPlay()) Result->DispatchBeginPlay();
        return Result;
    }
};
FGameplayEffectSpecHandle Damage(UReelAbilitySystemComponent* Source, float Base)
{
    auto Spec = Source->MakeOutgoingSpec(UReelDamageEffect::StaticClass(), 1.f, Source->MakeEffectContext());
    Spec.Data->SetSetByCallerMagnitude(ReelTags::Data_Damage_Base, Base);
    Spec.Data->SetSetByCallerMagnitude(ReelTags::Data_Damage_Scale, 1.f);
    return Spec;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelPartyHeavyGateTest, "REEL.Party.ChainRequiresHeavyHit",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelPartyHeavyGateTest::RunTest(const FString&)
{
    FPartyTestWorld Scope(true);
    if (!TestEqual(TEXT("Configured ZZZ party loaded"),Scope.Party->Members.Num(),3)) return false;
    auto* Member=Scope.Party->Members[0].Get();
    auto* Enemy=Scope.Enemy(EReelEnemyRank::Normal);
    auto* Daze=Enemy->FindComponentByClass<UReelDazeComponent>();
    auto* Action=NewObject<UReelCombatActionData>();
    auto& Step=Action->Steps.AddDefaulted_GetRef();
    Step.bDealsDamage=true; Step.Daze=0.f; Step.bHeavyImpact=true;
    auto Hit=[&](uint32 Id) {return FReelPartyHitResolver::Apply(Member,Action,0,Id,Enemy,Damage(Member->GetASC(),5.f),nullptr,0,0);};
    TestTrue(TEXT("Heavy attack inflicts damage before stun"),Hit(300));
    TestFalse(TEXT("Heavy without stun cannot open chain"),Scope.Party->ChainSession.bSelecting);
    Daze->AddDaze(Member->GetASC(),100.f);
    TestTrue(TEXT("Fixture reached full daze"),Daze->IsStunned());
    TestFalse(TEXT("Full daze alone does not open chain"),Scope.Party->ChainSession.bSelecting);
    Step.bHeavyImpact=false;
    TestTrue(TEXT("Light attack still inflicts damage on stunned enemy"),Hit(301));
    TestFalse(TEXT("Light attack on full daze cannot open chain"),Scope.Party->ChainSession.bSelecting);
    Step.bHeavyImpact=true;
    auto& SourceHit=Step.HitEvents.AddDefaulted_GetRef();
    SourceHit.bHeavyImpact=true;
    TestTrue(TEXT("Source IsHeavyAttack hit inflicts damage"),Hit(302));
    TestTrue(TEXT("Heavy attack on full daze opens real chain selection"),Scope.Party->ChainSession.bSelecting);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelPartyLifecycleTest, "REEL.Party.MemberLifecycleAndSources",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelPartyLifecycleTest::RunTest(const FString& Parameters)
{
    FPartyTestWorld Scope;
    TestEqual(TEXT("Three persistent member providers"), Scope.Party->Members.Num(), 3);
    auto* Ruby = Scope.Party->Members[0].Get();
    auto* Blake = Scope.Party->Members[1].Get();
    if (!TestNotNull(TEXT("Initial pawn possessed"), Scope.Controller->GetPawn().Get())) return false;
    Ruby->AddResources(40.f, 3000.f);
    Blake->AddResources(12.f, 700.f);
    Ruby->GetASC()->SetNumericAttributeBase(UReelAttributeSet::GetCurrentHealthAttribute(), 750.f);
    const auto StoredShot = Damage(Ruby->GetASC(), 10.f);
    TestTrue(TEXT("GAS Owner is PlayerState"), Ruby->GetASC()->GetOwnerActor() == Scope.Player);
    TestTrue(TEXT("Attribute outer resolves fixed member ASC"), Ruby->GetAttributes()->GetOwningAbilitySystemComponent() == Ruby->GetASC());
    TestTrue(TEXT("Switch succeeds"), Scope.Party->SwitchTo(1, EReelPartySwitchReason::Normal));
    TestTrue(TEXT("Player interface routes active member"), Scope.Player->GetAbilitySystemComponent() == Blake->GetASC());
    TestTrue(TEXT("Retired Ruby retains logical owner"), Ruby->GetASC()->GetOwnerActor() == Scope.Player);
    TestNull(TEXT("Retired Ruby clears avatar"), Ruby->GetASC()->GetAvatarActor());
    TestEqual(TEXT("Ruby keeps independent HP"), Ruby->GetAttributes()->GetCurrentHealth(), 750.f);
    TestEqual(TEXT("Blake keeps independent energy"), Blake->GetResources()->GetEnergy(), 12.f);
    TestEqual(TEXT("Ruby keeps independent ultimate"), Ruby->GetResources()->GetDecibels(), 3000.f);
    TestTrue(TEXT("Stored shot still has Ruby ASC"), StoredShot.Data->GetContext().GetOriginalInstigatorAbilitySystemComponent() == Ruby->GetASC());
    auto* Enemy = Scope.Enemy(EReelEnemyRank::Normal);
    Ruby->GetASC()->ApplyGameplayEffectSpecToTarget(*StoredShot.Data.Get(), Enemy->GetAbilitySystemComponent());
    TestEqual(TEXT("Shot after retirement uses captured Ruby attack"), Enemy->GetAbilitySystemComponent()->GetNumericAttribute(UReelAttributeSet::GetCurrentHealthAttribute()), 970.f);
    TestTrue(TEXT("Return to Ruby succeeds"), Scope.Party->SwitchTo(0, EReelPartySwitchReason::Normal));
    TestEqual(TEXT("Re-entry does not restore health"), Ruby->GetAttributes()->GetCurrentHealth(), 750.f);
    TestEqual(TEXT("Ordinary switches do not consume assists"), Scope.Party->AssistPoints, 6);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelPartyContextTest, "REEL.Party.ContextAndBackgroundEffects",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelPartyContextTest::RunTest(const FString& Parameters)
{
    FPartyTestWorld Scope;
    auto* Ruby = Scope.Party->Members[0].Get();
    auto Context = Ruby->GetASC()->MakeEffectContext();
    if (!TestTrue(TEXT("Custom context allocated"), Context.Get()->GetScriptStruct() == FReelCombatEffectContext::StaticStruct())) return false;
    auto* CombatContext = static_cast<FReelCombatEffectContext*>(Context.Get());
    CombatContext->ActionInstance = 77;
    CombatContext->HitId = 2;
    Context.AddHitResult(FHitResult(), true);
    auto Copy = Context.Duplicate();
    TestEqual(TEXT("Derived fields survive copy"), static_cast<FReelCombatEffectContext*>(Copy.Get())->ActionInstance, uint32(77));
    TestTrue(TEXT("HitResult is deeply copied"), Copy.GetHitResult() != Context.GetHitResult());
    auto Effect = Ruby->GetASC()->MakeOutgoingSpec(UReelPartyTimedEffect::StaticClass(), 1.f, Context);
    Effect.Data->SetSetByCallerMagnitude(ReelPartyTags::Data_Duration, .5f);
    Effect.Data->DynamicGrantedTags.AddTag(ReelPartyTags::CooldownTag(0));
    Ruby->GetASC()->ApplyGameplayEffectSpecToSelf(*Effect.Data.Get());
    Scope.Party->SwitchTo(1, EReelPartySwitchReason::Normal);
    TestTrue(TEXT("Cooldown remains during retirement"), Ruby->GetASC()->HasMatchingGameplayTag(ReelPartyTags::CooldownTag(0)));
    Scope.Advance(.7f);
    TestFalse(TEXT("Off-field cooldown expires"), Ruby->GetASC()->HasMatchingGameplayTag(ReelPartyTags::CooldownTag(0)));
    Ruby->AddResources(5.f, 30.f);
    TestEqual(TEXT("Off-field attribute callback remains on Ruby"), Ruby->GetResources()->GetEnergy(), 5.f);
    TestEqual(TEXT("Active Blake is unaffected"), Scope.Party->Members[1]->GetResources()->GetEnergy(), 0.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelPartyChainTest, "REEL.Party.DazeChainBudget",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelPartyChainTest::RunTest(const FString& Parameters)
{
    FPartyTestWorld Scope;
    auto* Ruby = Scope.Party->Members[0].Get();
    for (int32 Rank = 0; Rank < 3; ++Rank)
    {
        auto* Enemy = Scope.Enemy(static_cast<EReelEnemyRank>(Rank));
        auto* Daze = Enemy->FindComponentByClass<UReelDazeComponent>();
        Daze->AddDaze(Ruby->GetASC(), 100.f);
        TestTrue(TEXT("Daze threshold starts a stun cycle"), Daze->IsStunned());
        TestTrue(TEXT("Party claims target cycle"), Daze->TryReserve(Scope.Party, Ruby, 1));
        for (int32 Index = 0; Index < Rank + 1; ++Index)
            TestTrue(TEXT("Each permitted step consumes once"), Daze->ConsumeStep(Scope.Party->Members[Index], 3));
        TestFalse(TEXT("No step beyond enemy category limit"), Daze->ConsumeStep(Scope.Party->Members[2], 3));
        TestFalse(TEXT("Same member cannot consume twice"), Daze->ConsumeStep(Ruby, 3));
        Daze->Release(Scope.Party);
        TestTrue(TEXT("End of chain preserves stun"), Daze->IsStunned());
        TestEqual(TEXT("Two-member policy is one step"), Daze->GetLimit(2), 1);
        TestEqual(TEXT("Solo cannot chain"), Daze->GetLimit(1), 0);
        Enemy->Destroy();
    }
    {
        auto* Boss = Scope.Enemy(EReelEnemyRank::Boss);
        auto* Cycle = Boss->FindComponentByClass<UReelDazeComponent>();
        auto* Second = Scope.Party->Members[1].Get();
        auto* Third = Scope.Party->Members[2].Get();
        Cycle->AddDaze(Ruby->GetASC(), 100.f);
        TestTrue(TEXT("Reserve three-step cycle"), Cycle->TryReserve(Scope.Party, Third, 6));
        TestTrue(TEXT("First pick"), Cycle->ConsumeStep(Ruby, 3));
        TestFalse(TEXT("No consecutive repeat"), Cycle->CanUseMember(Ruby, 3));
        TestTrue(TEXT("Second pick"), Cycle->ConsumeStep(Second, 3));
        TestTrue(TEXT("Unused reserve can finish"), Cycle->CanUseMember(Third, 3));
        TestFalse(TEXT("Second pick cannot repeat immediately"), Cycle->CanUseMember(Second, 3));
        TestFalse(TEXT("Losing a member still enforces the smaller limit"), Cycle->CanUseMember(Ruby, 2));
        TestTrue(TEXT("First reserve can finish A-B-A"), Cycle->ConsumeStep(Ruby, 3));
        TestFalse(TEXT("No fourth pick after A-B-A"), Cycle->ConsumeStep(Third, 3));
        Cycle->Release(Scope.Party);
        Boss->Destroy();
    }
    auto* Enemy = Scope.Enemy(EReelEnemyRank::Boss);
    auto* Daze = Enemy->FindComponentByClass<UReelDazeComponent>();
    Daze->AddDaze(Ruby->GetASC(), 100.f);
    Daze->TryReserve(Scope.Party, Ruby, 7);
    Daze->ConsumeStep(Ruby, 3);
    Daze->Release(Scope.Party);
    TestFalse(TEXT("Cancelled trigger instance cannot reopen"), Daze->TryReserve(Scope.Party, Ruby, 7));
    TestTrue(TEXT("Fresh attack may use remaining cycle quota"), Daze->TryReserve(Scope.Party, Ruby, 8));
    TestEqual(TEXT("Reopening does not reset consumed steps"), Daze->UsedSteps, 1);
    TestTrue(TEXT("A new chain may select a member from the cancelled chain"), Daze->CanUseMember(Ruby, 3));
    TestTrue(TEXT("Reused member consumes the remaining stun budget"), Daze->ConsumeStep(Ruby, 3));
    TestFalse(TEXT("Member cannot repeat inside this new uninterrupted chain"), Daze->CanUseMember(Ruby, 3));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelPassiveResetTest, "REEL.Party.PassiveEnemyReset",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelPassiveResetTest::RunTest(const FString& Parameters)
{
    FPartyTestWorld Scope;
    const FTransform Origin(FVector(600.f, 300.f, 96.f));
    auto* Spawner = Scope.World->SpawnActorDeferred<AReelTrainingEnemySpawner>(AReelTrainingEnemySpawner::StaticClass(), Origin);
    Spawner->Definition = NewObject<UReelTrainingEnemyDefinition>(Spawner);
    Spawner->ResetSeconds = .1f;
    Spawner->FinishSpawning(Origin);
    if (!Spawner->HasActorBegunPlay()) Spawner->DispatchBeginPlay();
    auto* First = Spawner->CurrentEnemy.Get();
    if (!TestNotNull(TEXT("Spawn point creates target"), First)) return false;
    TestNull(TEXT("Passive target has no AI controller"), First->GetController());
    TestFalse(TEXT("Manual training attacks are disabled"), First->AllowsTrainingCommands());
    TestFalse(TEXT("Training kills do not grant rewards"), First->GrantsCombatRewards());
    TestEqual(TEXT("No attack abilities granted"), First->GetAbilitySystemComponent()->GetActivatableAbilities().Num(), 0);
    TestEqual(TEXT("Movement disabled"), First->GetCharacterMovement()->MovementMode, MOVE_None);
    auto* Source = Scope.Party->Members[0]->GetASC();
    auto Lethal = Damage(Source, 5000.f);
    Source->ApplyGameplayEffectSpecToTarget(*Lethal.Data.Get(), First->GetAbilitySystemComponent());
    Source->ApplyGameplayEffectSpecToTarget(*Lethal.Data.Get(), First->GetAbilitySystemComponent());
    Scope.Advance(.25f);
    auto* Second = Spawner->CurrentEnemy.Get();
    if (!TestNotNull(TEXT("Replacement target exists"), Second)) return false;
    TestTrue(TEXT("Replacement is a distinct actor"), First != Second);
    TestEqual(TEXT("Repeated lethal events schedule one reset"), Spawner->Generation, 2);
    TestTrue(TEXT("Respawns at initial point"), Second->GetActorLocation().Equals(Origin.GetLocation(), .1f));
    TestEqual(TEXT("Replacement starts full health"), Second->GetAbilitySystemComponent()->GetNumericAttribute(UReelAttributeSet::GetCurrentHealthAttribute()), 1000.f);
    TestFalse(TEXT("Dead tag not carried over"), Second->GetAbilitySystemComponent()->HasMatchingGameplayTag(ReelTags::State_Dead));
    TestEqual(TEXT("Daze reset"), Second->GetAbilitySystemComponent()->GetNumericAttribute(UReelDazeAttributeSet::GetDazeAttribute()), 0.f);
    Source->ApplyGameplayEffectSpecToTarget(*Lethal.Data.Get(), Second->GetAbilitySystemComponent());
    Scope.Advance(.25f);
    TestEqual(TEXT("Repeated cycles remain functional"), Spawner->Generation, 3);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelPartyActionFlowTest, "REEL.Party.ConfiguredActionAndAssistFlow",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelPartyActionFlowTest::RunTest(const FString& Parameters)
{
    FPartyTestWorld Scope(true);
    if (!TestEqual(TEXT("Configured member count"), Scope.Party->Members.Num(), 3)) return false;
    auto* Ruby = Scope.Party->Members[0].Get();
    auto* Blake = Scope.Party->Members[1].Get();
    auto* Yang = Scope.Party->Members[2].Get();
    auto* Enemy = Scope.Enemy(EReelEnemyRank::Boss);
    auto* Daze = Enemy->FindComponentByClass<UReelDazeComponent>();
    TestFalse(TEXT("Q requires personal resource"), Ruby->ActivateAction(EReelPartyAction::Ultimate));
    TestFalse(TEXT("Entry cannot be requested as a normal ability"), Ruby->ActivateAction(EReelPartyAction::DefensiveAssist));
    TestTrue(TEXT("Configured normal attack starts"), Ruby->ActivateAction(EReelPartyAction::Basic));
    TWeakObjectPtr<AReelPartyCharacter> OldPawn = Ruby->Avatar;
    TestTrue(TEXT("Switch during attack"), Scope.Party->SwitchTo(1, EReelPartySwitchReason::Normal));
    TestTrue(TEXT("Old pawn continues action after handoff"), OldPawn.IsValid() && Ruby->Presence == EReelMemberPresence::Outgoing);
    Scope.Advance(3.f);
    TestFalse(TEXT("Old actor retires after montage"), OldPawn.IsValid());
    TestNull(TEXT("Old ASC no longer references retired pawn"), Ruby->GetASC()->GetAvatarActor());
    TestTrue(TEXT("Perfect opportunity opens"), Scope.Party->OpenAssistOpportunity(Enemy, 1, 2.f, true, true, 2));
    const uint32 Opportunity = Scope.Party->AssistOpportunity.Id;
    TestFalse(TEXT("Wrong opportunity cannot spend"), Scope.Party->SwitchTo(2, EReelPartySwitchReason::PerfectAssist, Opportunity + 1));
    TestEqual(TEXT("Rejected assist retains points"), Scope.Party->AssistPoints, 6);
    TestTrue(TEXT("Defensive assist commits"), Scope.Party->SwitchTo(2, EReelPartySwitchReason::PerfectAssist, Opportunity));
    TestEqual(TEXT("Cost charged once"), Scope.Party->AssistPoints, 4);
    TestEqual(TEXT("Parry adds configured daze"), Enemy->GetAbilitySystemComponent()->GetNumericAttribute(UReelDazeAttributeSet::GetDazeAttribute()), 35.f);
    Scope.Advance(1.2f);
    TestTrue(TEXT("Assist opens followup"), Yang->HasFollowUp());
    Scope.Party->OpenAssistOpportunity(Enemy, 2, 2.f, true, false, 1);
    TestTrue(TEXT("Evasive assist accepts non-parryable attack"), Scope.Party->SwitchTo(1, EReelPartySwitchReason::PerfectAssist, Scope.Party->AssistOpportunity.Id));
    TestEqual(TEXT("Extreme vision affects attacker"), Enemy->CustomTimeDilation, .2f);
    Scope.Advance(2.f);
    TestEqual(TEXT("Extreme vision restores prior speed"), Enemy->CustomTimeDilation, 1.f);
    if (!TestTrue(TEXT("Return to Ruby"), Scope.Party->SwitchTo(0, EReelPartySwitchReason::Normal))) return false;
    Ruby->AddResources(100.f, 3000.f);
    TestTrue(TEXT("E plus starts with sufficient energy"), Ruby->ActivateAction(EReelPartyAction::SpecialEX));
    TestEqual(TEXT("E plus charges personal energy"), Ruby->GetResources()->GetEnergy(), 60.f);
    Ruby->GetASC()->CancelAllAbilities();
    TestTrue(TEXT("Q starts at threshold"), Ruby->ActivateAction(EReelPartyAction::Ultimate));
    TestEqual(TEXT("Q spends only Ruby meter"), Ruby->GetResources()->GetDecibels(), 0.f);
    TestEqual(TEXT("Blake meter unaffected"), Blake->GetResources()->GetDecibels(), 0.f);
    Ruby->GetASC()->CancelAllAbilities();
    Scope.Advance(.2f);
    // This isolated fixture has no floor. Restore a grounded stand-in for the ground-dodge scenario.
    Ruby->Avatar->GetCharacterMovement()->DisableMovement();
    TestTrue(TEXT("Dodge starts"), Ruby->ActivateAction(EReelPartyAction::Dodge));
    if (auto* Action = Ruby->Avatar ? Ruby->Avatar->GetAction() : nullptr)
    {
        TestTrue(TEXT("Fresh attack in perfect window qualifies"), Action->ResolvePerfectDodge(Enemy, 11));
        TestFalse(TEXT("Same attack cannot qualify twice"), Action->ResolvePerfectDodge(Enemy, 11));
        Scope.Advance(.2f);
        TestFalse(TEXT("Late attack is outside perfect window"), Action->ResolvePerfectDodge(Enemy, 12));
    }
    TestTrue(TEXT("Perfect dodge grants counter opportunity"), Ruby->HasDodgeCounter());
    Ruby->GetASC()->CancelAllAbilities();
    Daze->AddDaze(Ruby->GetASC(), 100.f);
    TestTrue(TEXT("Chain opens on stunned target"), Scope.Party->TryStartChain(Daze, Ruby, 99));
    TestTrue(TEXT("Chain entry activates through coordinator"), Scope.Party->SwitchTo(2, EReelPartySwitchReason::Chain));
    TestEqual(TEXT("Chain commits one target step"), Daze->UsedSteps, 1);
    Yang->GetASC()->CancelAllAbilities();
    TestFalse(TEXT("Interrupted chain closes selection"), Scope.Party->ChainSession.bSelecting || Scope.Party->ChainSession.bExecuting);
    TestEqual(TEXT("Interrupted action retains used quota"), Daze->UsedSteps, 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelQuickAssistProvenanceTest, "REEL.Party.QuickAssistHitProvenance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelQuickAssistProvenanceTest::RunTest(const FString& Parameters)
{
    FPartyTestWorld Scope;
    auto* Member = Scope.Party->GetCurrentMember();
    auto* Enemy = Scope.Enemy(EReelEnemyRank::Normal);
    auto* Source = Cast<UReelAbilitySystemComponent>(Enemy->GetAbilitySystemComponent());
    auto Ordinary = Damage(Source, 1.f);
    Source->ApplyGameplayEffectSpecToTarget(*Ordinary.Data.Get(), Member->GetASC());
    TestEqual(TEXT("Ordinary damage does not open quick assist"), Scope.Party->AssistOpportunity.Id, uint32(0));
    auto Qualifying = Damage(Source, 1.f);
    auto* Context = static_cast<FReelCombatEffectContext*>(Qualifying.Data->GetContext().Get());
    Context->bOpensQuickAssist = true;
    Context->ActionInstance = 42;
    Source->ApplyGameplayEffectSpecToTarget(*Qualifying.Data.Get(), Member->GetASC());
    TestTrue(TEXT("Qualifying hit opens quick assist"), Scope.Party->AssistOpportunity.Id != 0);
    TestFalse(TEXT("Quick assist is not a perfect assist"), Scope.Party->AssistOpportunity.bPerfect);
    TestEqual(TEXT("Opportunity retains attacker provenance"), Scope.Party->AssistOpportunity.AttackId, uint32(42));
    Scope.Advance(1.6f);
    TestEqual(TEXT("Opportunity expires"), Scope.Party->AssistOpportunity.Id, uint32(0));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelPartyGroundInputTest, "ZZZDemo.Party.GroundOnlyInput",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelPartyGroundInputTest::RunTest(const FString& Parameters)
{
    for (int32 Index = 0; Index < 3; ++Index)
    {
        FPartyTestWorld Scope(true);
        if (Index) Scope.Party->SwitchTo(Index, EReelPartySwitchReason::Normal);
        auto* Member = Scope.Party->GetCurrentMember();
        auto* Pawn = Member->Avatar.Get();
        auto* Movement = Pawn->GetCharacterMovement();
        TestFalse(TEXT("Player jump is unavailable"), Pawn->CanJump());
        Movement->SetMovementMode(MOVE_Falling);
        TestFalse(TEXT("Airborne basic attack is unavailable"), Member->ActivateAction(EReelPartyAction::Basic));
        TestNull(TEXT("Rejected input leaves no action running"), Pawn->GetAction());
        Pawn->Landed(FHitResult());
        TestNull(TEXT("Landing cannot manufacture a basic attack"), Pawn->GetAction());
    }
    return true;
}
#endif
