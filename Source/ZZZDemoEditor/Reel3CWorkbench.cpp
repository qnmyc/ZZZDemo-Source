#include "Reel3CWorkbench.h"
#include "AdvancedPreviewScene.h"
#include "SEditorViewport.h"
#include "EditorViewportClient.h"
#include "SceneManagement.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Components/CapsuleComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "Camera/ReelCameraFramingProfile.h"
#include "UObject/StrongObjectPtr.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SComboBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Text/STextBlock.h"
#include "PropertyEditorModule.h"
#include "IStructureDetailsView.h"
#include "IDetailsView.h"
#include "Editor.h"
#include "ScopedTransaction.h"
#include "FileHelpers.h"
#include "Curves/CurveFloat.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Serialization/JsonSerializer.h"

namespace Reel3CPreview
{
static FText Text(const TCHAR* Value) { return FText::FromString(Value); }
static FString KindLabel(EReelPartyAction Kind)
{
    static const TCHAR* Names[]={TEXT("普通攻击"),TEXT("闪避"),TEXT("冲刺攻击"),TEXT("闪避反击"),TEXT("特殊攻击"),TEXT("强化特殊攻击"),TEXT("终结技"),
        TEXT("快速支援"),TEXT("招架支援"),TEXT("回避支援"),TEXT("支援突击"),TEXT("连携攻击"),TEXT("远程攻击")};
    const int32 I=int32(Kind);return I>=0 && I<UE_ARRAY_COUNT(Names) ? Names[I] : TEXT("动作");
}
struct FChoice { UReelCombatActionData* Action=nullptr; int32 Phase=0; FString Label; };
struct FFrame
{
    double Seconds=0; FTransform Actor; FVector Camera=FVector::ZeroVector; FRotator View=FRotator::ZeroRotator;
    float FOV=65.f; FString Animation; float AnimationTime=0;
};

/** Asset preview and recorded playback share a scene, never a gameplay world. */
struct FModel
{
    FAdvancedPreviewScene Scene;
    TStrongObjectPtr<USkeletalMeshComponent> Mesh;
    TStrongObjectPtr<UReelPartyMemberDefinition> Member;
    TSharedPtr<FChoice> Choice;
    TStrongObjectPtr<UAnimSequence> Animation;
    FTransform MeshBasis;
    FReelActionCameraShot Shot;
    int32 ShotIndex=INDEX_NONE;
    bool bShotEnabled=false,bPlaying=false,bRecorded=false,bShowPaths=true;
    float Time=0,Duration=1,Rate=1,StartTime=0;
    FVector ActorOrigin=FVector::ZeroVector,Actor=FVector::ZeroVector,Camera=FVector(-450,250,220);
    FRotator View=FRotator::ZeroRotator;
    float FOV=65;
    TArray<FVector> CharacterPath,CameraPath;
    TArray<FFrame> Frames;
    FString Notice=TEXT("资产预览：角色位移依据动作曲线／根运动；镜头依据当前 UE 镜头配置。预览不执行碰撞、索敌或战斗逻辑。");
    FModel() : Scene(FPreviewScene::ConstructionValues()), Mesh(NewObject<USkeletalMeshComponent>())
    {
        Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
        Mesh->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        Scene.AddComponent(Mesh.Get(),FTransform::Identity);
        Scene.SetFloorVisibility(true); Scene.SetEnvironmentVisibility(true);
    }
    ~FModel() { Scene.RemoveComponent(Mesh.Get()); }
    void SetMember(const FString& Name)
    {
        Member.Reset(LoadObject<UReelPartyMemberDefinition>(nullptr,*(TEXT("/Game/REEL/PartyCombat/ZZZ/")+Name+TEXT("/DA_")+Name+TEXT("_Member"))));
        if(!Member.IsValid() || !Member->PawnClass)return;
        const auto* Defaults=Member->PawnClass->GetDefaultObject<AReelPartyCharacter>();
        ActorOrigin=FVector(0,0,Defaults->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
        Mesh->SetSkeletalMeshAsset(Defaults->GetMesh()->GetSkeletalMeshAsset());
        MeshBasis=Defaults->GetMesh()->GetRelativeTransform();
        for(int32 I=0;I<Defaults->GetMesh()->GetNumMaterials();++I)Mesh->SetMaterial(I,Defaults->GetMesh()->GetMaterial(I));
        Mesh->SetOverlayMaterial(Defaults->GetMesh()->GetOverlayMaterial());
        bRecorded=false;Frames.Reset();Time=0;
    }
    void SetChoice(TSharedPtr<FChoice> Value)
    {
        Choice=Value; bRecorded=false;Frames.Reset();Time=0;ShotIndex=INDEX_NONE;bShotEnabled=false;
        if(!Choice || !Choice->Action || !Choice->Action->Steps.IsValidIndex(Choice->Phase))return;
        const auto& Step=Choice->Action->Steps[Choice->Phase];
        UAnimSequence* Seq=Step.SourceAnimation;
        if(!Seq && Step.Montage && !Step.Montage->SlotAnimTracks.IsEmpty() && !Step.Montage->SlotAnimTracks[0].AnimTrack.AnimSegments.IsEmpty())
            Seq=Cast<UAnimSequence>(Step.Montage->SlotAnimTracks[0].AnimTrack.AnimSegments[0].GetAnimReference());
        Animation.Reset(Seq);Rate=FMath::Max(.1f,Step.PlayRate);StartTime=Step.MontageStartTime;
        Duration=Animation.IsValid() ? FMath::Max(.01f,(Animation->GetPlayLength()-StartTime)/Rate) : 1.f;
        Mesh->SetAnimation(Animation.Get());
        if(auto* Instance=Mesh->GetSingleNodeInstance())Instance->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);
        Shot=FReelActionCameraShot();Shot.Phase=Step.PhaseId;Shot.EndSeconds=StartTime+Duration*Rate;
        for(int32 I=0;I<Choice->Action->CameraShots.Num();++I)
            if(Choice->Action->CameraShots[I].Phase==Step.PhaseId){Shot=Choice->Action->CameraShots[I];ShotIndex=I;bShotEnabled=true;break;}
        Notice=bShotEnabled ? TEXT("资产预览：已载入本阶段的 UE 演出镜头；轨迹不含实际场景避障。") : TEXT("资产预览：本阶段没有演出镜头，使用跟随观察镜头。可开启临时演出镜头进行编辑。");
        RebuildPaths();Evaluate(0);
    }
    FVector Travel(float Seconds) const
    {
        if(!Choice || !Animation.IsValid())return FVector::ZeroVector;
        const auto& Step=Choice->Action->Steps[Choice->Phase];
        if(Step.AttackTravelSpeed || (Step.bLaunchFromGround && Step.VerticalTravelSpeed))
        {
            FVector Offset=FVector::ZeroVector; const int32 Count=FMath::Max(1,FMath::CeilToInt(Seconds*120.f));
            const float DT=Seconds/Count;
            for(int32 I=0;I<Count;++I)
            {
                const float S=StartTime+(I+.5f)*DT*Rate;
                const float X=Step.AttackTravelSpeed ? Step.AttackTravelSpeed->GetFloatValue(S/FMath::Max(.01f,Animation->GetPlayLength())) : 0.f;
                const float Z=Step.bLaunchFromGround && Step.VerticalTravelSpeed ? Step.VerticalTravelSpeed->GetFloatValue(S) : 0.f;
                Offset+=FVector(X,0,Z)*(100.f*Rate*DT);
            }
            return Offset;
        }
        if(!FMath::IsNearlyZero(Step.TravelDistance))return FVector(Step.TravelDistance*FMath::Clamp(Seconds/FMath::Max(.01f,Step.TravelDuration),0.f,1.f),0,0);
        FAnimExtractContext Context(StartTime+Seconds*Rate,true);
        return MeshBasis.GetRotation().RotateVector(Animation->ExtractRootMotionFromRange(StartTime,Context.CurrentTime,Context).GetTranslation());
    }
    void Pose(float SourceSeconds,const FTransform& ActorTransform)
    {
        Mesh->SetWorldTransform(MeshBasis*ActorTransform);
        if(Animation.IsValid())
        {
            Mesh->SetPosition(FMath::Clamp(SourceSeconds,0.f,float(Animation->GetPlayLength())),false);
            Mesh->TickAnimation(0,false);Mesh->RefreshBoneTransforms();Mesh->UpdateBounds();Mesh->MarkRenderTransformDirty();Mesh->MarkRenderDynamicDataDirty();
        }
    }
    void Evaluate(float Seconds)
    {
        Time=FMath::Clamp(Seconds,0.f,Duration);
        if(bRecorded && !Frames.IsEmpty())
        {
            int32 Index=0;while(Index+1<Frames.Num() && Frames[Index+1].Seconds<Time)++Index;
            const auto& A=Frames[Index];const auto& B=Frames[FMath::Min(Index+1,Frames.Num()-1)];
            const float Alpha=B.Seconds>A.Seconds ? (Time-A.Seconds)/(B.Seconds-A.Seconds) : 0;
            FTransform Transform;Transform.Blend(A.Actor,B.Actor,Alpha);Actor=Transform.GetLocation();
            if(!A.Animation.IsEmpty() && (!Animation.IsValid() || Animation->GetPathName()!=A.Animation))
            {Animation.Reset(LoadObject<UAnimSequence>(nullptr,*A.Animation));Mesh->SetAnimation(Animation.Get());if(auto* Instance=Mesh->GetSingleNodeInstance())Instance->SetRootMotionMode(ERootMotionMode::IgnoreRootMotion);}
            Pose(A.AnimationTime,Transform);Camera=FMath::Lerp(A.Camera,B.Camera,Alpha);
            View=FQuat::Slerp(A.View.Quaternion(),B.View.Quaternion(),Alpha).Rotator();FOV=FMath::Lerp(A.FOV,B.FOV,Alpha);return;
        }
        Actor=ActorOrigin+Travel(Time);Pose(StartTime+Time*Rate,FTransform(Actor));
        const FVector Aim=Actor+FVector(0,0,85);
        Camera=Actor+FVector(-450,250,220);View=(Aim-Camera).Rotation();FOV=65.f;
        const float Source=StartTime+Time*Rate;
        if(bShotEnabled && Source>=Shot.StartSeconds && Source<=Shot.EndSeconds)
        {
            const float Age=Source-Shot.StartSeconds,Length=FMath::Max(.001f,Shot.EndSeconds-Shot.StartSeconds);
            const float Blend=FMath::SmoothStep(0.f,1.f,FMath::Min(Age/FMath::Max(.001f,Shot.BlendIn),(Length-Age)/FMath::Max(.001f,Shot.BlendOut)));
            const FVector Anchor=!Shot.AnchorBone.IsNone() && Mesh->DoesSocketExist(Shot.AnchorBone) ? Mesh->GetSocketLocation(Shot.AnchorBone) : Actor;
            const FVector Location=Anchor+FMath::Lerp(Shot.CameraOffset,Shot.EndCameraOffset,FMath::SmoothStep(0.f,1.f,Age/Length));
            Camera=FMath::Lerp(Camera,Location,Blend);
            View=FQuat::Slerp(View.Quaternion(),(Anchor+Shot.LookOffset-Camera).Rotation().Quaternion(),Blend).Rotator();
            FOV=FMath::Lerp(FOV,FReelCameraSelectionLensRuntime::VerticalToHorizontal(Shot.VerticalFOV,16.f/9.f),Blend);
        }
    }
    void RebuildPaths()
    {
        CharacterPath.Reset();CameraPath.Reset();
        const float Saved=Time;const int32 Count=FMath::Clamp(FMath::CeilToInt(Duration*25.f),2,180);
        for(int32 I=0;I<=Count;++I){Evaluate(Duration*I/Count);CharacterPath.Add(Actor);CameraPath.Add(Camera);}
        Evaluate(Saved);
    }
    bool LoadRecording(const FString& Path)
    {
        FString Json;if(!FFileHelper::LoadFileToString(Json,*Path)){Notice=TEXT("录制文件读取失败。");return false;}
        TSharedPtr<FJsonObject> Root;if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json),Root) || !Root){Notice=TEXT("录制文件格式无效。");return false;}
        const TArray<TSharedPtr<FJsonValue>>* Rows=nullptr;if(!Root->TryGetArrayField(TEXT("samples"),Rows)){Notice=TEXT("录制文件缺少采样帧。");return false;}
        TArray<FFrame> Parsed;FString MeshPath;double Origin=0;
        for(const auto& Row:*Rows)
        {
            const auto O=Row->AsObject();if(!O)continue;
            FString Position,CameraPosition,Rotation,MeshName;
            double Seconds=0,FOVValue=65,AnimTime=0;
            if(!O->TryGetStringField(TEXT("position"),Position) || !O->TryGetStringField(TEXT("camera_position"),CameraPosition) || !O->TryGetStringField(TEXT("camera_rotation"),Rotation) || !O->TryGetNumberField(TEXT("real_seconds"),Seconds))continue;
            FVector P,C;FRotator R;if(!P.InitFromString(Position) || !C.InitFromString(CameraPosition) || !R.InitFromString(Rotation))continue;
            if(Parsed.IsEmpty())Origin=Seconds;
            FFrame Frame;Frame.Seconds=Seconds-Origin;Frame.Actor=FTransform(P);Frame.Camera=C;Frame.View=R;
            FString ActorRotation;if(O->TryGetStringField(TEXT("actor_rotation"),ActorRotation)){FRotator A;if(A.InitFromString(ActorRotation))Frame.Actor.SetRotation(A.Quaternion());}
            O->TryGetNumberField(TEXT("camera_fov"),FOVValue);Frame.FOV=FOVValue;
            O->TryGetStringField(TEXT("animation"),Frame.Animation);O->TryGetNumberField(TEXT("animation_time"),AnimTime);Frame.AnimationTime=AnimTime;
            if(O->TryGetStringField(TEXT("mesh"),MeshName)) {if(MeshPath.IsEmpty())MeshPath=MeshName;else if(MeshPath!=MeshName){Notice=TEXT("此录制含多名人物；请按单个人物分段录制再载入。");return false;}}
            if(!Parsed.IsEmpty() && Frame.Seconds<=Parsed.Last().Seconds)continue;
            Parsed.Add(Frame);
        }
        if(Parsed.Num()<2){Notice=TEXT("录制中没有足够的完整人物与相机采样。请使用新版录制功能。");return false;}
        if(!MeshPath.IsEmpty())if(auto* Asset=LoadObject<USkeletalMesh>(nullptr,*MeshPath))Mesh->SetSkeletalMeshAsset(Asset);
        Frames=MoveTemp(Parsed);Duration=Frames.Last().Seconds;bRecorded=true;bPlaying=false;Time=0;
        RebuildPaths();Notice=TEXT("录制回放：人物与相机轨迹来自运行采样；人物姿势按记录的动画时间重放。");return true;
    }
};

class FPreviewClient : public FEditorViewportClient
{
public:
    TSharedPtr<FModel> Model;bool bCamera=false;
    FPreviewClient(TSharedPtr<FModel> InModel,bool bInCamera,TWeakPtr<SEditorViewport> Widget)
        : FEditorViewportClient(nullptr,&InModel->Scene,Widget),Model(InModel),bCamera(bInCamera)
    {
        SetViewMode(VMI_Lit);SetViewLocation(FVector(-700,-750,450));SetViewRotation(FRotator(-18,45,0));
        EngineShowFlags.SetSelectionOutline(false);SetRealtime(true);
    }
    virtual void Tick(float Delta) override
    {
        FEditorViewportClient::Tick(Delta);
        if(bCamera){SetViewLocation(Model->Camera);SetViewRotation(Model->View);ViewFOV=Model->FOV;}
    }
    virtual void Draw(const FSceneView* View,FPrimitiveDrawInterface* PDI) override
    {
        FEditorViewportClient::Draw(View,PDI);
        if(bCamera || !Model->bShowPaths)return;
        auto Path=[PDI](const TArray<FVector>& Points,FLinearColor Color){for(int32 I=1;I<Points.Num();++I)PDI->DrawLine(Points[I-1],Points[I],Color,SDPG_Foreground,2.f);};
        Path(Model->CharacterPath,FLinearColor::Green);Path(Model->CameraPath,FLinearColor(1,.5,0));
        const FVector C=Model->Camera;const FRotationMatrix Basis(Model->View);const FVector Forward=Basis.GetUnitAxis(EAxis::X),Right=Basis.GetUnitAxis(EAxis::Y),Up=Basis.GetUnitAxis(EAxis::Z);
        const float Distance=110.f,W=Distance*FMath::Tan(FMath::DegreesToRadians(Model->FOV*.5f)),H=W*9.f/16.f;
        FVector Corners[4]={C+Forward*Distance+Right*W+Up*H,C+Forward*Distance-Right*W+Up*H,C+Forward*Distance-Right*W-Up*H,C+Forward*Distance+Right*W-Up*H};
        for(int32 I=0;I<4;++I){PDI->DrawLine(C,Corners[I],FLinearColor::Yellow,SDPG_Foreground,1.5f);PDI->DrawLine(Corners[I],Corners[(I+1)%4],FLinearColor::Yellow,SDPG_Foreground,1.5f);}
        PDI->DrawPoint(C,FLinearColor::Yellow,12.f,SDPG_Foreground);PDI->DrawLine(Model->Actor,Model->Actor+FVector(100,0,0),FLinearColor::Red,SDPG_Foreground,3.f);
    }
};
class SPreviewViewport : public SEditorViewport
{
public:
    SLATE_BEGIN_ARGS(SPreviewViewport){} SLATE_END_ARGS()
    void Construct(const FArguments&,TSharedPtr<FModel> InModel,bool bInCamera){Model=InModel;bCamera=bInCamera;SEditorViewport::Construct(SEditorViewport::FArguments());}
    void Frame(){if(Client.IsValid()){Client->SetViewLocation(Model->Actor+FVector(-700,-750,450));Client->SetViewRotation((Model->Actor+FVector(0,0,80)-Client->GetViewLocation()).Rotation());}}
protected:
    virtual TSharedRef<FEditorViewportClient> MakeEditorViewportClient() override {Client=MakeShared<FPreviewClient>(Model,bCamera,SharedThis(this));return Client.ToSharedRef();}
private:
    TSharedPtr<FModel> Model;TSharedPtr<FPreviewClient> Client;bool bCamera=false;
};

class SWorkbench : public SCompoundWidget
{
public:
    SLATE_BEGIN_ARGS(SWorkbench){} SLATE_END_ARGS()
    void Construct(const FArguments&,TSharedRef<SWidget> Inspector)
    {
        Model=MakeShared<FModel>();
        for(const TCHAR* Name:{TEXT("安比"),TEXT("比利"),TEXT("艾莲")})Characters.Add(MakeShared<FString>(Name));
        FDetailsViewArgs DetailsArgs;DetailsArgs.bAllowSearch=false;DetailsArgs.bHideSelectionTip=true;
        FStructureDetailsViewArgs StructArgs;
        ShotData=MakeShared<FStructOnScope>(FReelActionCameraShot::StaticStruct());
        ShotDetails=FModuleManager::LoadModuleChecked<FPropertyEditorModule>("PropertyEditor").CreateStructureDetailView(DetailsArgs,StructArgs,ShotData,Text(TEXT("镜头轨迹参数")));
        ShotDetails->GetOnFinishedChangingPropertiesDelegate().AddLambda([this](const FPropertyChangedEvent&){Model->Shot=*reinterpret_cast<FReelActionCameraShot*>(ShotData->GetStructMemory());Model->RebuildPaths();});
        auto Preview=SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().Padding(4)[SNew(STextBlock).Text(Text(TEXT("人物")))]
                +SHorizontalBox::Slot().AutoWidth().Padding(4)[SAssignNew(CharacterCombo,SComboBox<TSharedPtr<FString>>).OptionsSource(&Characters)
                    .OnGenerateWidget_Lambda([](TSharedPtr<FString> S){return SNew(STextBlock).Text(FText::FromString(*S));})
                    .OnSelectionChanged_Lambda([this](TSharedPtr<FString> S,ESelectInfo::Type){SelectCharacter(Characters.IndexOfByKey(S));})
                    [SNew(STextBlock).Text_Lambda([this]{return CharacterCombo->GetSelectedItem().IsValid() ? FText::FromString(*CharacterCombo->GetSelectedItem()) : Text(TEXT("选择人物"));})]]
                +SHorizontalBox::Slot().AutoWidth().Padding(4)[SNew(STextBlock).Text(Text(TEXT("动作阶段")))]
                +SHorizontalBox::Slot().FillWidth(1).Padding(4)[SAssignNew(ActionCombo,SComboBox<TSharedPtr<FChoice>>).OptionsSource(&Choices)
                    .OnGenerateWidget_Lambda([](TSharedPtr<FChoice> S){return SNew(STextBlock).Text(FText::FromString(S->Label));})
                    .OnSelectionChanged_Lambda([this](TSharedPtr<FChoice> S,ESelectInfo::Type){if(!S)return;Model->SetChoice(S);SyncShot();})
                    [SNew(STextBlock).Text_Lambda([this]{return Model->Choice ? FText::FromString(Model->Choice->Label) : Text(TEXT("选择动作"));})]]
                +SHorizontalBox::Slot().AutoWidth().Padding(4)[SNew(SButton).Text(Text(TEXT("聚焦人物"))).OnClicked_Lambda([this]{WorldView->Frame();return FReply::Handled();})]
                +SHorizontalBox::Slot().AutoWidth().Padding(4)[SNew(SButton).Text(Text(TEXT("载入最近录制"))).OnClicked_Lambda([this]{LoadLatest();return FReply::Handled();})]]
            +SVerticalBox::Slot().FillHeight(1)[SNew(SSplitter)
                +SSplitter::Slot().Value(.5f)[SNew(SVerticalBox)
                    +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(Text(TEXT("三维场景｜鼠标右键＋移动键观察；绿色为人物轨迹，橙色为镜头轨迹，黄色为视锥")))]
                    +SVerticalBox::Slot().FillHeight(1)[SAssignNew(WorldView,SPreviewViewport,Model,false)]]
                +SSplitter::Slot().Value(.3f)[SNew(SVerticalBox)
                    +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).Text(Text(TEXT("摄像机画面｜与时间轴同步（16∶9 构图参考）")))]
                    +SVerticalBox::Slot().FillHeight(1)[SNew(SBox).MinAspectRatio(16.f/9.f).MaxAspectRatio(16.f/9.f)[SNew(SPreviewViewport,Model,true)]]]
                +SSplitter::Slot().Value(.2f)[SNew(SScrollBox)
                    +SScrollBox::Slot()[SNew(SCheckBox).IsChecked_Lambda([this]{return Model->bShowPaths ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                        .OnCheckStateChanged_Lambda([this](ECheckBoxState S){Model->bShowPaths=S==ECheckBoxState::Checked;})[SNew(STextBlock).Text(Text(TEXT("显示人物、镜头轨迹与视锥")))]]
                    +SScrollBox::Slot()[SNew(SCheckBox).IsChecked_Lambda([this]{return Model->bShotEnabled ? ECheckBoxState::Checked : ECheckBoxState::Unchecked;})
                        .OnCheckStateChanged_Lambda([this](ECheckBoxState S){Model->bShotEnabled=S==ECheckBoxState::Checked;Model->RebuildPaths();})[SNew(STextBlock).Text(Text(TEXT("使用演出镜头")))]]
                    +SScrollBox::Slot()[ShotDetails->GetWidget().ToSharedRef()]
                    +SScrollBox::Slot()[SNew(SButton).Text(Text(TEXT("保存镜头到动作资产"))).OnClicked_Lambda([this]{SaveShot();return FReply::Handled();})]
                    +SScrollBox::Slot()[SNew(STextBlock).AutoWrapText(true).Text(Text(TEXT("编辑的是当前阶段的起止镜头参数。轨迹预览不含真实场景避障；可载入运行录制核对实际结果。")))]]]
            +SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().Padding(4)[SNew(SButton).Text_Lambda([this]{return Text(Model->bPlaying ? TEXT("暂停") : TEXT("播放"));}).OnClicked_Lambda([this]{Model->bPlaying=!Model->bPlaying;return FReply::Handled();})]
                +SHorizontalBox::Slot().AutoWidth().Padding(4)[SNew(SButton).Text(Text(TEXT("回到起点"))).OnClicked_Lambda([this]{Model->bPlaying=false;Model->Evaluate(0);return FReply::Handled();})]
                +SHorizontalBox::Slot().FillWidth(1).Padding(4)[SNew(SSlider).Value_Lambda([this]{return Model->Time/FMath::Max(.01f,Model->Duration);}).OnValueChanged_Lambda([this](float V){Model->bPlaying=false;Model->Evaluate(V*Model->Duration);})]
                +SHorizontalBox::Slot().AutoWidth().Padding(4)[SNew(STextBlock).Text_Lambda([this]{return FText::FromString(FString::Printf(TEXT("%.2f / %.2f 秒"),Model->Time,Model->Duration));})]]
            +SVerticalBox::Slot().AutoHeight()[SNew(STextBlock).AutoWrapText(true).Text_Lambda([this]{return FText::FromString(Model->Notice);})];
        ChildSlot[SNew(SVerticalBox)
            +SVerticalBox::Slot().AutoHeight()[SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().Padding(4)[SNew(SButton).Text(Text(TEXT("人物与镜头预览"))).OnClicked_Lambda([this]{Page=0;return FReply::Handled();})]
                +SHorizontalBox::Slot().AutoWidth().Padding(4)[SNew(SButton).Text(Text(TEXT("运行状态与参数调试"))).OnClicked_Lambda([this]{Page=1;return FReply::Handled();})]]
            +SVerticalBox::Slot().FillHeight(1)[SNew(SWidgetSwitcher).WidgetIndex_Lambda([this]{return Page;})+SWidgetSwitcher::Slot()[Preview]+SWidgetSwitcher::Slot()[Inspector]]];
        CharacterCombo->SetSelectedItem(Characters[0]);
    }
    virtual void Tick(const FGeometry& Geometry,double Time,float Delta) override
    {
        SCompoundWidget::Tick(Geometry,Time,Delta);
        if(Page==0 && Model->bPlaying)Model->Evaluate(FMath::Fmod(Model->Time+FMath::Min(Delta,.1f),FMath::Max(.01f,Model->Duration)));
    }
private:
    int32 Page=0;
    TSharedPtr<FModel> Model;TSharedPtr<SPreviewViewport> WorldView;
    TArray<TSharedPtr<FString>> Characters;TArray<TSharedPtr<FChoice>> Choices;
    TSharedPtr<SComboBox<TSharedPtr<FString>>> CharacterCombo;TSharedPtr<SComboBox<TSharedPtr<FChoice>>> ActionCombo;
    TSharedPtr<FStructOnScope> ShotData;TSharedPtr<IStructureDetailsView> ShotDetails;
    void SyncShot(){*reinterpret_cast<FReelActionCameraShot*>(ShotData->GetStructMemory())=Model->Shot;ShotDetails->SetStructureData(ShotData);}
    void SelectCharacter(int32 Index)
    {
        static const TCHAR* Names[]={TEXT("Anbi"),TEXT("Billy"),TEXT("Ellen")};if(Index<0 || Index>=3)return;
        Model->SetMember(Names[Index]);Choices.Reset();
        if(Model->Member.IsValid())for(const auto& Action:Model->Member->Actions)if(Action)
            for(int32 I=0;I<Action->Steps.Num();++I){auto Choice=MakeShared<FChoice>();Choice->Action=Action;Choice->Phase=I;Choice->Label=KindLabel(Action->Kind)+FString::Printf(TEXT(" · 阶段 %d（%s）"),I+1,*Action->Steps[I].PhaseId.ToString());Choices.Add(Choice);}
        ActionCombo->RefreshOptions();if(!Choices.IsEmpty())ActionCombo->SetSelectedItem(Choices[0]);
    }
    void SaveShot()
    {
        if(GEditor->PlayWorld || Model->bRecorded || !Model->Choice){Model->Notice=TEXT("请停止原型运行并选择资产动作后保存。");return;}
        if(!Model->bShotEnabled){Model->Notice=TEXT("请先启用演出镜头。关闭预览不会删除资产中的镜头。");return;}
        const auto& Shot=Model->Shot;
        if(Shot.EndSeconds<=Shot.StartSeconds || Shot.VerticalFOV<=1 || Shot.VerticalFOV>=179 || Shot.CameraOffset.ContainsNaN() || Shot.EndCameraOffset.ContainsNaN())
        {Model->Notice=TEXT("镜头参数无效：请检查起止时间、视野角和位置。");return;}
        auto* Action=Model->Choice->Action;const FScopedTransaction Transaction(Text(TEXT("保存 3C 演出镜头")));Action->Modify();
        auto Saved=Shot;Saved.Phase=Action->Steps[Model->Choice->Phase].PhaseId;
        if(Action->CameraShots.IsValidIndex(Model->ShotIndex))Action->CameraShots[Model->ShotIndex]=Saved;
        else Model->ShotIndex=Action->CameraShots.Add(Saved);
        Action->MarkPackageDirty();
        Model->Notice=UEditorLoadingAndSavingUtils::SavePackages({Action->GetOutermost()},true) ? TEXT("镜头参数已保存到动作资产。") : TEXT("镜头保存失败，资产仍有未保存修改。");
    }
    void LoadLatest()
    {
        TArray<FString> Names;const FString Dir=FPaths::ProjectSavedDir()/TEXT("3C");IFileManager::Get().FindFiles(Names,*(Dir/TEXT("*.json")),true,false);
        Names.Sort([&](const FString& A,const FString& B){return IFileManager::Get().GetTimeStamp(*(Dir/A))>IFileManager::Get().GetTimeStamp(*(Dir/B));});
        if(Names.IsEmpty()){Model->Notice=TEXT("没有运行录制。请在运行调试页签中录制人物与相机后停止录制。");return;}
        Model->LoadRecording(Dir/Names[0]);WorldView->Frame();
    }
};
}
TSharedRef<SWidget> MakeReel3CWorkbench(TSharedRef<SWidget> Inspector) { return SNew(Reel3CPreview::SWorkbench,Inspector); }

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelWorkbenchPreviewTest,"REEL.Control.WorkbenchPreviewAssets",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FReelWorkbenchPreviewTest::RunTest(const FString&)
{
    using namespace Reel3CPreview;
    FModel Model;
    for(const TCHAR* Name:{TEXT("Anbi"),TEXT("Billy"),TEXT("Ellen")})
    {
        Model.SetMember(Name);
        if(!TestNotNull(TEXT("Preview roster loads"),Model.Member.Get()))return false;
        TestNotNull(TEXT("Preview uses actual skeletal mesh"),Model.Mesh->GetSkeletalMeshAsset());
        for(const auto& Action:Model.Member->Actions)
        {
            if(!Action || (Action->Kind!=EReelPartyAction::Basic && Action->Kind!=EReelPartyAction::Ultimate))continue;
            for(int32 Phase=0;Phase<Action->Steps.Num();++Phase)
            {
                if(!Action->Steps[Phase].SourceAnimation)continue;
                auto Choice=MakeShared<FChoice>();Choice->Action=Action;Choice->Phase=Phase;
                const int32 OriginalShots=Action->CameraShots.Num();
                Model.SetChoice(Choice);
                TestTrue(TEXT("Character and camera trajectories have matching samples"),Model.CharacterPath.Num()>2 && Model.CharacterPath.Num()==Model.CameraPath.Num());
                for(const auto& Point:Model.CameraPath)TestFalse(TEXT("Camera trajectory is finite"),Point.ContainsNaN());
                Model.Evaluate(Model.Duration*.5f);const FVector Middle=Model.Camera;
                Model.Evaluate(0);Model.Evaluate(Model.Duration*.5f);
                TestTrue(TEXT("Scrubbing is deterministic"),Model.Camera.Equals(Middle,.01f));
                TestEqual(TEXT("Preview never edits source camera shots"),Action->CameraShots.Num(),OriginalShots);
                break;
            }
        }
    }
    return true;
}
#endif
