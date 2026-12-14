#include "PartyCombat/ReelPartyAssetLibrary.h"
#include "Combat/ReelTargetingComponent.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "GameFramework/Volume.h"
#if WITH_EDITOR
#include "AI/ReelEnemyProjectile.h"
#include "Builders/CubeBuilder.h"
#include "Components/BrushComponent.h"
#include "PartyCombat/ReelBattleCompleteWidget.h"
#include "Components/Button.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#endif

bool UReelPartyAssetLibrary::BuildBoxVolume(AVolume* Volume, FVector Size)
{
#if WITH_EDITOR
    if (!Volume || Size.GetMin() <= 0.f) return false;
    auto* Builder=NewObject<UCubeBuilder>();
    Builder->X=Size.X;Builder->Y=Size.Y;Builder->Z=Size.Z;
    if (!Builder->Build(Volume->GetWorld(),Volume)) return false;
    Volume->GetBrushComponent()->BuildSimpleBrushCollision();
    Volume->MarkPackageDirty();
    return true;
#else
    return false;
#endif
}
#include "PartyCombat/ReelPartyAnimInstance.h"
#include "PartyCombat/ReelPartyHUD.h"
#include "PartyCombat/ReelPartyPlayerState.h"
#include "PartyCombat/ReelPartyComponent.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyActionAbility.h"
#include "PartyCombat/ReelFighterAttributeSet.h"
#include "PartyCombat/ReelTrainingEnemy.h"
#include "PartyCombat/ReelDazeComponent.h"
#include "Animation/ReelActionPresentationNotify.h"
#include "Animation/ReelSourcePresentation.h"
#include "Engine/StaticMesh.h"
#include "NiagaraSystem.h"
#include "Sound/SoundBase.h"
#include "AbilitySystem/ReelAbilitySystemComponent.h"
#include "AbilitySystem/ReelAttributeSet.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimMontage.h"
#include "Curves/CurveFloat.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Engine/LocalPlayer.h"
#include "EnhancedInputSubsystems.h"
#include "InputAction.h"
#include "Serialization/JsonSerializer.h"
#include "UObject/UnrealType.h"
#include "GameFramework/PlayerController.h"
#if WITH_EDITOR
#include "StaticMeshAttributes.h"
#include "MeshDescription.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "Animation/AnimBlueprint.h"
#include "Factories/AnimBlueprintFactory.h"
#include "Factories/AnimMontageFactory.h"
#include "Factories/CurveFactory.h"
#include "WidgetBlueprintFactory.h"
#include "WidgetBlueprint.h"
#include "WidgetBlueprintEditorUtils.h"
#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "AnimGraphNode_Root.h"
#include "AnimGraphNode_SequencePlayer.h"
#include "AnimGraphNode_BlendListByBool.h"
#include "AnimGraphNode_Slot.h"
#include "K2Node_VariableGet.h"
#include "EdGraph/EdGraphSchema.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Blueprint/WidgetTree.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "Components/ProgressBar.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "AI/ReelRWBYAIController.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardData.h"
#include "BehaviorTree/Composites/BTComposite_Sequence.h"
#include "BehaviorTree/Composites/BTComposite_Selector.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Bool.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Object.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Vector.h"
#include "AI/ReelBehaviorNodes.h"
#include "BehaviorTreeGraph.h"
#include "EdGraph/EdGraphSchema.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavigationSystem.h"
#include "NavigationData.h"
#include "Builders/CubeBuilder.h"
#include "ActorFactories/ActorFactory.h"
#include "Editor.h"

namespace
{
bool SavePartyAsset(UObject* Asset)
{
    if (!Asset) return false;
    Asset->MarkPackageDirty();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    return UPackage::SavePackage(Asset->GetOutermost(), Asset,
        *FPackageName::LongPackageNameToFilename(Asset->GetOutermost()->GetName(), FPackageName::GetAssetPackageExtension()), Args);
}
template<typename T> T* AddNode(UEdGraph* Graph, int32 X, int32 Y)
{
    auto* Node = NewObject<T>(Graph);
    Graph->AddNode(Node, false, false);
    Node->CreateNewGuid();
    Node->PostPlacedNewNode();
    Node->NodePosX = X;
    Node->NodePosY = Y;
    return Node;
}
UEdGraphPin* Output(UEdGraphNode* Node)
{
    for (auto* Pin : Node->Pins) if (Pin->Direction == EGPD_Output) return Pin;
    return nullptr;
}
}
#endif

UAnimBlueprint* UReelPartyAssetLibrary::BuildLocomotion(const FString& PackagePath, UAnimSequence* Idle, UAnimSequence* Run, UAnimSequence* Jump, UAnimSequence* Fall)
{
#if WITH_EDITOR
    if (!PackagePath.StartsWith(TEXT("/Game/REEL/PartyCombat/")) || !Idle || !Run || Idle->GetSkeleton() != Run->GetSkeleton()) return nullptr;
    if (auto* Existing = LoadObject<UAnimBlueprint>(nullptr, *PackagePath, nullptr, LOAD_NoWarn))
        return ConfigureJumpReentry(Existing, true) ? Existing : nullptr;
    auto* Factory = NewObject<UAnimBlueprintFactory>();
    Factory->ParentClass = UReelPartyAnimInstance::StaticClass();
    Factory->TargetSkeleton = Idle->GetSkeleton();
    auto& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
    auto* Blueprint = Cast<UAnimBlueprint>(Tools.CreateAsset(FPackageName::GetLongPackageAssetName(PackagePath),
        FPackageName::GetLongPackagePath(PackagePath), UAnimBlueprint::StaticClass(), Factory));
    if (!Blueprint) return nullptr;
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    UAnimGraphNode_Root* Root = nullptr;
    UEdGraph* Graph = nullptr;
    for (auto* Candidate : Graphs)
        for (UEdGraphNode* Node : Candidate->Nodes)
            if (auto* Result = Cast<UAnimGraphNode_Root>(Node)) { Root = Result; Graph = Candidate; }
    if (!Graph || !Root) return nullptr;
    auto* IdleNode = AddNode<UAnimGraphNode_SequencePlayer>(Graph, -700, 220);
    IdleNode->Node.SetSequence(Idle);
    IdleNode->Node.SetLoopAnimation(true);
    IdleNode->AllocateDefaultPins();
    auto* RunNode = AddNode<UAnimGraphNode_SequencePlayer>(Graph, -700, 0);
    RunNode->Node.SetSequence(Run);
    RunNode->Node.SetLoopAnimation(true);
    RunNode->AllocateDefaultPins();
    auto* Moving = AddNode<UK2Node_VariableGet>(Graph, -650, -150);
    Moving->VariableReference.SetSelfMember(GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance, bMoving));
    Moving->AllocateDefaultPins();
    auto* Blend = AddNode<UAnimGraphNode_BlendListByBool>(Graph, -350, 0);
    Blend->AllocateDefaultPins();
    auto* JumpNode = AddNode<UAnimGraphNode_SequencePlayer>(Graph, -700, 500);
    JumpNode->Node.SetSequence(Jump);
    JumpNode->Node.SetLoopAnimation(false);
    JumpNode->AllocateDefaultPins();
    auto* FallNode = AddNode<UAnimGraphNode_SequencePlayer>(Graph, -700, 700);
    FallNode->Node.SetSequence(Fall);
    FallNode->Node.SetLoopAnimation(true);
    FallNode->AllocateDefaultPins();
    auto* Rising = AddNode<UK2Node_VariableGet>(Graph, -700, 850);
    Rising->VariableReference.SetSelfMember(GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance, bRising));
    Rising->AllocateDefaultPins();
    auto* Air = AddNode<UK2Node_VariableGet>(Graph, -350, 850);
    Air->VariableReference.SetSelfMember(GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance, bInAir));
    Air->AllocateDefaultPins();
    auto* AirBlend = AddNode<UAnimGraphNode_BlendListByBool>(Graph, -350, 500);
    AirBlend->AllocateDefaultPins();
    auto* GroundAir = AddNode<UAnimGraphNode_BlendListByBool>(Graph, -50, 500);
    GroundAir->AllocateDefaultPins();
    auto* Slot = AddNode<UAnimGraphNode_Slot>(Graph, -50, 0);
    Slot->Node.SlotName = TEXT("DefaultSlot");
    Slot->AllocateDefaultPins();
    const auto* Schema = Graph->GetSchema();
    const bool bLinked = Schema->TryCreateConnection(Output(RunNode), Blend->FindPin(TEXT("BlendPose_0"))) &&
        Schema->TryCreateConnection(Output(IdleNode), Blend->FindPin(TEXT("BlendPose_1"))) &&
        Schema->TryCreateConnection(Output(Moving), Blend->FindPin(TEXT("bActiveValue"))) &&
        Schema->TryCreateConnection(Output(JumpNode), AirBlend->FindPin(TEXT("BlendPose_0"))) &&
        Schema->TryCreateConnection(Output(FallNode), AirBlend->FindPin(TEXT("BlendPose_1"))) &&
        Schema->TryCreateConnection(Output(Rising), AirBlend->FindPin(TEXT("bActiveValue"))) &&
        Schema->TryCreateConnection(Output(AirBlend), GroundAir->FindPin(TEXT("BlendPose_0"))) &&
        Schema->TryCreateConnection(Output(Blend), GroundAir->FindPin(TEXT("BlendPose_1"))) &&
        Schema->TryCreateConnection(Output(Air), GroundAir->FindPin(TEXT("bActiveValue"))) &&
        Schema->TryCreateConnection(Output(GroundAir), Slot->FindPin(TEXT("Source"))) &&
        Schema->TryCreateConnection(Output(Slot), Root->FindPin(TEXT("Result")));
    Root->NodePosX = 250;
    FKismetEditorUtilities::CompileBlueprint(Blueprint);
    if (!bLinked || Blueprint->Status == BS_Error || !ConfigureJumpReentry(Blueprint, true)) return nullptr;
    return Blueprint;
#else
    return nullptr;
#endif
}
bool UReelPartyAssetLibrary::TrimEnemyAnimationTail(UAnimSequence* Animation, float SourceEndSeconds)
{
#if WITH_EDITOR
    if (!Animation || !Animation->GetPathName().StartsWith(TEXT("/Game/Enemies/RWBY/")) ||
        !FMath::IsFinite(SourceEndSeconds) || SourceEndSeconds <= 0.f) return false;
    const auto* Model = Animation->GetDataModel();
    if (!Model) return false;
    const int32 LastFrame = Model->GetFrameRate().AsFrameNumber(SourceEndSeconds + .0001f).Value;
    const int32 OldFrames = Model->GetNumberOfFrames();
    if (LastFrame <= 0 || LastFrame > OldFrames) return false;
    if (LastFrame == OldFrames) return true;
    TArray<FName> TrackNames;
    Model->GetBoneTrackNames(TrackNames);
    TArray<TArray<FTransform>> RetainedTracks;
    TArray<FFrameNumber> Frames;
    for (int32 Frame = 0; Frame <= LastFrame; ++Frame) Frames.Add(FFrameNumber(Frame));
    for (FName Name : TrackNames) Model->GetBoneTrackTransforms(Name, Frames, RetainedTracks.AddDefaulted_GetRef());
    Animation->Modify();
    auto& Controller = Animation->GetController();
    Controller.OpenBracket(FText::FromString(TEXT("Remove imported RWBY animation padding")));
    Controller.ResizeInFrames(FFrameNumber(LastFrame), FFrameNumber(LastFrame), FFrameNumber(OldFrames));
    // Explicitly retain original frame samples: changing duration alone can resample old tracks.
    for (int32 Index = 0; Index < TrackNames.Num(); ++Index)
    {
        TArray<FVector3f> Positions, Scales;
        TArray<FQuat4f> Rotations;
        for (const auto& Transform : RetainedTracks[Index])
        {
            Positions.Add(FVector3f(Transform.GetTranslation()));
            Rotations.Add(FQuat4f(Transform.GetRotation()));
            Scales.Add(FVector3f(Transform.GetScale3D()));
        }
        Controller.SetBoneTrackKeys(TrackNames[Index], Positions, Rotations, Scales);
    }
    Controller.CloseBracket();
    Animation->PostEditChange();
    return SavePartyAsset(Animation);
#else
    return false;
#endif
}
UAnimMontage* UReelPartyAssetLibrary::BuildMontage(const FString& PackagePath, UAnimSequence* Animation)
{
#if WITH_EDITOR
    if (!PackagePath.StartsWith(TEXT("/Game/REEL/PartyCombat/")) || !Animation) return nullptr;
    auto* Montage = LoadObject<UAnimMontage>(nullptr, *PackagePath, nullptr, LOAD_NoWarn);
    if (!Montage)
    {
        auto* Factory = NewObject<UAnimMontageFactory>();
        Factory->TargetSkeleton = Animation->GetSkeleton();
        Factory->SourceAnimation = Animation;
        auto& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
        Montage = Cast<UAnimMontage>(Tools.CreateAsset(FPackageName::GetLongPackageAssetName(PackagePath),
            FPackageName::GetLongPackagePath(PackagePath), UAnimMontage::StaticClass(), Factory));
    }
    if (!Montage) return nullptr;
    // Persistent editor montages require a populated data model, not a duplicated transient montage.
    Montage->SetSkeleton(Animation->GetSkeleton());
    Montage->SlotAnimTracks.SetNum(1);
    auto& Track = Montage->SlotAnimTracks[0];
    Track.SlotName = TEXT("DefaultSlot");
    Track.AnimTrack.AnimSegments.Reset();
    FAnimSegment Segment;
    Segment.SetAnimReference(Animation, true);
    Track.AnimTrack.AnimSegments.Add(Segment);
    Montage->SetCompositeLength(Animation->GetPlayLength());
    UAnimMontageFactory::EnsureStartingSection(Montage);
    Montage->BlendIn.SetBlendTime(.08f);
    Montage->BlendOut.SetBlendTime(.1f);
    Montage->PostEditChange();
    return SavePartyAsset(Montage) ? Montage : nullptr;
#else
    return nullptr;
#endif
}
bool UReelPartyAssetLibrary::RegisterHUDWidget(UBlueprint* Blueprint, FName WidgetName)
{
#if WITH_EDITOR
    UWidgetBlueprint* WidgetBlueprint = Cast<UWidgetBlueprint>(Blueprint);
    if (!WidgetBlueprint || !WidgetBlueprint->WidgetTree || !WidgetBlueprint->WidgetTree->FindWidget(WidgetName))
    {
        return false;
    }
    // Python-created designer widgets bypass ConstructWidget's persistent variable registration.
    // Access the engine-owned map in C++; its UPROPERTY is not exposed in every Python build.
    WidgetBlueprint->Modify();
    if (!WidgetBlueprint->WidgetVariableNameToGuidMap.Contains(WidgetName))
    {
        WidgetBlueprint->WidgetVariableNameToGuidMap.Add(WidgetName, FGuid::NewGuid());
    }
    return true;
#else
    return false;
#endif
}

bool UReelPartyAssetLibrary::DeleteHUDWidgets(UBlueprint* Blueprint, const TArray<FName>& WidgetNames)
{
#if WITH_EDITOR
    auto* WidgetBlueprint = Cast<UWidgetBlueprint>(Blueprint);
    if (!WidgetBlueprint || !WidgetBlueprint->WidgetTree ||
        !WidgetBlueprint->GetPathName().StartsWith(TEXT("/Game/REEL/PartyCombat/UI/")))
    {
        return false;
    }
    TSet<UWidget*> Widgets;
    for (const FName Name : WidgetNames)
    {
        if (auto* Widget = WidgetBlueprint->WidgetTree->FindWidget(Name))
        {
            // This authoring operation removes obsolete leaves only, never functional groups.
            if (Widget == WidgetBlueprint->WidgetTree->RootWidget || Cast<UPanelWidget>(Widget)) return false;
            Widgets.Add(Widget);
        }
    }
    // Use the designer deletion path so bindings, variable GUIDs and saved subobjects are cleaned too.
    FWidgetBlueprintEditorUtils::DeleteWidgets(WidgetBlueprint, Widgets,
        FWidgetBlueprintEditorUtils::EDeleteWidgetWarningType::DeleteSilently);
    for (const FName Name : WidgetNames)
    {
        if (WidgetBlueprint->WidgetTree->FindWidget(Name)) return false;
    }
    return true;
#else
    return false;
#endif
}

UBlueprint* UReelPartyAssetLibrary::BuildHUD(const FString& PackagePath, UTexture2D* AttackIcon, UTexture2D* DodgeIcon, UTexture2D* SpecialIcon, UTexture2D* UltimateIcon, const TMap<FName, UTexture2D*>& Skins)
{
#if WITH_EDITOR
    if (!PackagePath.StartsWith(TEXT("/Game/REEL/PartyCombat/"))) return nullptr;
    if (auto* Existing = LoadObject<UWidgetBlueprint>(nullptr, *PackagePath, nullptr, LOAD_NoWarn)) return Existing;
    auto* Factory = NewObject<UWidgetBlueprintFactory>();
    Factory->ParentClass = UReelPartyHUDWidget::StaticClass();
    auto& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
    auto* BP = Cast<UWidgetBlueprint>(Tools.CreateAsset(FPackageName::GetLongPackageAssetName(PackagePath),
        FPackageName::GetLongPackagePath(PackagePath), UWidgetBlueprint::StaticClass(), Factory));
    if (!BP) return nullptr;
    auto* Tree = BP->WidgetTree.Get();
    auto* Canvas = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("CombatLayout"));
    Tree->RootWidget = Canvas;
    const auto Place = [Canvas](UWidget* Widget, FVector2D Position, FVector2D Size, FVector2D Anchor = FVector2D::ZeroVector)
    {
        auto* Slot = Canvas->AddChildToCanvas(Widget);
        Slot->SetAnchors(FAnchors(Anchor.X, Anchor.Y));
        Slot->SetPosition(Position);
        Slot->SetSize(Size);
    };
    const auto Text = [&](FName Name, const FString& Value, FVector2D Position, FVector2D Size, int32 FontSize, FVector2D Anchor = FVector2D::ZeroVector)
    {
        auto* Widget = Tree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
        Widget->SetText(FText::FromString(Value));
        FSlateFontInfo Font = Widget->GetFont();
        Font.Size = FontSize;
        Widget->SetFont(Font);
        Widget->SetShadowOffset(FVector2D(1, 2));
        Widget->SetShadowColorAndOpacity(FLinearColor(0, 0, 0, 1));
        Place(Widget, Position, Size, Anchor);
    };
    const auto Bar = [&](FName Name, FVector2D Position, FVector2D Size, FLinearColor Color, FVector2D Anchor = FVector2D::ZeroVector)
    {
        auto* Widget = Tree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), Name);
        Widget->SetFillColorAndOpacity(Color);
        Widget->SetPercent(1.f);
        FProgressBarStyle Style = Widget->GetWidgetStyle();
        const bool bHealth = Name.ToString().Contains(TEXT("Health"));
        if (UTexture2D* Texture = Skins.FindRef(bHealth ? TEXT("HealthFill") : TEXT("MeterFill")))
        {
            Style.FillImage.SetResourceObject(Texture);
            Style.FillImage.DrawAs = ESlateBrushDrawType::Image;
            Style.FillImage.TintColor = FSlateColor(FLinearColor::White);
        }
        if (UTexture2D* Texture = Skins.FindRef(TEXT("HealthBg")))
        {
            Style.BackgroundImage.SetResourceObject(Texture);
            Style.BackgroundImage.DrawAs = ESlateBrushDrawType::Image;
            Style.BackgroundImage.TintColor = FSlateColor(FLinearColor(.04f, .04f, .04f, .85f));
        }
        Widget->SetWidgetStyle(Style);
        Widget->SetBarFillStyle(EProgressBarFillStyle::Scale);
        Place(Widget, Position, Size, Anchor);
    };
    const auto Picture = [&](FName Name, UTexture2D* Texture, FVector2D Position, FVector2D Size, FVector2D Anchor = FVector2D::ZeroVector)
    {
        auto* Widget = Tree->ConstructWidget<UImage>(UImage::StaticClass(), Name);
        Widget->SetBrushFromTexture(Texture);
        Place(Widget, Position, Size, Anchor);
        return Widget;
    };
    for (int32 Index = 0; Index < 3; ++Index)
    {
        const FString Prefix = FString::Printf(TEXT("Member%d"), Index);
        const float X = 24.f + Index * 236.f;
        auto* Frame = Picture(FName(Prefix + TEXT("Frame")), Skins.FindRef(TEXT("HealthBg")), FVector2D(X, 24), FVector2D(224, 80));
        Frame->SetColorAndOpacity(FLinearColor(.025f, .025f, .025f, .9f));
        auto* Portrait = Tree->ConstructWidget<UImage>(UImage::StaticClass(), FName(Prefix + TEXT("Portrait")));
        Place(Portrait, FVector2D(X + 4, 28), FVector2D(58, 58));
        Bar(FName(Prefix + TEXT("Health")), FVector2D(X+70, 50), FVector2D(146, 11), FLinearColor(.6f, 1.f, .1f));
        Bar(FName(Prefix + TEXT("Energy")), FVector2D(X+70, 65), FVector2D(146, 5), FLinearColor(.1f, .8f, 1.f));
        Text(FName(Prefix + TEXT("Values")), TEXT(""), FVector2D(X+4, 88), FVector2D(224, 20), 10);
    }
    Text(TEXT("HitCount"), TEXT(""), FVector2D(28, 142), FVector2D(300, 55), 32);
    Text(TEXT("TargetText"), TEXT("训练目标"), FVector2D(0, 0), FVector2D(230, 22), 12);
    Bar(TEXT("TargetHealth"), FVector2D(0, 26), FVector2D(180, 9), FLinearColor(.6f, 1.f, .1f));
    Bar(TEXT("TargetDaze"), FVector2D(0, 39), FVector2D(180, 5), FLinearColor(1.f, .7f, .08f));
    auto* TargetPanel = Tree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("TargetPanel"));
    Place(TargetPanel, FVector2D(700, 250), FVector2D(230, 52));
    for (const TCHAR* Name : {TEXT("TargetText"), TEXT("TargetHealth"), TEXT("TargetDaze")})
    {
        auto* Child = Tree->FindWidget(Name);
        auto* PreviousSlot = Cast<UCanvasPanelSlot>(Child->Slot);
        const auto Position = PreviousSlot->GetPosition();
        const auto Size = PreviousSlot->GetSize();
        Child->RemoveFromParent();
        auto* NewSlot = TargetPanel->AddChildToCanvas(Child);
        NewSlot->SetPosition(Position);
        NewSlot->SetSize(Size);
    }
    Picture(TEXT("EnemyDirection"), Skins.FindRef(TEXT("Arrow")), FVector2D(0, 0), FVector2D(34, 34));
    Text(TEXT("SupportText"), TEXT("支援点  6 / 6"), FVector2D(28, -60), FVector2D(320, 32), 21, FVector2D(0, 1));
    Text(TEXT("ChainText"), TEXT(""), FVector2D(-400, -170), FVector2D(850, 38), 21, FVector2D(.5f, 1));
    Text(TEXT("MoveHint"), TEXT("WASD 移动 · F 跳跃 · Space / C 切人"), FVector2D(28, -94), FVector2D(550, 25), 14, FVector2D(0, 1));
    UTexture2D* Icons[] = {DodgeIcon, AttackIcon, SpecialIcon, UltimateIcon};
    const TCHAR* Labels[] = {TEXT("右键  闪避"), TEXT("左键  普攻"), TEXT("E  特殊技"), TEXT("Q  终结技")};
    for (int32 Index = 0; Index < 4; ++Index)
    {
        const FVector2D Positions[] = {FVector2D(-330,-115), FVector2D(-210,-145), FVector2D(-105,-115), FVector2D(-110,-255)};
        const FVector2D Position = Positions[Index];
        Picture(FName(*FString::Printf(TEXT("ActionFrame%d"), Index)), Skins.FindRef(TEXT("ButtonFrame")), Position-FVector2D(7,7), FVector2D(90,90), FVector2D(1,1));
        auto* Icon = Tree->ConstructWidget<UImage>(UImage::StaticClass(), FName(*FString::Printf(TEXT("ActionIcon%d"), Index)));
        Icon->SetBrushFromTexture(Icons[Index]);
        Place(Icon, Position, FVector2D(76, 76), FVector2D(1, 1));
        Text(FName(*FString::Printf(TEXT("ActionLabel%d"), Index)), Labels[Index], Position+FVector2D(-2,80), FVector2D(115, 26), 13, FVector2D(1, 1));
    }
    Text(TEXT("AirHint"), TEXT(""), FVector2D(-380, -305), FVector2D(370, 25), 15, FVector2D(1,1));
    FKismetEditorUtilities::CompileBlueprint(BP);
    return BP->Status != BS_Error && SavePartyAsset(BP) ? BP : nullptr;
#else
    return nullptr;
#endif
}
FString UReelPartyAssetLibrary::InspectPartyWorld()
{
    FString Result;
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        UWorld* World = Context.World();
        if (!World || (World->WorldType != EWorldType::PIE && World->WorldType != EWorldType::Game)) continue;
        Result += FString::Printf(TEXT("World=%s NetMode=%d\n"), *World->GetName(), int32(World->GetNetMode()));
        for (TActorIterator<AReelPartyPlayerState> It(World); It; ++It)
        {
            const auto* Party = It->GetParty();
            Result += FString::Printf(TEXT("Party members=%d current=%d points=%d\n"), Party->Members.Num(), Party->CurrentIndex, Party->AssistPoints);
            for (const AReelPartyMemberState* Member : Party->Members)
                if (Member) Result += FString::Printf(TEXT("%s avatar=%s presence=%d HP=%.1f E=%.1f Q=%.1f abilities=%d action=%s\n"),
                    Member->Definition ? *Member->Definition->MemberId.ToString() : TEXT("pending"),
                    *GetNameSafe(Member->Avatar), int32(Member->Presence), Member->GetAttributes()->GetCurrentHealth(),
                    Member->GetResources()->GetEnergy(), Member->GetResources()->GetDecibels(), Member->GetASC()->GetActivatableAbilities().Num(),
                    *GetNameSafe(Member->Avatar ? Member->Avatar->GetAction() : nullptr));
        }
        int32 Targets = 0, Controlled = 0;
        for (TActorIterator<AReelTrainingEnemy> It(World); It; ++It) { ++Targets; if (It->GetController()) ++Controlled; }
        Result += FString::Printf(TEXT("Targets=%d WithAIController=%d\n"), Targets, Controlled);
    }
    return Result;
}
bool UReelPartyAssetLibrary::PreviewInput(FName ActionName)
{
#if WITH_EDITOR
    const TSet<FName> Allowed = {TEXT("Attack"), TEXT("Dodge"), TEXT("Special"), TEXT("Ultimate"), TEXT("Next"), TEXT("Previous"), TEXT("CancelChain"), TEXT("Jump"),
        TEXT("CameraHit"),TEXT("CameraHeavy"),TEXT("CameraParry"),TEXT("CameraChain"),TEXT("CameraRanged"),TEXT("CameraLook"),TEXT("CameraClearWave"),TEXT("CameraClickReturn"),TEXT("CameraRefill"),TEXT("CameraProjectiles")};
    if (!Allowed.Contains(ActionName) && ActionName!=TEXT("CameraLock")) return false;
    for (const auto& Context : GEngine->GetWorldContexts())
    {
        UWorld* World = Context.World();
        if (!World || World->WorldType != EWorldType::PIE) continue;
        auto* Player = World->GetFirstPlayerController();
        if (!Player || !Player->IsLocalController() || !Player->GetLocalPlayer()) continue;
        if (ActionName.ToString().StartsWith(TEXT("Camera")))
        {
            // Editor-only render calibration. Invokes the production feedback /
            // QTE paths in a disposable local PIE world; no persistent writes.
            auto* Fighter=Cast<AReelPartyCharacter>(Player->GetPawn());
            auto* Member=Fighter ? Fighter->GetMember() : nullptr;
            if (!Member || !Fighter->HasAuthority()) return false;
            if (ActionName==TEXT("CameraLock"))
            {
                auto* Targeting = Fighter->FindComponentByClass<UReelTargetingComponent>();
                if (!Targeting || World->GetNetMode()!=NM_Standalone) return false;
                Targeting->ToggleLock();
                return true;
            }
            if (ActionName==TEXT("CameraProjectiles"))
            {
                if (World->GetNetMode()!=NM_Standalone) return false;
                // Disposable editor visual probe, no damage spec and no saved assets.
                // The fixture's real enemy ability still supplies the assist opportunity.
                int32 Spawned=0;
                for(float Side : {-65.f,65.f})
                {
                    const FVector Start=Fighter->GetActorLocation()+Fighter->GetActorForwardVector()*600.f+
                        Fighter->GetActorRightVector()*Side+FVector(0,0,30);
                    const FTransform Pose((-Fighter->GetActorForwardVector()).Rotation(),Start);
                    auto* Bullet=World->SpawnActor<AReelEnemyProjectile>(AReelEnemyProjectile::StaticClass(),Pose);
                    if(Bullet){Bullet->SetLifeSpan(8.f);++Spawned;}
                }
                return Spawned==2;
            }
            if (ActionName==TEXT("CameraRefill"))
            {
                if (World->GetNetMode()!=NM_Standalone) return false;
                Member->AddResources(100.f,3000.f);
                return true;
            }
            if (ActionName==TEXT("CameraLook"))
            {
                if (auto* Feedback=UReelCombatFeedbackComponent::Find(Player)) Feedback->NotifyLookInput(45.f);
                FRotator Look=Player->GetControlRotation();
                Look.Yaw+=45.f;
                Player->SetControlRotation(Look);
                return true;
            }
            if (ActionName==TEXT("CameraRanged")) return Member->ActivateAction(EReelPartyAction::Ranged);
            if (ActionName==TEXT("CameraClickReturn"))
            {
                // Integration probe: route a pointer through the actual Slate
                // hit-test path, not a direct call to the button's delegate.
                for (TObjectIterator<UReelBattleCompleteWidget> It; It; ++It)
                {
                    if (It->GetWorld()!=World || !It->IsActivated()) continue;
                    auto* Button=Cast<UButton>(It->GetWidgetFromName(TEXT("BattleCompleteButton")));
                    if (!Button || !Button->GetIsEnabled() || !Button->GetCachedWidget()) return false;
                    const FGeometry& Geometry=Button->GetCachedGeometry();
                    const FVector2D Position=Geometry.LocalToAbsolute(Geometry.GetLocalSize()*.5f);
                    auto& Slate=FSlateApplication::Get();
                    const FWidgetPath Path=Slate.LocateWindowUnderMouse(Position,Slate.GetTopLevelWindows());
                    if (!Path.IsValid() || !Path.ContainsWidget(Button->GetCachedWidget().Get())) return false;
                    const FPointerEvent Down(0,Position,Position,{EKeys::LeftMouseButton},EKeys::LeftMouseButton,0,FModifierKeysState());
                    const FPointerEvent Up(0,Position,Position,{},EKeys::LeftMouseButton,0,FModifierKeysState());
                    // The editor may be behind another app during automation;
                    // synthesize hover on the independently hit-tested path.
                    Slate.RoutePointerMoveEvent(Path,Up,true);
                    const bool bDown=Slate.ProcessMouseButtonDownEvent(Path.GetWindow()->GetNativeWindow(),Down);
                    UE_LOG(LogTemp,Display,TEXT("REEL return pointer probe: pressed=%d handled=%d"),Button->IsPressed(),bDown);
                    return Slate.ProcessMouseButtonUpEvent(Up) && bDown;
                }
                return false;
            }
            if (ActionName==TEXT("CameraClearWave"))
            {
                TArray<TWeakObjectPtr<AReelTrainingEnemy>> Enemies;
                for (TActorIterator<AReelTrainingEnemy> It(World); It; ++It) Enemies.Add(*It);
                for (auto Weak : Enemies)
                {
                    if (auto* Enemy = Weak.Get())
                    {
                        FGameplayEventData Event;
                        Event.EventTag = ReelTags::Event_Death;
                        Event.Instigator = Fighter;
                        UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(Enemy, Event.EventTag, Event);
                    }
                }
                return !Enemies.IsEmpty();
            }
            AReelTrainingEnemy* Target=nullptr;
            float Best=TNumericLimits<float>::Max();
            for (TActorIterator<AReelTrainingEnemy> It(World);It;++It)
            {
                const float Distance=FVector::DistSquared(It->GetActorLocation(),Fighter->GetActorLocation());
                if (Distance<Best)
                {
                    Best=Distance;
                    Target=*It;
                }
            }
            if (!Target) return false;
            if (ActionName==TEXT("CameraChain"))
            {
                auto* Daze=Target->FindComponentByClass<UReelDazeComponent>();
                if (!Daze || !Member->GetParty()) return false;
                Daze->AddDaze(Member->GetASC(),100000.f);
                return Member->GetParty()->TryStartChain(Daze,Member,Member->NextActionInstance());
            }
            FReelCombatFeedbackMessage Message;
            Message.Player=Player;
            Message.Source=Fighter;
            Message.Target=Target;
            Message.Action=Member->NextActionInstance();
            Message.Kind=ActionName==TEXT("CameraParry") ? EReelCombatFeedback::Parry :
                ActionName==TEXT("CameraHeavy") ? EReelCombatFeedback::HeavyHit : EReelCombatFeedback::Hit;
            if (ActionName==TEXT("CameraParry"))
                Fighter->PlayDeflectSuccess(Fighter->GetActorLocation()+Fighter->GetActorForwardVector()*110.f+FVector(0,0,35.f));
            Member->ConfirmCombatFeedback(Message);
            return true;
        }
        auto* Subsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(Player->GetLocalPlayer());
        auto* Action = LoadObject<UInputAction>(nullptr, *FString::Printf(TEXT("/Game/REEL/PartyCombat/Input/IA_%s"), *ActionName.ToString()));
        if (!Subsystem || !Action) return false;
        Player->SetInputMode(FInputModeGameOnly());
        Subsystem->InjectInputVectorForAction(Action, FVector(1, 0, 0), {}, {});
        return true;
    }
#endif
    return false;
}

FString UReelPartyAssetLibrary::PrepareRWBYAI()
{
#if WITH_EDITOR
    UWorld* World = GEditor->GetEditorWorldContext().World();
    if (!World || World->GetPackage()->GetName() != TEXT("/Game/REEL/Maps/PartyCombatYard"))
        return TEXT("Wrong map");
    const FString BBPath = TEXT("/Game/REEL/PartyCombat/Enemies/AI/BB_RWBYEnemy");
    auto* BB = LoadObject<UBlackboardData>(nullptr, *BBPath, nullptr, LOAD_NoWarn);
    if (!BB)
    {
        BB = NewObject<UBlackboardData>(CreatePackage(*BBPath), TEXT("BB_RWBYEnemy"), RF_Public | RF_Standalone | RF_Transactional);
        FAssetRegistryModule::AssetCreated(BB);
    }
    const FString BTPath = TEXT("/Game/REEL/PartyCombat/Enemies/AI/BT_RWBYEnemy");
    auto* Tree = LoadObject<UBehaviorTree>(nullptr, *BTPath, nullptr, LOAD_NoWarn);
    if (!Tree)
    {
        Tree = NewObject<UBehaviorTree>(CreatePackage(*BTPath), TEXT("BT_RWBYEnemy"), RF_Public | RF_Standalone | RF_Transactional);
        FAssetRegistryModule::AssetCreated(Tree);
    }
    Tree->BlackboardAsset = BB;
    BB->Keys.Reset();
    for (const FName Key : {TEXT("Disabled"),TEXT("Attacking"),TEXT("ReturningHome"),TEXT("HasTarget"),TEXT("NeedsChase"),TEXT("TooClose"),TEXT("CanAttack")})
    {
        auto& Entry=BB->Keys.AddDefaulted_GetRef();Entry.EntryName=Key;
        Entry.KeyType=NewObject<UBlackboardKeyType_Bool>(BB);
    }
    for (const FName Key : {TEXT("TargetActor"),TEXT("SelectedAction")})
    {
        auto& Entry=BB->Keys.AddDefaulted_GetRef();Entry.EntryName=Key;
        auto* Type=NewObject<UBlackboardKeyType_Object>(BB);Type->BaseClass=UObject::StaticClass();Entry.KeyType=Type;
    }
    auto& Home=BB->Keys.AddDefaulted_GetRef();Home.EntryName=TEXT("HomeLocation");Home.KeyType=NewObject<UBlackboardKeyType_Vector>(BB);
    auto* Root = NewObject<UBTComposite_Selector>(Tree, NAME_None, RF_Transactional);
    Root->Services.Add(NewObject<UReelBTService_EnemyState>(Tree));
    const auto Branch=[Tree,Root](EReelEnemyTask Kind,FName Key,bool Expected,const TCHAR* Label)
    {
        auto& Child=Root->Children.AddDefaulted_GetRef();
        auto* Task=NewObject<UReelBTTask_RWBYCombat>(Tree);Task->Branch=Kind;Task->NodeName=Label;Child.ChildTask=Task;
        if (!Key.IsNone())
        {
            auto* Gate=NewObject<UReelBTDecorator_CombatFlag>(Tree);Gate->Configure(Key,Expected);Child.Decorators.Add(Gate);
        }
    };
    Branch(EReelEnemyTask::Disabled,TEXT("Disabled"),true,TEXT("Disabled: stop movement"));
    Branch(EReelEnemyTask::AttackActive,TEXT("Attacking"),true,TEXT("Wait for active GAS attack"));
    Branch(EReelEnemyTask::ReturnHome,TEXT("ReturningHome"),true,TEXT("Return to home"));
    Branch(EReelEnemyTask::Idle,TEXT("HasTarget"),false,TEXT("Idle / acquire target"));
    Branch(EReelEnemyTask::Chase,TEXT("NeedsChase"),true,TEXT("Pursue target actor"));
    Branch(EReelEnemyTask::Retreat,TEXT("TooClose"),true,TEXT("Retreat to attack range"));
    Branch(EReelEnemyTask::Attack,TEXT("CanAttack"),true,TEXT("Activate selected GAS attack"));
    Branch(EReelEnemyTask::Ready,NAME_None,true,TEXT("Face target / await attack turn"));
    Tree->RootNode = Root;
    // Rebuild the editable graph too; otherwise opening a stale one can overwrite the runtime tree.
    auto* Graph=Cast<UBehaviorTreeGraph>(FBlueprintEditorUtils::CreateNewGraph(Tree,
        MakeUniqueObjectName(Tree,UBehaviorTreeGraph::StaticClass(),TEXT("BehaviorTreeGraph")),
        UBehaviorTreeGraph::StaticClass(),GetDefault<UBehaviorTreeGraph>()->Schema));
    Tree->BTGraph=Graph;
    Graph->LockUpdates();
    Graph->GetSchema()->CreateDefaultNodesForGraph(*Graph);
    Graph->OnCreated();Graph->Initialize();
    // AutoArrange requires live Slate node widgets. Author coordinates without opening an editor tab.
    for (int32 Index=0;Index<Graph->Nodes.Num();++Index)
    {
        Graph->Nodes[Index]->NodePosX=Index<2 ? 0 : (Index-2)*320-960;
        Graph->Nodes[Index]->NodePosY=Index<2 ? Index*160 : 400;
    }
    Graph->UnlockUpdates();
    Graph->UpdateAsset();
    if (!SavePartyAsset(BB) || !SavePartyAsset(Tree)) return TEXT("Save failed");
    ANavMeshBoundsVolume* Bounds = nullptr;
    for (TActorIterator<ANavMeshBoundsVolume> It(World); It; ++It)
        if (It->GetActorLabel() == TEXT("REEL_PartyAINavigation")) Bounds = *It;
    if (!Bounds) Bounds = World->SpawnActor<ANavMeshBoundsVolume>(FVector(1000,1600,0), FRotator::ZeroRotator);
    Bounds->SetActorLabel(TEXT("REEL_PartyAINavigation"));
    auto* Builder = NewObject<UCubeBuilder>(GetTransientPackage());
    Builder->X = 12000.f;
    Builder->Y = 12000.f;
    Builder->Z = 2000.f;
    UActorFactory::CreateBrushForVolumeActor(Bounds, Builder);
    Bounds->SetIsSpatiallyLoaded(false);
    Bounds->MarkPackageDirty();
    if (auto* Nav = UNavigationSystemV1::GetCurrent(World))
    {
        // Python commandlets load the map asynchronously but do not run the editor
        // frame that normally releases this load lock before an explicit Build.
        FlushAsyncLoading();
        Nav->RemoveNavigationBuildLock(ENavigationBuildLock::AsyncLoadLock, UNavigationSystemV1::ELockRemovalRebuildAction::NoRebuild);
        Nav->OnNavigationBoundsUpdated(Bounds);
        Nav->Build();
        // Commandlet authoring must not serialize the level while tile jobs are pending.
        for (TActorIterator<ANavigationData> It(World);It;++It)
        {
            It->EnsureBuildCompletion();
            It->MarkPackageDirty();
        }
    }
    return TEXT("/Game/REEL/PartyCombat/Enemies/AI/BT_RWBYEnemy");
#else
    return TEXT("Editor only");
#endif
}

bool UReelPartyAssetLibrary::ConfigureJumpReentry(UAnimBlueprint* Blueprint, bool bApply)
{
#if WITH_EDITOR
    if (!Blueprint || !Blueprint->GetPathName().StartsWith(TEXT("/Game/REEL/PartyCombat/"))) return false;
    // UE 5.8 exposes this editor option through reflection (the engine property name contains a typo).
    // Reset both levels: a new flight must reset the rise/fall subtree as well as its one-shot jump player.
    auto* Mode = FindFProperty<FEnumProperty>(FAnimNode_BlendListBase::StaticStruct(), TEXT("ChildUpateMode"));
    if (!Mode) return false;
    TArray<UAnimGraphNode_BlendListByBool*> AirNodes;
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    for (auto* Graph : Graphs)
        for (UEdGraphNode* Node : Graph->Nodes)
            if (auto* Blend = Cast<UAnimGraphNode_BlendListByBool>(Node))
                if (auto* Active = Blend->FindPin(TEXT("bActiveValue")))
                    for (auto* Link : Active->LinkedTo)
                        if (auto* Variable = Cast<UK2Node_VariableGet>(Link->GetOwningNode()))
                            if (Variable->GetVarName() == GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance, bInAir) ||
                                Variable->GetVarName() == GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance, bRising) ||
                                Variable->GetVarName() == GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance, bLanding))
                                AirNodes.AddUnique(Blend);
    if (AirNodes.Num() != 2) return false;
    if (bApply) Blueprint->Modify();
    for (auto* Blend : AirNodes)
    {
        void* Value = Mode->ContainerPtrToValuePtr<void>(&Blend->Node);
        if (bApply)
        {
            Blend->Modify();
            Mode->GetUnderlyingProperty()->SetIntPropertyValue(Value, static_cast<int64>(EBlendListChildUpdateMode::ResetChildOnActivate));
        }
        if (Mode->GetUnderlyingProperty()->GetSignedIntPropertyValue(Value) != static_cast<int64>(EBlendListChildUpdateMode::ResetChildOnActivate)) return false;
    }
    if (!bApply) return true;
    FKismetEditorUtilities::CompileBlueprint(Blueprint);
    return Blueprint->Status != BS_Error && SavePartyAsset(Blueprint);
#else
    return false;
#endif
}

UCurveFloat* UReelPartyAssetLibrary::BuildAttackTravel(const FString& PackagePath, const TArray<FVector2D>& Keys)
{
#if WITH_EDITOR
    if (!PackagePath.StartsWith(TEXT("/Game/REEL/PartyCombat/")) || Keys.Num()<2) return nullptr;
    auto* Curve=LoadObject<UCurveFloat>(nullptr,*PackagePath,nullptr,LOAD_NoWarn);
    if (!Curve)
    {
        auto* Factory=NewObject<UCurveFactory>();
        Factory->CurveClass=UCurveFloat::StaticClass();
        auto& Tools=FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
        Curve=Cast<UCurveFloat>(Tools.CreateAsset(FPackageName::GetLongPackageAssetName(PackagePath),
            FPackageName::GetLongPackagePath(PackagePath),UCurveFloat::StaticClass(),Factory));
    }
    if (!Curve) return nullptr;
    Curve->Modify();
    Curve->FloatCurve.Reset();
    for (const auto& Key : Keys)
    {
        const auto Handle=Curve->FloatCurve.AddKey(Key.X,Key.Y);
        Curve->FloatCurve.SetKeyInterpMode(Handle,RCIM_Linear);
    }
    return SavePartyAsset(Curve) ? Curve : nullptr;
#else
    return nullptr;
#endif
}

bool UReelPartyAssetLibrary::ConfigureLanding(UAnimBlueprint* Blueprint, UAnimSequence* Landing)
{
#if WITH_EDITOR
    if (!Blueprint || !Landing || !Blueprint->GetPathName().StartsWith(TEXT("/Game/REEL/PartyCombat/")) ||
        Blueprint->TargetSkeleton != Landing->GetSkeleton()) return false;
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    UAnimGraphNode_BlendListByBool* GroundAir = nullptr;
    UAnimGraphNode_BlendListByBool* RiseFall = nullptr;
    UAnimGraphNode_BlendListByBool* LandingBlend = nullptr;
    UK2Node_VariableGet* Rising = nullptr;
    for (auto* Graph : Graphs)
        for (UEdGraphNode* Node : Graph->Nodes)
            if (auto* Blend = Cast<UAnimGraphNode_BlendListByBool>(Node))
                if (auto* Pin = Blend->FindPin(TEXT("bActiveValue")))
                    for (auto* Link : Pin->LinkedTo)
                        if (auto* Variable = Cast<UK2Node_VariableGet>(Link->GetOwningNode()))
                        {
                            if (Variable->GetVarName() == GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,bInAir)) GroundAir=Blend;
                            if (Variable->GetVarName() == GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,bRising)) { RiseFall=Blend; Rising=Variable; }
                            if (Variable->GetVarName() == GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,bLanding)) LandingBlend=Blend;
                        }
    if (!GroundAir) return false;
    if (LandingBlend)
    {
        // Idempotent readback: a repeated invocation must not add another landing subtree.
        const auto* Pin = LandingBlend->FindPin(TEXT("BlendPose_0"));
        const auto* Player = Pin && Pin->LinkedTo.Num()==1 ? Cast<UAnimGraphNode_SequencePlayer>(Pin->LinkedTo[0]->GetOwningNode()) : nullptr;
        return Player && Player->Node.GetSequence()==Landing && ConfigureJumpReentry(Blueprint,false);
    }
    if (!RiseFall || !Rising) return false;
    auto* JumpPin = RiseFall->FindPin(TEXT("BlendPose_0"));
    auto* FallPin = RiseFall->FindPin(TEXT("BlendPose_1"));
    auto* GroundPin = GroundAir->FindPin(TEXT("BlendPose_1"));
    if (!JumpPin || JumpPin->LinkedTo.Num()!=1 || !FallPin || FallPin->LinkedTo.Num()!=1 ||
        !GroundPin || GroundPin->LinkedTo.Num()!=1) return false;
    auto* Jump = Cast<UAnimGraphNode_SequencePlayer>(JumpPin->LinkedTo[0]->GetOwningNode());
    auto* Fall = Cast<UAnimGraphNode_SequencePlayer>(FallPin->LinkedTo[0]->GetOwningNode());
    if (!Jump || !Fall) return false;
    auto* GroundOutput = GroundPin->LinkedTo[0];
    auto* Graph = GroundAir->GetGraph();
    const auto* Schema = Graph->GetSchema();
    Blueprint->Modify();
    Graph->Modify();
    GroundPin->BreakAllPinLinks();
    GroundAir->FindPin(TEXT("BlendPose_0"))->BreakAllPinLinks();
    FBlueprintEditorUtils::RemoveNode(Blueprint,RiseFall,true);
    FBlueprintEditorUtils::RemoveNode(Blueprint,Rising,true);
    FBlueprintEditorUtils::RemoveNode(Blueprint,Fall,true);
    Jump->Node.SetLoopAnimation(false);
    auto* Land = AddNode<UAnimGraphNode_SequencePlayer>(Graph,-650,650);
    Land->Node.SetSequence(Landing);
    Land->Node.SetLoopAnimation(false);
    Land->AllocateDefaultPins();
    auto* Active = AddNode<UK2Node_VariableGet>(Graph,-650,850);
    Active->VariableReference.SetSelfMember(GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,bLanding));
    Active->AllocateDefaultPins();
    LandingBlend=AddNode<UAnimGraphNode_BlendListByBool>(Graph,-350,650);
    LandingBlend->AllocateDefaultPins();
    const bool bLinked = Schema->TryCreateConnection(Output(Jump),GroundAir->FindPin(TEXT("BlendPose_0"))) &&
        Schema->TryCreateConnection(Output(Land),LandingBlend->FindPin(TEXT("BlendPose_0"))) &&
        Schema->TryCreateConnection(GroundOutput,LandingBlend->FindPin(TEXT("BlendPose_1"))) &&
        Schema->TryCreateConnection(Output(Active),LandingBlend->FindPin(TEXT("bActiveValue"))) &&
        Schema->TryCreateConnection(Output(LandingBlend),GroundPin);
    if (!bLinked || !ConfigureJumpReentry(Blueprint,true)) return false;
    auto* Defaults=Cast<UReelPartyAnimInstance>(Blueprint->GeneratedClass->GetDefaultObject());
    if (!Defaults) return false;
    Defaults->LandingAnimation=Landing;
    return SavePartyAsset(Blueprint);
#else
    return false;
#endif
}

FString UReelPartyAssetLibrary::InspectLocomotion(UAnimBlueprint* Blueprint)
{
    TSharedRef<FJsonObject> Result = MakeShared<FJsonObject>();
#if WITH_EDITOR
    if (Blueprint)
    {
        Result->SetBoolField(TEXT("jump_reentry_reset"), ConfigureJumpReentry(Blueprint, false));
        if (const auto* Defaults=Cast<UReelPartyAnimInstance>(Blueprint->GeneratedClass->GetDefaultObject()))
            Result->SetStringField(TEXT("landing_animation"),GetPathNameSafe(Defaults->LandingAnimation));
        TArray<TSharedPtr<FJsonValue>> Players;
        TArray<UEdGraph*> Graphs;
        Blueprint->GetAllGraphs(Graphs);
        for (auto* Graph : Graphs)
            for (UEdGraphNode* Node : Graph->Nodes)
                if (auto* Player = Cast<UAnimGraphNode_SequencePlayer>(Node))
                {
                    auto Row = MakeShared<FJsonObject>();
                    Row->SetStringField(TEXT("node"), Player->GetName());
                    Row->SetStringField(TEXT("sequence"), GetPathNameSafe(Player->Node.GetSequence()));
                    Row->SetBoolField(TEXT("loop"), Player->Node.IsLooping());
                    Players.Add(MakeShared<FJsonValueObject>(Row));
                }
        Result->SetArrayField(TEXT("players"), Players);
        TArray<TSharedPtr<FJsonValue>> Nodes;
        for(auto* Graph:Graphs)for(UEdGraphNode* Node:Graph->Nodes)
        {
            auto Row=MakeShared<FJsonObject>();
            Row->SetStringField(TEXT("graph"),Graph->GetName());
            Row->SetStringField(TEXT("node"),Node->GetName());
            Row->SetStringField(TEXT("class"),Node->GetClass()->GetName());
            Row->SetStringField(TEXT("role"),Node->NodeComment);
            TArray<TSharedPtr<FJsonValue>> Links;
            for(auto* Pin:Node->Pins)if(Pin->Direction==EGPD_Output)for(auto* To:Pin->LinkedTo)
            {
                auto Link=MakeShared<FJsonObject>();
                Link->SetStringField(TEXT("pin"),Pin->PinName.ToString());
                Link->SetStringField(TEXT("to"),To->GetOwningNode()->GetName());
                Link->SetStringField(TEXT("class"),To->GetOwningNode()->GetClass()->GetName());
                Link->SetStringField(TEXT("input"),To->PinName.ToString());
                Links.Add(MakeShared<FJsonValueObject>(Link));
            }
            Row->SetArrayField(TEXT("links"),Links);Nodes.Add(MakeShared<FJsonValueObject>(Row));
        }
        Result->SetArrayField(TEXT("nodes"),Nodes);
    }
#endif
    FString Text;
    FJsonSerializer::Serialize(Result, TJsonWriterFactory<>::Create(&Text));
    return Text;
}

bool UReelPartyAssetLibrary::ConfigureSprint(UAnimBlueprint* Blueprint, UAnimSequence* Sprint)
{
#if WITH_EDITOR
    if (!Blueprint || !Sprint || !Blueprint->GetPathName().StartsWith(TEXT("/Game/REEL/PartyCombat/")) ||
        Blueprint->TargetSkeleton != Sprint->GetSkeleton()) return false;
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    UAnimGraphNode_SequencePlayer* Run = nullptr;
    for (auto* Graph : Graphs)
        for (UEdGraphNode* Node : Graph->Nodes)
            if (auto* Player = Cast<UAnimGraphNode_SequencePlayer>(Node))
            {
                if (Player->NodeComment == TEXT("REEL source sprint"))
                {
                    Player->Node.SetSequence(Sprint);
                    FKismetEditorUtilities::CompileBlueprint(Blueprint);
                    return Blueprint->Status != BS_Error && SavePartyAsset(Blueprint);
                }
                if (Player->Node.GetSequence() && Player->Node.GetSequence()->GetName().Contains(TEXT("Run"))) Run = Player;
            }
    if (!Run || !Output(Run) || Output(Run)->LinkedTo.Num() != 1) return false;
    Blueprint->Modify();
    auto* Graph = Run->GetGraph();
    Graph->Modify();
    const auto* Schema = Graph->GetSchema();
    auto* Destination = Output(Run)->LinkedTo[0];
    Output(Run)->BreakAllPinLinks();
    auto* SprintPlayer = AddNode<UAnimGraphNode_SequencePlayer>(Graph, Run->NodePosX, Run->NodePosY - 250);
    SprintPlayer->NodeComment = TEXT("REEL source sprint");
    SprintPlayer->Node.SetSequence(Sprint);
    SprintPlayer->Node.SetLoopAnimation(true);
    SprintPlayer->AllocateDefaultPins();
    auto* Active = AddNode<UK2Node_VariableGet>(Graph, Run->NodePosX, Run->NodePosY - 400);
    Active->VariableReference.SetSelfMember(GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance, bSprinting));
    Active->AllocateDefaultPins();
    auto* Blend = AddNode<UAnimGraphNode_BlendListByBool>(Graph, Run->NodePosX + 220, Run->NodePosY - 150);
    auto* ChildMode = FindFProperty<FEnumProperty>(FAnimNode_BlendListBase::StaticStruct(), TEXT("ChildUpateMode"));
    if (!ChildMode) return false;
    ChildMode->GetUnderlyingProperty()->SetIntPropertyValue(ChildMode->ContainerPtrToValuePtr<void>(&Blend->Node),
        static_cast<int64>(EBlendListChildUpdateMode::ResetChildOnActivate));
    Blend->AllocateDefaultPins();
    for (int32 Index = 0; Index < SprintPlayer->ShowPinForProperties.Num(); ++Index)
        if (SprintPlayer->ShowPinForProperties[Index].PropertyName == TEXT("PlayRate")) SprintPlayer->SetPinVisibility(true, Index);
    SprintPlayer->ReconstructNode();
    auto* Speed = AddNode<UK2Node_VariableGet>(Graph, Run->NodePosX - 200, Run->NodePosY - 300);
    Speed->VariableReference.SetSelfMember(GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance, LocomotionPlayRate));
    Speed->AllocateDefaultPins();
    const bool bLinked = Schema->TryCreateConnection(Output(SprintPlayer), Blend->FindPin(TEXT("BlendPose_0"))) &&
        Schema->TryCreateConnection(Output(Run), Blend->FindPin(TEXT("BlendPose_1"))) &&
        Schema->TryCreateConnection(Output(Active), Blend->FindPin(TEXT("bActiveValue"))) &&
        Schema->TryCreateConnection(Output(Speed), SprintPlayer->FindPin(TEXT("PlayRate"))) &&
        Schema->TryCreateConnection(Output(Blend), Destination);
    FKismetEditorUtilities::CompileBlueprint(Blueprint);
    return bLinked && Blueprint->Status != BS_Error && SavePartyAsset(Blueprint);
#else
    return false;
#endif
}

bool UReelPartyAssetLibrary::UpgradeLocomotion(UAnimBlueprint* Blueprint)
{
#if WITH_EDITOR
    if (!Blueprint || !Blueprint->GetPathName().StartsWith(TEXT("/Game/REEL/PartyCombat/"))) return false;
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    for (auto* Graph : Graphs)
    {
        for (UEdGraphNode* Node : Graph->Nodes)
        {
            auto* Player = Cast<UAnimGraphNode_SequencePlayer>(Node);
            if (!Player || !Player->Node.GetSequence() || !Player->Node.GetSequence()->GetName().Contains(TEXT("Run"))) continue;
            for (int32 Index = 0; Index < Player->ShowPinForProperties.Num(); ++Index)
                if (Player->ShowPinForProperties[Index].PropertyName == TEXT("PlayRate"))
                    Player->SetPinVisibility(true, Index);
            Player->ReconstructNode();
            auto* Pin = Player->FindPin(TEXT("PlayRate"));
            if (!Pin) continue;
            if (!Pin->LinkedTo.IsEmpty()) continue;
            auto* Speed = AddNode<UK2Node_VariableGet>(Graph, Player->NodePosX - 200, Player->NodePosY - 80);
            Speed->VariableReference.SetSelfMember(GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance, LocomotionPlayRate));
            Speed->AllocateDefaultPins();
            if (!Graph->GetSchema()->TryCreateConnection(Output(Speed), Pin)) return false;
            // One run player in the existing generated locomotion graph.
            FKismetEditorUtilities::CompileBlueprint(Blueprint);
            return Blueprint->Status != BS_Error && SavePartyAsset(Blueprint);
        }
    }
    FKismetEditorUtilities::CompileBlueprint(Blueprint);
    return Blueprint->Status != BS_Error && SavePartyAsset(Blueprint);
#else
    return false;
#endif
}

bool UReelPartyAssetLibrary::SetActionPresentation(UAnimMontage* Montage, const TArray<UNiagaraSystem*>& Effects,
    const TArray<USoundBase*>& Sounds, float StartFraction)
{
#if WITH_EDITOR
    if (!Montage || !Montage->GetPathName().StartsWith(TEXT("/Game/REEL/PartyCombat/"))) return false;
    Montage->Modify();
    Montage->Notifies.RemoveAll([](const FAnimNotifyEvent& Event)
    {
        return Event.NotifyStateClass && Event.NotifyStateClass->IsA<UReelActionPresentationNotify>();
    });
    auto* Notify = NewObject<UReelActionPresentationNotify>(Montage, NAME_None, RF_Transactional);
    for (auto* Effect : Effects) if (Effect) Notify->Effects.Add(Effect);
    for (auto* Sound : Sounds) if (Sound) Notify->Sounds.Add(Sound);
    FAnimNotifyEvent& Event = Montage->Notifies.AddDefaulted_GetRef();
    Event.NotifyStateClass = Notify;
    Event.NotifyName = TEXT("REEL Action FX and SFX");
    const float Length = Montage->GetPlayLength();
    const float Start = FMath::Clamp(StartFraction, 0.f, .8f) * Length;
    Event.Link(Montage, Start);
    Event.SetDuration(FMath::Max(.01f, FMath::Min(1.f, Length - Start - .01f)));
    Event.EndLink.Link(Montage, Start + Event.GetDuration());
    Event.bTriggerOnDedicatedServer = false;
    Montage->RefreshCacheData();
    return SavePartyAsset(Montage);
#else
    return false;
#endif
}

UStaticMesh* UReelPartyAssetLibrary::BuildEffectMesh(const FString& PackagePath, const FString& GeometryJson)
{
#if WITH_EDITOR
    if (!PackagePath.StartsWith(TEXT("/Game/REEL/PartyCombat/Presentation/"))) return nullptr;
    if (auto* Existing = LoadObject<UStaticMesh>(nullptr, *PackagePath)) return Existing;
    TSharedPtr<FJsonObject> Json;
    if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(GeometryJson), Json) || !Json) return nullptr;
    const auto& Positions = Json->GetArrayField(TEXT("vertices"));
    const auto& UV = Json->GetArrayField(TEXT("uv"));
    const auto& Faces = Json->GetArrayField(TEXT("triangles"));
    if (Positions.IsEmpty() || UV.Num() != Positions.Num() || Faces.IsEmpty()) return nullptr;
    FMeshDescription Description;
    FStaticMeshAttributes Attributes(Description);
    Attributes.Register();
    auto Vertices = Attributes.GetVertexPositions();
    auto TexCoords = Attributes.GetVertexInstanceUVs();
    TexCoords.SetNumChannels(1);
    for (const auto& Position : Positions)
    {
        const auto& Values = Position->AsArray();
        Vertices[Description.CreateVertex()] = FVector3f(Values[0]->AsNumber(), Values[1]->AsNumber(), Values[2]->AsNumber());
    }
    const FPolygonGroupID Group = Description.CreatePolygonGroup();
    Attributes.GetPolygonGroupMaterialSlotNames()[Group] = TEXT("Source");
    for (const auto& Face : Faces)
    {
        TArray<FVertexInstanceID> Corners;
        for (const auto& Vertex : Face->AsArray())
        {
            const int32 Index = Vertex->AsNumber();
            if (!Positions.IsValidIndex(Index)) return nullptr;
            const auto Corner = Description.CreateVertexInstance(FVertexID(Index));
            const auto& Value = UV[Index]->AsArray();
            TexCoords.Set(Corner, 0, FVector2f(Value[0]->AsNumber(), Value[1]->AsNumber()));
            Corners.Add(Corner);
        }
        Description.CreatePolygon(Group, Corners);
    }
    auto* Asset = NewObject<UStaticMesh>(CreatePackage(*PackagePath), *FPackageName::GetLongPackageAssetName(PackagePath), RF_Public | RF_Standalone);
    Asset->GetStaticMaterials().Add(FStaticMaterial(nullptr, TEXT("Source")));
    Asset->BuildFromMeshDescriptions({&Description});
    FAssetRegistryModule::AssetCreated(Asset);
    return SavePartyAsset(Asset) ? Asset : nullptr;
#else
    return nullptr;
#endif
}

bool UReelPartyAssetLibrary::SetSourcePresentation(UAnimMontage* Montage, UReelSourceCueTimeline* Timeline)
{
#if WITH_EDITOR
    if (!Montage || !Timeline || !Montage->GetPathName().StartsWith(TEXT("/Game/REEL/PartyCombat/"))) return false;
    Montage->Modify();
    Montage->Notifies.RemoveAll([](const FAnimNotifyEvent& Event)
    {
        return (Event.NotifyStateClass && Event.NotifyStateClass->IsA<UReelActionPresentationNotify>()) ||
            (Event.Notify && Event.Notify->IsA<UReelSourcePresentationNotify>());
    });
    for (const auto& Cue : Timeline->Cues)
    {
        if (Cue.Time < 0.f || Cue.Time >= Montage->GetPlayLength()) return false;
        auto* Notify = NewObject<UReelSourcePresentationNotify>(Montage, NAME_None, RF_Transactional);
        Notify->Cue = Cue;
        auto& Event = Montage->Notifies.AddDefaulted_GetRef();
        Event.Notify = Notify;
        Event.NotifyName = TEXT("REEL Source Cue");
        Event.Link(Montage, FMath::Max(.001f, Cue.Time));
        Event.bTriggerOnDedicatedServer = false;
    }
    Montage->RefreshCacheData();
    return SavePartyAsset(Montage);
#else
    return false;
#endif
}

int32 UReelPartyAssetLibrary::NormalizeSourceEffectFrames(UReelSourceEffectData* Effect)
{
    if(!Effect) return -1;
    for(const auto& Part:Effect->Parts)
        for(const auto& Frame:Part.Frames)
            if(Frame.ContainsNaN() || Frame.GetRotation().SizeSquared()<=UE_SMALL_NUMBER) return -1;
    int32 Count=0;
    for(auto& Part:Effect->Parts)
        for(auto& Frame:Part.Frames)
            if(!Frame.IsRotationNormalized()) {Frame.NormalizeRotation();++Count;}
    if(Count) Effect->MarkPackageDirty();
    return Count;
}
bool UReelPartyAssetLibrary::ValidateSourcePresentation(UAnimMontage* Montage, UReelSourceCueTimeline* Timeline)
{
    if (!Montage || !Timeline) return false;
    TArray<bool> Matched;
    Matched.Init(false, Timeline->Cues.Num());
    int32 CueCount = 0;
    for (const auto& Event : Montage->Notifies)
    {
        if (Event.NotifyStateClass && Event.NotifyStateClass->IsA<UReelActionPresentationNotify>()) return false;
        if (const auto* Notify = Cast<UReelSourcePresentationNotify>(Event.Notify))
        {
            if (Event.bTriggerOnDedicatedServer) return false;
            int32 Found = INDEX_NONE;
            // RefreshCacheData sorts notifications; simultaneous sound and FX events
            // have no ordering contract. Verify a one-to-one match, not array order.
            for (int32 Index = 0; Index < Timeline->Cues.Num(); ++Index)
            {
                const auto& Expected = Timeline->Cues[Index];
                if (!Matched[Index] && FMath::IsNearlyEqual(Event.GetTime(), Expected.Time, .0001f) &&
                    FReelSourceCue::StaticStruct()->CompareScriptStruct(&Notify->Cue, &Expected, 0))
                {
                    Found = Index;
                    break;
                }
            }
            if (Found == INDEX_NONE) return false;
            Matched[Found] = true;
            ++CueCount;
        }
    }
    return CueCount == Timeline->Cues.Num();
}

bool UReelPartyAssetLibrary::ConfigureReactionMontage(UAnimMontage* Montage, bool bLoop, bool bHoldFinalPose)
{
#if WITH_EDITOR
    if (!Montage || !Montage->GetPathName().StartsWith(TEXT("/Game/REEL/PartyCombat/Enemies/"))) return false;
    Montage->Modify();
    Montage->bEnableAutoBlendOut = !bHoldFinalPose;
    for (auto& Section : Montage->CompositeSections)
        Section.NextSectionName = bLoop ? Section.SectionName : NAME_None;
    Montage->RefreshCacheData();
    return SavePartyAsset(Montage);
#else
    return false;
#endif
}

FString UReelPartyAssetLibrary::InspectActionPresentation(UAnimMontage* Montage)
{
    int32 Windows = 0, Effects = 0, Sounds = 0;
    if (Montage)
        for (const FAnimNotifyEvent& Event : Montage->Notifies)
            if (const auto* Notify = Cast<UReelActionPresentationNotify>(Event.NotifyStateClass))
            {
                ++Windows;
                for (UNiagaraSystem* Effect : Notify->Effects) if (Effect) ++Effects;
                for (USoundBase* Sound : Notify->Sounds) if (Sound) ++Sounds;
            }
    return FString::Printf(TEXT("{\"windows\":%d,\"effects\":%d,\"sounds\":%d}"), Windows, Effects, Sounds);
}

bool UReelPartyAssetLibrary::CompilePresentationSystem(UNiagaraSystem* System)
{
#if WITH_EDITOR
    if (!System || !System->GetPathName().StartsWith(TEXT("/Game/REEL/PartyCombat/Presentation/"))) return false;
    // Niagara external authoring deliberately disables auto compilation. Asset
    // inspection alone can succeed while instances still use old executable data.
    System->RequestCompile(true);
    System->WaitForCompilationComplete(true, false);
    return System->IsReadyToRun() && SavePartyAsset(System);
#else
    return false;
#endif
}

bool UReelPartyAssetLibrary::ConfigureCityWalk(UAnimBlueprint* Blueprint, UAnimSequence* Walk)
{
#if WITH_EDITOR
    if (!Blueprint || !Walk || !Blueprint->GetPathName().StartsWith(TEXT("/Game/REEL/PartyCombat/")) ||
        Blueprint->TargetSkeleton != Walk->GetSkeleton()) return false;
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    UAnimGraphNode_SequencePlayer* Run = nullptr;
    for (auto* Graph : Graphs)
        for (UEdGraphNode* Node : Graph->Nodes)
            if (auto* Player = Cast<UAnimGraphNode_SequencePlayer>(Node))
            {
                if (Player->NodeComment == TEXT("REEL city walk"))
                {
                    Player->Node.SetSequence(Walk);
                    FKismetEditorUtilities::CompileBlueprint(Blueprint);
                    return Blueprint->Status != BS_Error && SavePartyAsset(Blueprint);
                }
                if (Player->Node.GetSequence() && Player->Node.GetSequence()->GetName().Contains(TEXT("Run"))) Run = Player;
            }
    if (!Run || !Output(Run) || Output(Run)->LinkedTo.Num() != 1) return false;
    Blueprint->Modify();
    auto* Graph = Run->GetGraph();
    Graph->Modify();
    const auto* Schema = Graph->GetSchema();
    auto* Destination = Output(Run)->LinkedTo[0];
    Output(Run)->BreakAllPinLinks();
    auto* SprintPlayer = AddNode<UAnimGraphNode_SequencePlayer>(Graph, Run->NodePosX, Run->NodePosY - 250);
    SprintPlayer->NodeComment = TEXT("REEL city walk");
    SprintPlayer->Node.SetSequence(Walk);
    SprintPlayer->Node.SetLoopAnimation(true);
    SprintPlayer->AllocateDefaultPins();
    auto* Active = AddNode<UK2Node_VariableGet>(Graph, Run->NodePosX, Run->NodePosY - 400);
    Active->VariableReference.SetSelfMember(GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance, bCityWalking));
    Active->AllocateDefaultPins();
    auto* Blend = AddNode<UAnimGraphNode_BlendListByBool>(Graph, Run->NodePosX + 220, Run->NodePosY - 150);
    auto* ChildMode = FindFProperty<FEnumProperty>(FAnimNode_BlendListBase::StaticStruct(), TEXT("ChildUpateMode"));
    if (!ChildMode) return false;
    ChildMode->GetUnderlyingProperty()->SetIntPropertyValue(ChildMode->ContainerPtrToValuePtr<void>(&Blend->Node),
        static_cast<int64>(EBlendListChildUpdateMode::ResetChildOnActivate));
    Blend->AllocateDefaultPins();
    for (int32 Index = 0; Index < SprintPlayer->ShowPinForProperties.Num(); ++Index)
        if (SprintPlayer->ShowPinForProperties[Index].PropertyName == TEXT("PlayRate")) SprintPlayer->SetPinVisibility(true, Index);
    SprintPlayer->ReconstructNode();
    auto* Speed = AddNode<UK2Node_VariableGet>(Graph, Run->NodePosX - 200, Run->NodePosY - 300);
    Speed->VariableReference.SetSelfMember(GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance, LocomotionPlayRate));
    Speed->AllocateDefaultPins();
    const bool bLinked = Schema->TryCreateConnection(Output(SprintPlayer), Blend->FindPin(TEXT("BlendPose_0"))) &&
        Schema->TryCreateConnection(Output(Run), Blend->FindPin(TEXT("BlendPose_1"))) &&
        Schema->TryCreateConnection(Output(Active), Blend->FindPin(TEXT("bActiveValue"))) &&
        Schema->TryCreateConnection(Output(Speed), SprintPlayer->FindPin(TEXT("PlayRate"))) &&
        Schema->TryCreateConnection(Output(Blend), Destination);
    FKismetEditorUtilities::CompileBlueprint(Blueprint);
    return bLinked && Blueprint->Status != BS_Error && SavePartyAsset(Blueprint);
#else
    return false;
#endif
}
