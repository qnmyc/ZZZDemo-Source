#include "Modules/ModuleManager.h"
#include "Reel3CWorkbench.h"
#include "PartyCombat/ReelPartyActionAbility.h"
#include "Animation/AnimInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Components/SkeletalMeshComponent.h"
#include "Control/ReelCharacterControl.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "Combat/ReelTargetingComponent.h"
#include "Camera/ReelCameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Editor.h"
#include "Engine/Selection.h"
#include "EngineUtils.h"
#include "DrawDebugHelpers.h"
#include "ToolMenus.h"
#include "PropertyEditorModule.h"
#include "PropertyCustomizationHelpers.h"
#include "IDetailsView.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Text/STextBlock.h"
#include "ScopedTransaction.h"
#include "FileHelpers.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "JsonObjectConverter.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/StrongObjectPtr.h"
#include "IPythonScriptPlugin.h"
#include "HAL/IConsoleManager.h"

namespace Reel3CTools
{
static const FName TabName(TEXT("ZZZDemo.3C"));

class SControlPanel : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SControlPanel) {} SLATE_END_ARGS()
    void Construct(const FArguments&)
    {
        FDetailsViewArgs Args; Args.bAllowSearch=true; Args.bHideSelectionTip=true;
        Details=FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor").CreateDetailView(Args);
        ChildSlot [ SNew(SScrollBox)
            +SScrollBox::Slot()[SNew(STextBlock).Text(FText::FromString(TEXT("运行调试：检查选中人物或当前控制人物。\n参数在临时副本中编辑；运行期间不能保存到资产。")))]
            +SScrollBox::Slot()[SNew(SButton).Text(FText::FromString(TEXT("检查选中人物／切换检查对象"))).OnClicked_Lambda([this]{SelectNext();return FReply::Handled();})]
            +SScrollBox::Slot()[SNew(SObjectPropertyEntryBox).AllowedClass(UReelCharacterControlProfile::StaticClass())
                .ObjectPath_Lambda([this]{return Source.IsValid() ? Source->GetPathName() : FString();})
                .OnObjectChanged_Lambda([this](const FAssetData& Asset){RestorePreview();SetSource(Cast<UReelCharacterControlProfile>(Asset.GetAsset()));})]
            +SScrollBox::Slot()[SAssignNew(Status,STextBlock).AutoWrapText(true)]
            +SScrollBox::Slot()[SNew(SCheckBox).OnCheckStateChanged_Lambda([this](ECheckBoxState S){bDraw=S==ECheckBoxState::Checked;})[SNew(STextBlock).Text(FText::FromString(TEXT("场景可视化：方向、目标、摄像机与轨迹")))]]
            +SScrollBox::Slot()[SNew(SButton).Text(FText::FromString(TEXT("开始／停止录制并导出记录"))).OnClicked_Lambda([this]{ToggleRecording();return FReply::Handled();})]
            +SScrollBox::Slot()[SNew(SButton).Text(FText::FromString(TEXT("应用临时参数（仅限单机原型）"))).OnClicked_Lambda([this]{Preview();return FReply::Handled();})]
            +SScrollBox::Slot()[SNew(SButton).Text(FText::FromString(TEXT("还原参数／放弃临时修改"))).OnClicked_Lambda([this]{LoadProfile();return FReply::Handled();})]
            +SScrollBox::Slot()[SNew(SButton).Text(FText::FromString(TEXT("保存参数到源资产（请先停止运行）"))).OnClicked_Lambda([this]{SaveProfile();return FReply::Handled();})]
            +SScrollBox::Slot()[SNew(SButton).Text(FText::FromString(TEXT("运行 3C 回归检查（编辑器临时世界）"))).OnClicked_Lambda([]{if(GEditor && !GEditor->PlayWorld)GEditor->Exec(GEditor->GetEditorWorldContext().World(),TEXT("Automation RunTests REEL.Control"));return FReply::Handled();})]
            +SScrollBox::Slot()[SNew(SButton).Text(FText::FromString(TEXT("测试比利回避支援与支援突击（战斗原型）"))).OnClicked_Lambda([this]{RunPython(TEXT("test_billy_evasive_assist.py"));return FReply::Handled();})]
            +SScrollBox::Slot()[SNew(SButton).Text(FText::FromString(TEXT("结束比利测试并恢复敌人"))).OnClicked_Lambda([this]{RunPython(TEXT("stop_billy_evasive_assist_test.py"));return FReply::Handled();})]
            +SScrollBox::Slot()[SAssignNew(Message,STextBlock).AutoWrapText(true)]
            +SScrollBox::Slot()[SNew(SBox).MinDesiredHeight(420.f)[Details.ToSharedRef()]] ];
    }
    virtual ~SControlPanel() override { RestorePreview(); if(bRecording)ToggleRecording(); }
    virtual void Tick(const FGeometry& Geometry,double Time,float Delta) override
    {
        SCompoundWidget::Tick(Geometry,Time,Delta);
        if(Time<NextSample)return; NextSample=Time+.1;
        UWorld* World=GEditor ? GEditor->PlayWorld : nullptr;
        if (!Pawn.IsValid() || (World && Pawn->GetWorld()!=World))
            if(auto* Candidate=FindPawn(World))SetPawn(Candidate);
        // Possession changes must follow the new local avatar, retaining local view state.
        if (World && Pawn.IsValid() && !Pawn->IsLocallyControlled())
            if(auto* Local=FindPawn(World);Local && Local->IsLocallyControlled())SetPawn(Local);
        if(!Pawn.IsValid()) {Status->SetText(FText::FromString(TEXT("尚未选中运行人物。可先选择参数资产编辑；场景调试绘制需要选中人物或启动原型。")));return;}
        auto* Control=Pawn->GetCharacterControl(); FString Text=Control->Describe();
        if(auto* Camera=Pawn->FindComponentByClass<UReelCameraComponent>())
        {
            float Weight=0;FGameplayTag Mode;Camera->GetBlendInfo(Weight,Mode);
            Text+=FString::Printf(TEXT("镜头模式：%s（权重 %.2f）｜期望跟随距离 %.1f\n避障／演出修正位移：%.1f 厘米\n"),*Mode.ToString(),Weight,Camera->GetDesiredFollowDistance(),FVector::Dist(Camera->GetPreClearanceLocation(),Camera->GetFinalViewLocation()));
        }
        if(Working.IsValid() && Source.IsValid())
        {
            FString A,B;FJsonObjectConverter::UStructToJsonObjectString(Working->GetClass(),Working.Get(),A,0,CPF_Transient);
            FJsonObjectConverter::UStructToJsonObjectString(Source->GetClass(),Source.Get(),B,0,CPF_Transient);
            Text+=A==B ? TEXT("临时参数：未修改\n") : TEXT("临时参数：已修改，尚未保存\n");
        }
        Status->SetText(FText::FromString(Text));
        if(bRecording && Samples.Num()<18000)
        {
            auto Row=MakeShared<FJsonObject>();Row->SetNumberField(TEXT("real_seconds"),Time);Row->SetStringField(TEXT("state"),Text);
            Row->SetStringField(TEXT("position"),Pawn->GetActorLocation().ToString());
            Row->SetStringField(TEXT("actor_rotation"),Pawn->GetActorRotation().ToString());
            Row->SetStringField(TEXT("mesh"),GetPathNameSafe(Pawn->GetMesh()->GetSkeletalMeshAsset()));
            if(auto* PC=Cast<APlayerController>(Pawn->GetController());PC && PC->PlayerCameraManager)
            {
                Row->SetStringField(TEXT("camera_position"),PC->PlayerCameraManager->GetCameraLocation().ToString());
                Row->SetStringField(TEXT("camera_rotation"),PC->PlayerCameraManager->GetCameraRotation().ToString());
                Row->SetNumberField(TEXT("camera_fov"),PC->PlayerCameraManager->GetFOVAngle());
            }
            if(const auto* Action=Pawn->GetAction();Action && Action->ActionData && Action->ActionData->Steps.IsValidIndex(Action->PhaseIndex))
            {
                const auto& Step=Action->ActionData->Steps[Action->PhaseIndex];
                Row->SetStringField(TEXT("animation"),GetPathNameSafe(Step.SourceAnimation));
                Row->SetNumberField(TEXT("animation_time"),Pawn->GetMesh()->GetAnimInstance() && Step.Montage ? Pawn->GetMesh()->GetAnimInstance()->Montage_GetPosition(Step.Montage) : 0);
            }
            Samples.Add(MakeShared<FJsonValueObject>(Row));Trail.Add(Pawn->GetActorLocation());
        }
        if(bDraw)
        {
            const FVector P=Pawn->GetActorLocation(); auto* W=Pawn->GetWorld();
            DrawDebugDirectionalArrow(W,P,P+Pawn->GetActorForwardVector()*150.f,20.f,FColor::Green,false,.12f,0,2.f);
            DrawDebugLine(W,P,P+Pawn->GetVelocity()*.3f,FColor::Cyan,false,.12f,0,2.f);
            if(auto* T=Pawn->FindComponentByClass<UReelTargetingComponent>())
            {
                if(auto* A=T->GetCombatTarget())DrawDebugLine(W,P,A->GetActorLocation(),FColor::Red,false,.12f,0,2.f);
                if(auto* A=T->GetTarget())DrawDebugLine(W,P,A->GetActorLocation(),FColor::Yellow,false,.12f,0,2.f);
            }
            if(auto* PC=Cast<APlayerController>(Pawn->GetController());PC && PC->PlayerCameraManager)
            {
                const FVector C=PC->PlayerCameraManager->GetCameraLocation();
                DrawDebugSphere(W,C,12.f,12,FColor::Magenta,false,.12f);
                DrawDebugLine(W,P,C,FColor::Magenta,false,.12f);
            }
            for(int32 I=1;I<Trail.Num();++I)DrawDebugLine(W,Trail[I-1],Trail[I],FColor::White,false,.12f);
        }
    }
private:
    TWeakObjectPtr<AReelPartyCharacter> Pawn;
    TStrongObjectPtr<UReelCharacterControlProfile> Working;
    TWeakObjectPtr<UReelCharacterControlProfile> Source;
    TWeakObjectPtr<UReelCharacterControlComponent> PreviewControl;
    TStrongObjectPtr<UReelCharacterControlProfile> PreviewOriginal;
    TSharedPtr<IDetailsView> Details;
    TSharedPtr<STextBlock> Status,Message;
    TArray<TSharedPtr<FJsonValue>> Samples;
    TArray<FVector> Trail;
    bool bDraw=false,bRecording=false;
    double NextSample=0;
    FString SourceBaseline;
    void Say(const FString& Text){Message->SetText(FText::FromString(Text));}
    AReelPartyCharacter* FindPawn(UWorld* World)
    {
        if(!World && GEditor)World=GEditor->GetEditorWorldContext().World();
        if(!World)return nullptr;
        AReelPartyCharacter* First=nullptr;
        for(TActorIterator<AReelPartyCharacter> It(World);It;++It){if(!First)First=*It;if(It->IsLocallyControlled())return *It;}
        return First;
    }
    void SelectNext()
    {
        if(GEditor)if(auto* Selected=Cast<AReelPartyCharacter>(GEditor->GetSelectedActors()->GetTop(AReelPartyCharacter::StaticClass()))) {SetPawn(Selected);return;}
        UWorld* W=GEditor->PlayWorld ? GEditor->PlayWorld.Get() : GEditor->GetEditorWorldContext().World();
        TArray<AReelPartyCharacter*> Actors;for(TActorIterator<AReelPartyCharacter> It(W);It;++It)Actors.Add(*It);
        if(!Actors.IsEmpty())SetPawn(Actors[(Actors.IndexOfByKey(Pawn.Get())+1)%Actors.Num()]);
    }
    void SetPawn(AReelPartyCharacter* Value){RestorePreview();Pawn=Value;LoadProfile();}
    void RestorePreview(){if(PreviewControl.IsValid())PreviewControl->Profile=PreviewOriginal.Get();PreviewControl.Reset();PreviewOriginal.Reset();}
    void LoadProfile()
    {
        RestorePreview(); SetSource(Pawn.IsValid() ? Pawn->GetCharacterControl()->Profile.Get() : Source.Get());
    }
    void SetSource(UReelCharacterControlProfile* Value)
    {
        Source=Value; SourceBaseline.Reset();
        if(Source.IsValid())FJsonObjectConverter::UStructToJsonObjectString(Source->GetClass(),Source.Get(),SourceBaseline,0,CPF_Transient);
        Working.Reset(Source.IsValid() ? DuplicateObject<UReelCharacterControlProfile>(Source.Get(),GetTransientPackage()) : nullptr);
        if(Working.IsValid())Working->SetFlags(RF_Transactional);
        Details->SetObject(Working.Get());
    }
    void Preview()
    {
        if(!Pawn.IsValid() || !Working.IsValid() || Pawn->GetWorld()->WorldType!=EWorldType::PIE || Pawn->GetNetMode()!=NM_Standalone)
        {Say(TEXT("请在单机原型中检查已配置的人物后应用临时参数；联机实例不支持此操作。"));return;}
        if(!PreviewControl.IsValid()){PreviewControl=Pawn->GetCharacterControl();PreviewOriginal.Reset(PreviewControl->Profile.Get());}
        PreviewControl->Profile=Working.Get();Say(TEXT("已应用临时参数；点击还原或关闭面板可恢复。"));
    }
    void SaveProfile()
    {
        if(GEditor->PlayWorld || !Source.IsValid() || !Working.IsValid()){Say(TEXT("请先停止原型运行，并选择要保存的源参数资产。"));return;}
        FString Current;FJsonObjectConverter::UStructToJsonObjectString(Source->GetClass(),Source.Get(),Current,0,CPF_Transient);
        if(Current!=SourceBaseline){Say(TEXT("源资产已被其他操作修改；请重新载入并核对后保存。"));return;}
        const FScopedTransaction Transaction(FText::FromString(TEXT("保存 3C 参数")));Source->Modify();
        UEngine::CopyPropertiesForUnrelatedObjects(Working.Get(),Source.Get());Source->MarkPackageDirty();
        const bool bSaved=UEditorLoadingAndSavingUtils::SavePackages({Source->GetOutermost()},true);
        FJsonObjectConverter::UStructToJsonObjectString(Source->GetClass(),Source.Get(),SourceBaseline,0,CPF_Transient);
        Say(bSaved ? TEXT("参数已保存到源资产。") : TEXT("保存失败，源资产仍有未保存的修改。"));
    }
    void ToggleRecording()
    {
        bRecording=!bRecording;
        if(bRecording){Samples.Reset();Trail.Reset();Say(TEXT("正在录制：每秒 10 次采样，最长 30 分钟。"));return;}
        auto Root=MakeShared<FJsonObject>();Root->SetArrayField(TEXT("samples"),Samples);
        Root->SetStringField(TEXT("basis"),TEXT("UE 运行采样；不代表原版原生算法"));
        FString Json;auto Writer=TJsonWriterFactory<>::Create(&Json);FJsonSerializer::Serialize(Root,Writer);
        const FString Dir=FPaths::ProjectSavedDir()/TEXT("3C");IFileManager::Get().MakeDirectory(*Dir,true);
        const FString Path=Dir/(FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S"))+TEXT(".json"));
        Say(FFileHelper::SaveStringToFile(Json,*Path) ? TEXT("录制已保存：")+Path : TEXT("录制导出失败。"));
    }
    void RunPython(const FString& Script)
    {
        if(!GEditor->PlayWorld){Say(TEXT("请先运行战斗场景原型，再启动支援测试。"));return;}
        FString Path=FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()/TEXT("scripts")/Script);Path.ReplaceInline(TEXT("\\"),TEXT("/"));
        const FString Command=FString::Printf(TEXT("import runpy; runpy.run_path(r'%s', run_name='__main__')"),*Path);
        Say(IPythonScriptPlugin::Get()->ExecPythonCommand(*Command) ? TEXT("已提交编辑器测试命令。") : TEXT("测试命令执行失败，请查看输出日志。"));
    }
};
}

class FZZZDemoEditorModule : public IModuleInterface
{
    IConsoleObject* OpenCommand=nullptr;
public:
    virtual void StartupModule() override
    {
        if(IsRunningCommandlet())return;
        OpenCommand=IConsoleManager::Get().RegisterConsoleCommand(TEXT("ZZZ.3C.Open"),TEXT("打开编辑器专用的 3C 工作台"),FConsoleCommandDelegate::CreateLambda([]{FGlobalTabmanager::Get()->TryInvokeTab(Reel3CTools::TabName);}),ECVF_Default);
        FGlobalTabmanager::Get()->RegisterNomadTabSpawner(Reel3CTools::TabName,FOnSpawnTab::CreateLambda([](const FSpawnTabArgs&){return SNew(SDockTab).TabRole(ETabRole::NomadTab)[MakeReel3CWorkbench(SNew(Reel3CTools::SControlPanel))];}))
            .SetDisplayName(FText::FromString(TEXT("ZZZ 3C 工作台")));
        UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this,&FZZZDemoEditorModule::RegisterMenu));
    }
    void RegisterMenu()
    {
        FToolMenuOwnerScoped Owner(this);
        UToolMenu* Menu=UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.MainMenu.Tools"));
        Menu->FindOrAddSection(TEXT("ZZZDemo")).AddMenuEntry(TEXT("ZZZ3C"),FText::FromString(TEXT("ZZZ 3C 工作台")),FText::FromString(TEXT("预览人物与镜头轨迹、编辑参数、检查运行状态并录制轨迹")),FSlateIcon(),FUIAction(FExecuteAction::CreateLambda([]{FGlobalTabmanager::Get()->TryInvokeTab(Reel3CTools::TabName);})));
    }
    virtual void ShutdownModule() override
    {
        if(OpenCommand)IConsoleManager::Get().UnregisterConsoleObject(OpenCommand);
        UToolMenus::UnRegisterStartupCallback(this);
        if(UToolMenus::IsToolMenuUIEnabled())UToolMenus::UnregisterOwner(this);
        FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(Reel3CTools::TabName);
    }
};
IMPLEMENT_MODULE(FZZZDemoEditorModule,ZZZDemoEditor)
