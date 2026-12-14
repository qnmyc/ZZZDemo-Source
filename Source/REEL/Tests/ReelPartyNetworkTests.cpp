#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UObject/StrongObjectPtr.h"
#include "GameFramework/PlayerController.h"
#include "PartyCombat/ReelPartyPlayerState.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyActionAbility.h"
#include "PartyCombat/ReelPartyComponent.h"
#include "PartyCombat/ReelPartyTags.h"
#include "PartyCombat/ReelFighterAttributeSet.h"
#include "PartyCombat/ReelTrainingEnemy.h"
#include "PartyCombat/ReelDazeComponent.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "AI/ReelRWBYAIController.h"
#include "BrainComponent.h"

/** Real remote-owner RPC / GAS test, following the existing Lyra-adapted REEL PIE harness. */
class FReelPartyNetworkCheck : public IAutomationLatentCommand
{
public:
    FReelPartyNetworkCheck(FAutomationTestBase* InTest, bool bInDedicated) : Test(InTest), bDedicated(bInDedicated) {}
    virtual bool Update() override
    {
        if (Stage == 0)
        {
            if (GEditor->PlayWorld) { Test->AddError(TEXT("Stop PIE before party network test.")); return true; }
            Settings.Reset(NewObject<ULevelEditorPlaySettings>(GetTransientPackage(), NAME_None, RF_Transient, GetMutableDefault<ULevelEditorPlaySettings>()));
            Settings->SetPlayNetMode(bDedicated ? PIE_Client : PIE_ListenServer);
            Settings->SetRunUnderOneProcess(true);
            Settings->SetPlayNumberOfClients(2);
            Settings->SetClientWindowSize(FIntPoint(640, 360));
            FRequestPlaySessionParams Params;
            Params.EditorPlaySettings = Settings.Get();
            Params.GlobalMapOverride = TEXT("/Game/REEL/Maps/PartyCombatYard");
            Params.bAllowOnlineSubsystem = false;
            GEditor->RequestPlaySession(Params);
            Deadline = FPlatformTime::Seconds() + 60.;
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
        if (Stage == 99) return !Server && !Client;
        if (FPlatformTime::Seconds() > Deadline)
        {
            Test->AddError(FString::Printf(TEXT("Party network timeout at stage %d"), Stage));
            Finish();
            return false;
        }
        if (!Server || !Client) return false;
        if (!bIsolatedFromSceneAI)
        {
            // This fixture checks party RPC/resource invariants, not enemy combat.
            // The live map now contains active AI; stop only this PIE world's brains.
            for (TActorIterator<AReelRWBYAIController> It(Server); It; ++It)
            {
                It->StopMovement();
                if (auto* Brain = It->GetBrainComponent()) Brain->StopLogic(TEXT("Isolated party network fixture"));
            }
            bIsolatedFromSceneAI = true;
        }
        if (Stage == 1)
        {
            for (TActorIterator<APlayerController> It(Client); It; ++It)
                if (It->IsLocalController()) ClientPC = *It;
            if (!ClientPC.IsValid()) return false;
            auto* CPS = ClientPC->GetPlayerState<AReelPartyPlayerState>();
            if (!CPS) return false;
            for (TActorIterator<APlayerController> It(Server); It; ++It)
                if (const auto* SPS = It->GetPlayerState<AReelPartyPlayerState>(); SPS && SPS->GetPlayerId() == CPS->GetPlayerId()) ServerPC = *It;
            if (!ServerPC.IsValid() || CPS->GetParty()->Members.Num() != 3 || !ClientPC->GetPawn()) return false;
            CP = CPS->GetParty();
            SP = ServerPC->GetPlayerState<AReelPartyPlayerState>()->GetParty();
            for (const AReelPartyMemberState* Member : CP->Members)
            {
                if (!Member || !Member->Definition) return false;
                int32 ExpectedAbilities = 1; // Persistent camera entry/retreat ability.
                for (const auto& Action : Member->Definition->Actions) if (Action) ++ExpectedAbilities;
                if (Member->GetASC()->GetActivatableAbilities().Num() != ExpectedAbilities) return false;
            }
            if (!CP->GetCurrentMember()->Avatar || !CP->GetCurrentMember()->Avatar->GetMesh()->GetAnimInstance()) return false;
            auto* Ruby = SP->Members[0].Get();
            Ruby->AddResources(41.f, 3000.f);
            Ruby->GetASC()->SetNumericAttributeBase(UReelAttributeSet::GetCurrentHealthAttribute(), 753.f);
            Target = Server->SpawnActor<AReelTrainingEnemy>(FVector(30000.f, 0.f, 96.f), FRotator::ZeroRotator);
            // Synthetic attacker is outside combat range but its opportunity must resolve on clients.
            Target->bAlwaysRelevant = true;
            Target->FindComponentByClass<UReelDazeComponent>()->Initialize(Target->GetAbilitySystemComponent(), EReelEnemyRank::Boss);
            Test->TestEqual(TEXT("Three distinct replicated ASC providers"), CP->Members.Num(), 3);
            for (const AReelPartyMemberState* Member : CP->Members)
                Test->TestTrue(TEXT("Remote GAS logical owner is the owning player state"), Member->GetASC()->GetOwnerActor() == CPS);
            auto* InputASC = CP->GetCurrentMember()->GetASC();
            InputASC->InputTagPressed(ReelPartyTags::ActionTag(static_cast<uint8>(EReelPartyAction::Basic)));
            InputASC->InputTagReleased(ReelPartyTags::ActionTag(static_cast<uint8>(EReelPartyAction::Basic)));
            Stage = 2;
        }
        else if (Stage == 2)
        {
            auto* Ruby = SP->Members[0].Get();
            if (!Ruby->Avatar || !Ruby->Avatar->GetAction()) return false;
            Test->TestTrue(TEXT("Remote predicted input activated server ability"), Ruby->Avatar->GetAction()->IsActive());
            OldPawn = Ruby->Avatar;
            CP->RequestSwitch(1);
            Stage = 3;
        }
        else if (Stage == 3)
        {
            if (SP->CurrentIndex != 1 || CP->CurrentIndex != 1 || CP->GetCurrentMember()->Avatar != ClientPC->GetPawn()) return false;
            if (OldPawn.IsValid()) return false;
            auto* Ruby = CP->Members[0].Get();
            if (Ruby->GetResources()->GetEnergy() != 41.f || Ruby->GetAttributes()->GetCurrentHealth() != 753.f) return false;
            Test->TestEqual(TEXT("Remote off-field Q remains independent"), Ruby->GetResources()->GetDecibels(), 3000.f);
            Test->TestNull(TEXT("Remote retired ASC drops avatar"), Ruby->GetASC()->GetAvatarActor());
            SP->OpenAssistOpportunity(Target.Get(), 71, 5.f, true, true, 2);
            Stage = 4;
        }
        else if (Stage == 4)
        {
            if (CP->AssistOpportunity.Id != SP->AssistOpportunity.Id || !CP->AssistOpportunity.Source) return false;
            CP->RequestSwitch(1);
            Stage = 5;
        }
        else if (Stage == 5)
        {
            if (SP->CurrentIndex != 2 || CP->CurrentIndex != 2 || CP->AssistPoints != 4) return false;
            auto* Pawn = CP->GetCurrentMember()->Avatar.Get();
            if (Pawn && Pawn->GetAction()) bSawRemoteAssist = Pawn->GetAction()->GetKind() == EReelPartyAction::DefensiveAssist || bSawRemoteAssist;
            if (!SP->GetCurrentMember()->HasFollowUp()) return false;
            Test->TestTrue(TEXT("Server-initiated assist also runs on remote owning client"), bSawRemoteAssist);
            Test->TestEqual(TEXT("Assist charges exactly once on server"), SP->AssistPoints, 4);
            auto* Daze = Target->FindComponentByClass<UReelDazeComponent>();
            Test->TestEqual(TEXT("Server parry applies daze"), Target->GetAbilitySystemComponent()->GetNumericAttribute(UReelDazeAttributeSet::GetDazeAttribute()), 35.f);
            Daze->AddDaze(SP->GetCurrentMember()->GetASC(), 100.f);
            Test->TestTrue(TEXT("Server creates chain selection"), SP->TryStartChain(Daze, SP->GetCurrentMember(), 72));
            Stage = 6;
        }
        else if (Stage == 6)
        {
            if (!CP->ChainSession.bSelecting || CP->GetChainCandidates().IsEmpty()) return false;
            CP->RequestSwitch(1);
            Stage = 7;
        }
        else if (Stage == 7)
        {
            if (SP->CurrentIndex != 0 || !SP->ChainSession.bExecuting || CP->CurrentIndex != 0) return false;
            Test->TestEqual(TEXT("Remote chain consumes shared target budget once"), Target->FindComponentByClass<UReelDazeComponent>()->UsedSteps, 1);
            Test->TestEqual(TEXT("Chain preserves Ruby health"), SP->GetCurrentMember()->GetAttributes()->GetCurrentHealth(), 753.f);
            Stage = 8;
        }
        else if (Stage == 8)
        {
            if (!SP->ChainSession.bSelecting || !CP->ChainSession.bSelecting) return false;
            CP->RequestCancelChain();
            Stage = 9;
        }
        else if (Stage == 9)
        {
            if (SP->ChainSession.bSelecting || CP->ChainSession.bSelecting) return false;
            Test->TestEqual(TEXT("Completed chain restores one support point"), SP->AssistPoints, 5);
            Test->TestEqual(TEXT("Cancel does not replenish target budget"), Target->FindComponentByClass<UReelDazeComponent>()->UsedSteps, 1);
            for (TActorIterator<AReelTrainingEnemy> It(Server); It; ++It)
            {
                if (!It->IsPassiveTraining()) continue;
                Test->TestNull(TEXT("Passive training targets have no AI controller"), It->GetController());
                Test->TestEqual(TEXT("Passive target movement stays disabled"), It->GetCharacterMovement()->MovementMode, MOVE_None);
            }
            auto* Pawn = CP->GetCurrentMember()->Avatar.Get();
            auto* AuthorityPawn = SP->GetCurrentMember()->Avatar.Get();
            if (!Pawn || !AuthorityPawn || Pawn->GetAction()) return false;
            Test->TestFalse(TEXT("Owning client has no player jump"), Pawn->CanJump());
            Test->TestFalse(TEXT("Server has no player jump"), AuthorityPawn->CanJump());
            Finish();
        }
        return false;
    }
private:
    void Finish() { GEditor->RequestEndPlayMap(); Stage = 99; }
    FAutomationTestBase* Test;
    bool bDedicated = false;
    bool bSawRemoteAssist = false;
    bool bIsolatedFromSceneAI = false;
    int32 Stage = 0;
    double Deadline = 0.;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    TWeakObjectPtr<APlayerController> ServerPC, ClientPC;
    TWeakObjectPtr<UReelPartyComponent> SP, CP;
    TWeakObjectPtr<AReelPartyCharacter> OldPawn;
    TWeakObjectPtr<AReelTrainingEnemy> Target;
};
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelPartyListenTest, "REEL.Party.Network.ListenServer", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelPartyListenTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FReelPartyNetworkCheck(this, false));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelPartyDedicatedTest, "REEL.Party.Network.DedicatedServer", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelPartyDedicatedTest::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(FReelPartyNetworkCheck(this, true));
    return true;
}
#endif
