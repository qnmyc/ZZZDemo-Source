#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UObject/StrongObjectPtr.h"
#include "Player/ReelGASPlayerController.h"
#include "Player/ReelPlayerState.h"
#include "Player/ReelGASCharacter.h"
#include "Character/ReelEnemyCharacter.h"
#include "Combat/ReelCombatComponent.h"
#include "Combat/ReelTargetingComponent.h"
#include "Equipment/ReelEquipmentComponent.h"
#include "Data/ReelWeaponDefinition.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "AbilitySystem/ReelDamageExecution.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "MotionWarpingComponent.h"
class FStage67Network : public IAutomationLatentCommand
{
public:
    explicit FStage67Network(FAutomationTestBase* T):Test(T){}
    virtual bool Update() override
    {
        if(Stage==0)
        {
            if(GEditor->PlayWorld){Test->AddError(TEXT("Stop PIE first."));return true;}
            Settings.Reset(NewObject<ULevelEditorPlaySettings>(GetTransientPackage(),NAME_None,RF_Transient,GetMutableDefault<ULevelEditorPlaySettings>()));
            Settings->SetPlayNetMode(PIE_ListenServer); Settings->SetRunUnderOneProcess(true); Settings->SetPlayNumberOfClients(2);
            Settings->SetClientWindowSize(FIntPoint(640,360));
            FRequestPlaySessionParams P; P.EditorPlaySettings=Settings.Get(); P.GlobalMapOverride=TEXT("/Game/ThirdPerson/Lvl_ThirdPerson"); P.bAllowOnlineSubsystem=false;
            GEditor->RequestPlaySession(P); Deadline=FPlatformTime::Seconds()+45.; Next(1); return false;
        }
        UWorld* Server=nullptr; UWorld* Client=nullptr;
        for(const auto& C:GEngine->GetWorldContexts()) if(C.WorldType==EWorldType::PIE && C.World())
        { if(C.World()->GetNetMode()==NM_ListenServer)Server=C.World(); if(C.World()->GetNetMode()==NM_Client)Client=C.World(); }
        if(Stage==99)return !Server&&!Client;
        if(FPlatformTime::Seconds()>Deadline)
        { Test->AddError(FString::Printf(TEXT("Stage67 timed out at stage %d"),Stage)); GEditor->RequestEndPlayMap();return true; }
        if(!Server||!Client)return false;
        if(Stage==1)
        {
            for(TActorIterator<AReelGASPlayerController>I(Server);I;++I)if(!I->IsLocalController())SPC=*I;
            for(TActorIterator<AReelGASPlayerController>I(Client);I;++I)if(I->IsLocalController())CPC=*I;
            if(!SPC.IsValid()||!CPC.IsValid()||!SPS()||!CPS()||!CPS()->GetPawn()||CPS()->GetReelASC()->GetActivatableAbilities().Num()<6||!SE()->GetDefinition())return false;
            Persistent=SPS()->GetReelASC();
            if(SE()->GetDefinition()->WeaponId!=TEXT("Axe") || !CE()->GetDefinition() || CE()->GetDefinition()->WeaponId!=TEXT("Axe"))
            { CPC->SelectWeapon(0); return false; }
            auto* Character=Cast<ACharacter>(SPC->GetPawn());
            Character->SetActorLocationAndRotation(Character->GetActorLocation()+FVector(0,0,3000),FRotator::ZeroRotator,false,nullptr,ETeleportType::TeleportPhysics);
            Character->GetCharacterMovement()->SetMovementMode(MOVE_Flying);
            SPC->SetControlRotation(FRotator::ZeroRotator); CPC->SetControlRotation(FRotator::ZeroRotator);
            Target=SpawnTarget(Server,Character->GetActorLocation()+FVector(100,0,0));
            auto* T=Target->GetAbilitySystemComponent(); T->SetNumericAttributeBase(UReelAttributeSet::GetMaxHealthAttribute(),5000);
            T->SetNumericAttributeBase(UReelAttributeSet::GetCurrentHealthAttribute(),5000); Next(2);
        }
        else if(Stage==2)
        {
            if(!Replica(Client,Target.Get())||FVector::Dist(CPC->GetPawn()->GetActorLocation(),SPC->GetPawn()->GetActorLocation())>10)return false;
            Press(ReelTags::Input_Attack_Light); Next(3);
        }
        else if(Stage==3 && Age()>.35)
        { Press(ReelTags::Input_Attack_Light); Next(4); }
        else if(Stage==4)
        { if(SC()->GetActiveComboIndex()<1)return false; Next(5); }
        else if(Stage==5 && Age()>.35)
        { Press(ReelTags::Input_Attack_Light); Next(6); }
        else if(Stage==6)
        { if(SC()->GetActiveComboIndex()<2)return false; Next(7); }
        else if(Stage==7)
        {
            if(SC()->IsAttackActive()||CPS()->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Attacking))return false;
            Test->TestTrue(TEXT("Buffered three-step combo damages target"),TargetHealth()<4940.f);
            Test->TestFalse(TEXT("Combo cleans hit window"),SC()->IsHitWindowOpen());
            HealthBefore=TargetHealth(); Press(ReelTags::Input_Attack_Heavy); Next(8);
        }
        else if(Stage==8 && Age()>1.9)
        {
            Test->TestFalse(TEXT("Heavy ends"),SC()->IsAttackActive());
            Test->TestTrue(TEXT("Heavy stronger than one light hit"),HealthBefore-TargetHealth()>30.f);
            CPC->SelectWeapon(1); Next(9);
        }
        else if(Stage==9)
        {
            if(!SE()->GetDefinition()||SE()->GetDefinition()->WeaponId!=TEXT("Spear")||!CE()->GetDefinition()||CE()->GetDefinition()->WeaponId!=TEXT("Spear"))return false;
            Test->TestEqual(TEXT("One granted weapon ability"),SpecialCount(Persistent.Get()),1);
            Persistent->SetNumericAttributeBase(UReelAttributeSet::GetCurrentRageAttribute(),50);
            Next(10);
        }
        else if(Stage==10)
        {
            if(CPS()->GetAttributes()->GetCurrentRage()!=50.f)return false;
            Press(ReelTags::Input_Weapon_Special); Next(11);
        }
        else if(Stage==11 && Age()>1.9)
        {
            Test->TestTrue(TEXT("Weapon skill spends rage"),SPS()->GetAttributes()->GetCurrentRage()<50.f);
            Test->TestTrue(TEXT("Weapon cooldown exists"),Persistent->HasMatchingGameplayTag(ReelTags::Cooldown_Weapon_Special));
            CPC->SelectWeapon(0); Next(12);
        }
        else if(Stage==12)
        {
            if(!SE()->GetDefinition()||SE()->GetDefinition()->WeaponId!=TEXT("Axe"))return false;
            Test->TestTrue(TEXT("Swap cannot reset weapon cooldown"),Persistent->HasMatchingGameplayTag(ReelTags::Cooldown_Weapon_Special));
            Test->TestEqual(TEXT("No leaked weapon abilities"),SpecialCount(Persistent.Get()),1);
            Persistent->SetNumericAttributeBase(UReelAttributeSet::GetCurrentRageAttribute(),100); Next(13);
        }
        else if(Stage==13)
        {
            if(CPS()->GetAttributes()->GetCurrentRage()!=100.f)return false;
            Press(ReelTags::Input_Rage); Next(14);
        }
        else if(Stage==14)
        {
            if(!Persistent->HasMatchingGameplayTag(ReelTags::State_Raging)||!CPS()->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Raging))return false;
            Test->TestEqual(TEXT("Rage cost"),SPS()->GetAttributes()->GetCurrentRage(),0.f);
            Test->TestEqual(TEXT("Rage increases attack"),SPS()->GetAttributes()->GetAttackPower(),40.f);
            Test->TestTrue(TEXT("Rage gives super armor"),Persistent->HasMatchingGameplayTag(ReelTags::State_SuperArmor));
            auto* Character=Cast<ACharacter>(SPC->GetPawn()); Character->SetActorLocation(Character->GetActorLocation()+FVector(0,700,0));
            Character->SetActorRotation(FRotator::ZeroRotator); StartPosition=Character->GetActorLocation(); Next(15);
        }
        else if(Stage==15)
        {
            if(FVector::Dist(CPC->GetPawn()->GetActorLocation(),StartPosition)>10)return false;
            Press(ReelTags::Input_Dodge); Next(16);
        }
        else if(Stage==16)
        {
            if(!Persistent->HasMatchingGameplayTag(ReelTags::State_Dodging)||!Persistent->HasMatchingGameplayTag(ReelTags::State_Invulnerable))return false;
            auto* T=Target->GetAbilitySystemComponent();
            auto Spec=T->MakeOutgoingSpec(UReelDamageEffect::StaticClass(),1,T->MakeEffectContext()); Spec.Data->SetSetByCallerMagnitude(ReelTags::Data_Damage_Base,10);
            T->ApplyGameplayEffectSpecToTarget(*Spec.Data.Get(),Persistent.Get());
            Test->TestEqual(TEXT("Dodge iframe prevents damage"),SPS()->GetAttributes()->GetCurrentHealth(),100.f); Next(17);
        }
        else if(Stage==17)
        {
            if(Persistent->HasMatchingGameplayTag(ReelTags::State_Dodging))return false;
            Test->TestFalse(TEXT("Dodge removes invincibility"),Persistent->HasMatchingGameplayTag(ReelTags::State_Invulnerable));
            const float Distance=FVector::Dist(SPC->GetPawn()->GetActorLocation(),StartPosition);
            Test->TestTrue(TEXT("Root motion dodge moves a bounded distance"),Distance>100.f&&Distance<400.f);
            Target->SetActorLocation(SPC->GetPawn()->GetActorLocation()+FVector(100,0,0));
            SPC->GetPawn()->SetActorRotation(FRotator::ZeroRotator);
            Press(ReelTags::Input_Block,false); Next(18);
        }
        else if(Stage==18)
        {
            if(!Persistent->HasMatchingGameplayTag(ReelTags::State_Blocking)||Persistent->HasMatchingGameplayTag(ReelTags::Window_Parry))return false;
            CPC->RequestTrainingAttack(); Next(19);
        }
        else if(Stage==19)
        {
            if(SC()->GetLastOutcome()!=EReelCombatOutcome::Blocked||SC()->GetFeedbackTime()<PhaseTime)return false;
            Test->TestEqual(TEXT("Held block prevents trainer damage"),SPS()->GetAttributes()->GetCurrentHealth(),100.f);
            Release(ReelTags::Input_Block); Next(20);
        }
        else if(Stage==20)
        {
            if(Persistent->HasMatchingGameplayTag(ReelTags::State_Blocking)||Target->GetAbilitySystemComponent()->HasMatchingGameplayTag(ReelTags::State_Attacking))return false;
            CPC->RequestTrainingAttack(); Next(21);
        }
        else if(Stage==21 && Age()>.1)
        { Press(ReelTags::Input_Block,false); Next(22); }
        else if(Stage==22)
        {
            if(SC()->GetLastOutcome()!=EReelCombatOutcome::Parried||SC()->GetFeedbackTime()<PhaseTime)return false;
            Test->TestTrue(TEXT("Perfect block stuns trainer"),Target->GetAbilitySystemComponent()->HasMatchingGameplayTag(ReelTags::State_Stunned));
            Test->TestFalse(TEXT("Parried attack closes its window"),Target->FindComponentByClass<UReelCombatComponent>()->IsHitWindowOpen());
            Release(ReelTags::Input_Block);
            Second=SpawnTarget(Server,SPC->GetPawn()->GetActorLocation()+FVector(120,220,0)); Next(23);
        }
        else if(Stage==23)
        {
            auto* T=Replica(Client,Target.Get()); if(!T||!Replica(Client,Second.Get()))return false;
            CT()->ServerSetTarget(T); Next(24);
        }
        else if(Stage==24)
        {
            if(ST()->GetTarget()!=Target.Get()||!CT()->GetTarget())return false;
            CT()->SwitchTarget(1); Next(25);
        }
        else if(Stage==25)
        {
            if(ST()->GetTarget()!=Second.Get()||!CT()->GetTarget()||FVector::Dist(CT()->GetTarget()->GetActorLocation(),Second->GetActorLocation())>10)return false;
            Test->AddInfo(TEXT("Owner target selection and right-side target switch replicated."));
            CT()->ServerSetTarget(CPC->GetPawn()); CPC->SelectWeapon(1); Next(26);
        }
        else if(Stage==26)
        {
            if(ST()->GetTarget()||CT()->GetTarget()||!CE()->GetDefinition()||CE()->GetDefinition()->WeaponId!=TEXT("Spear"))return false;
            Press(ReelTags::Input_Block,false); Next(27);
        }
        else if(Stage==27)
        {
            if(!Persistent->HasMatchingGameplayTag(ReelTags::State_Blocking))return false;
            CPC->SelectCharacter(1); Next(28);
        }
        else if(Stage==28)
        {
            if(!CPS()->GetPawn()||CPS()->GetPawn()->GetClass()->GetFName()!=TEXT("BP_Quinn2_C")||!CE()->GetDefinition()||CE()->GetDefinition()->WeaponId!=TEXT("Spear"))return false;
            if(Persistent->HasMatchingGameplayTag(ReelTags::State_Blocking)||CPS()->GetReelASC()->HasMatchingGameplayTag(ReelTags::State_Blocking))return false;
            Test->TestTrue(TEXT("Character switch retains persistent ASC"),Persistent.Get()==SPS()->GetReelASC());
            Test->TestEqual(TEXT("Character switch retains one weapon ability"),SpecialCount(Persistent.Get()),1);
            Next(29);
        }
        else if(Stage==29)
        {
            if(Persistent->HasMatchingGameplayTag(ReelTags::State_Raging))return false;
            Test->TestEqual(TEXT("Expired rage restores attack power"),SPS()->GetAttributes()->GetAttackPower(),20.f);
            Test->TestTrue(TEXT("Rage cooldown outlasts buff"),Persistent->HasMatchingGameplayTag(ReelTags::Cooldown_Rage));
            Persistent->SetNumericAttributeBase(UReelAttributeSet::GetCurrentRageAttribute(),0);
            Target->SetActorLocation(SPC->GetPawn()->GetActorLocation()+FVector(500,0,0));
            ST()->ServerSetTarget(Target.Get()); SC()->PrepareAttackWarp();
            const auto* Warp=SPC->GetPawn()->FindComponentByClass<UMotionWarpingComponent>()->FindWarpTarget(TEXT("AttackTarget"));
            Test->TestNotNull(TEXT("Motion warp target exists"),Warp);
            if(Warp) Test->TestTrue(TEXT("Attack warp approach capped at 150"),FMath::IsNearlyEqual(FVector::Dist(Warp->GetLocation(),SPC->GetPawn()->GetActorLocation()),150.f,1.f));
            ST()->ServerSetTarget(nullptr); Next(30);
        }
        else if(Stage==30)
        {
            if(CPS()->GetAttributes()->GetCurrentRage()!=0.f||CT()->GetTarget())return false;
            Press(ReelTags::Input_Weapon_Special); Press(ReelTags::Input_Rage); Next(31);
        }
        else if(Stage==31 && Age()>.2)
        {
            Test->TestFalse(TEXT("Insufficient rage denies weapon skill"),SC()->IsAttackActive());
            Test->TestFalse(TEXT("Insufficient rage denies rage buff"),Persistent->HasMatchingGameplayTag(ReelTags::State_Raging));
            Press(ReelTags::Input_Attack_Light); Next(32);
        }
        else if(Stage==32)
        {
            if(!SC()->IsAttackActive())return false;
            Press(ReelTags::Input_Dodge); Next(33);
        }
        else if(Stage==33 && Age()>.1)
        {
            Test->TestFalse(TEXT("Dodge denied before cancel window"),Persistent->HasMatchingGameplayTag(ReelTags::State_Dodging));
            Test->TestTrue(TEXT("Early cancel preserves attack"),SC()->IsAttackActive()); Next(34);
        }
        else if(Stage==34)
        {
            if(!SC()->CanCancelAttack()||!CPC->GetPawn()->FindComponentByClass<UReelCombatComponent>()->CanCancelAttack())return false;
            Press(ReelTags::Input_Dodge); Next(35);
        }
        else if(Stage==35)
        {
            if(!Persistent->HasMatchingGameplayTag(ReelTags::State_Dodging))return false;
            Test->TestFalse(TEXT("Late dodge cancels attack"),SC()->IsAttackActive());
            Test->TestFalse(TEXT("Cancelled attack closes hit window"),SC()->IsHitWindowOpen()); Next(36);
        }
        else if(Stage==36)
        {
            if(Persistent->HasMatchingGameplayTag(ReelTags::State_Dodging))return false;
            Test->AddInfo(TEXT("Remote combat, costs, cancellation windows, targeting, equipment lifecycle and bounded motion warping passed."));
            GEditor->RequestEndPlayMap(); Next(99);
        }
        return false;
    }
private:
    void Next(int32 Value){Stage=Value;PhaseTime=FPlatformTime::Seconds();}
    double Age()const{return FPlatformTime::Seconds()-PhaseTime;}
    AReelPlayerState* SPS()const{return SPC->GetPlayerState<AReelPlayerState>();}
    AReelPlayerState* CPS()const{return CPC->GetPlayerState<AReelPlayerState>();}
    UReelCombatComponent* SC()const{return SPC->GetPawn()->FindComponentByClass<UReelCombatComponent>();}
    UReelEquipmentComponent* SE()const{return SPC->GetPawn()->FindComponentByClass<UReelEquipmentComponent>();}
    UReelEquipmentComponent* CE()const{return CPC->GetPawn()->FindComponentByClass<UReelEquipmentComponent>();}
    UReelTargetingComponent* ST()const{return SPC->GetPawn()->FindComponentByClass<UReelTargetingComponent>();}
    UReelTargetingComponent* CT()const{return CPC->GetPawn()->FindComponentByClass<UReelTargetingComponent>();}
    void Press(FGameplayTag Tag,bool bRelease=true){auto* A=CPS()->GetReelASC();A->InputTagPressed(Tag);A->ProcessAbilityInput(false);if(bRelease)A->InputTagReleased(Tag);}
    void Release(FGameplayTag Tag){auto* A=CPS()->GetReelASC();A->InputTagReleased(Tag);A->ProcessAbilityInput(false);}
    float TargetHealth()const{return Target->GetAbilitySystemComponent()->GetNumericAttribute(UReelAttributeSet::GetCurrentHealthAttribute());}
    int32 SpecialCount(UReelAbilitySystemComponent* A)const{int32 N=0;for(const auto& S:A->GetActivatableAbilities())if(S.GetDynamicSpecSourceTags().HasTagExact(ReelTags::Input_Weapon_Special))++N;return N;}
    AReelEnemyCharacter* SpawnTarget(UWorld* W,FVector P)
    {
        auto* Class=LoadClass<AReelEnemyCharacter>(nullptr,TEXT("/Game/REEL/Combat/BP_TrainingTarget.BP_TrainingTarget_C"));
        FActorSpawnParameters Info;Info.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* E=W->SpawnActor<AReelEnemyCharacter>(Class,P,FRotator(0,180,0),Info);E->GetCharacterMovement()->DisableMovement();return E;
    }
    AReelEnemyCharacter* Replica(UWorld* W,AReelEnemyCharacter* Source)const
    {for(TActorIterator<AReelEnemyCharacter>I(W);I;++I)if(Source&&FVector::DistSquared(I->GetActorLocation(),Source->GetActorLocation())<100)return *I;return nullptr;}
    FAutomationTestBase* Test;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    TWeakObjectPtr<AReelGASPlayerController> SPC,CPC;
    TWeakObjectPtr<AReelEnemyCharacter> Target,Second;
    TWeakObjectPtr<UReelAbilitySystemComponent> Persistent;
    int32 Stage=0;double Deadline=0,PhaseTime=0;float HealthBefore=0;FVector StartPosition;
};
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FStage67NetworkTest,"REEL.Stage67.RemoteCombatActions",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FStage67NetworkTest::RunTest(const FString& Parameters){ADD_LATENT_AUTOMATION_COMMAND(FStage67Network(this));return true;}
#endif
