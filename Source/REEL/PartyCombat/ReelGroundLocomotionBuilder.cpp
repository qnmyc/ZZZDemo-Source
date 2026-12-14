#include "PartyCombat/ReelPartyAssetLibrary.h"
#include "PartyCombat/ReelPartyAnimInstance.h"
#include "Control/ReelGroundLocomotion.h"
#include "Curves/CurveFloat.h"

#if WITH_EDITOR
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimBlueprintGeneratedClass.h"
#include "AnimationStateMachineGraph.h"
#include "AnimationTransitionGraph.h"
#include "AnimGraphNode_Root.h"
#include "AnimGraphNode_StateMachine.h"
#include "AnimGraphNode_SequencePlayer.h"
#include "AnimGraphNode_BlendListByBool.h"
#include "AnimGraphNode_BlendListByInt.h"
#include "AnimGraphNode_Slot.h"
#include "AnimGraphNode_Inertialization.h"
#include "AnimGraphNode_TransitionResult.h"
#include "AnimStateEntryNode.h"
#include "AnimStateNode.h"
#include "AnimStateTransitionNode.h"
#include "Factories/AnimBlueprintFactory.h"
#include "Factories/CurveFactory.h"
#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "K2Node_VariableGet.h"
#include "Kismet2/BlueprintEditorUtils.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "Serialization/JsonSerializer.h"
#include "Dom/JsonObject.h"

namespace ReelGroundGraph
{
template<typename T> T* Node(UEdGraph* Graph, int32 X, int32 Y)
{
    auto* Result=NewObject<T>(Graph);
    Graph->AddNode(Result,false,false);Result->CreateNewGuid();Result->PostPlacedNewNode();
    Result->NodePosX=X;Result->NodePosY=Y;return Result;
}
UEdGraphPin* Out(UEdGraphNode* Node)
{
    for(auto* Pin:Node->Pins)if(Pin->Direction==EGPD_Output)return Pin;
    return nullptr;
}
bool Connect(UEdGraphPin* From, UEdGraphPin* To)
{
    return From && To && From->GetOwningNode()->GetGraph()->GetSchema()->TryCreateConnection(From,To);
}
bool EnsureInertialization(UAnimBlueprint* Blueprint)
{
    TArray<UEdGraph*> Graphs;Blueprint->GetAllGraphs(Graphs);
    for(auto* Graph:Graphs)for(UEdGraphNode* N:Graph->Nodes)
        if(auto* Slot=Cast<UAnimGraphNode_Slot>(N))
        {
            auto* Input=Slot->FindPin(TEXT("Source"));
            if(!Input || Input->LinkedTo.Num()!=1)return false;
            auto* Previous=Input->LinkedTo[0];
            if(Cast<UAnimGraphNode_Inertialization>(Previous->GetOwningNode()))return true;
            auto* Inertial=Node<UAnimGraphNode_Inertialization>(Graph,Slot->NodePosX-180,Slot->NodePosY);
            Inertial->AllocateDefaultPins();Input->BreakAllPinLinks();
            return Connect(Previous,Inertial->FindPin(TEXT("Source"))) && Connect(Out(Inertial),Input);
        }
    return false;
}
UK2Node_VariableGet* Variable(UEdGraph* Graph,FName Name,int32 X,int32 Y)
{
    auto* Result=Node<UK2Node_VariableGet>(Graph,X,Y);
    Result->VariableReference.SetSelfMember(Name);Result->AllocateDefaultPins();return Result;
}
UAnimGraphNode_SequencePlayer* Sequence(UEdGraph* Graph,UAnimSequence* Asset,bool Loop,int32 X,int32 Y,FName Rate=NAME_None)
{
    auto* Result=Node<UAnimGraphNode_SequencePlayer>(Graph,X,Y);
    Result->Node.SetSequence(Asset);Result->Node.SetLoopAnimation(Loop);
    if(!Rate.IsNone())for(auto& Pin:Result->ShowPinForProperties)if(Pin.PropertyName==TEXT("PlayRate"))Pin.bShowPin=true;
    Result->AllocateDefaultPins();
    if(!Rate.IsNone())Connect(Out(Variable(Graph,Rate,X-200,Y)),Result->FindPin(TEXT("PlayRate")));
    return Result;
}
UAnimStateNode* State(UEdGraph* Graph,const TCHAR* Name,int32 X,int32 Y)
{
    auto* Result=Node<UAnimStateNode>(Graph,X,Y);Result->AllocateDefaultPins();Result->bAlwaysResetOnEntry=true;
    FBlueprintEditorUtils::RenameGraph(Result->BoundGraph,Name);return Result;
}
bool Transition(UEdGraph* Graph,UAnimStateNode* From,UAnimStateNode* To,FName Condition,int32 Priority)
{
    auto* Result=Node<UAnimStateTransitionNode>(Graph,(From->NodePosX+To->NodePosX)/2,(From->NodePosY+To->NodePosY)/2);
    Result->AllocateDefaultPins();Result->CreateConnections(From,To);Result->CrossfadeDuration=.12f;
    Result->PriorityOrder=Priority;Result->bAutomaticRuleBasedOnSequencePlayerInState=Condition.IsNone();
    Result->AutomaticRuleTriggerTime=-1.f;
    if(Condition.IsNone())return true;
    auto* Rule=Cast<UAnimationTransitionGraph>(Result->BoundGraph);
    return Rule && Rule->GetResultNode() && Connect(Out(Variable(Rule,Condition,-250,0)),Rule->GetResultNode()->FindPin(TEXT("bCanEnterTransition")));
}
}
#endif

UCurveFloat* UReelPartyAssetLibrary::BuildSourceGroundCurve(const FString& PackagePath,const TArray<FVector4>& Keys)
{
#if WITH_EDITOR
    if (!PackagePath.StartsWith(TEXT("/Game/REEL/PartyCombat/ZZZ/")) || Keys.IsEmpty()) return nullptr;
    auto* Curve=LoadObject<UCurveFloat>(nullptr,*PackagePath,nullptr,LOAD_NoWarn);
    if (!Curve)
    {
        auto* Factory=NewObject<UCurveFactory>();Factory->CurveClass=UCurveFloat::StaticClass();
        auto& Tools=FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
        Curve=Cast<UCurveFloat>(Tools.CreateAsset(FPackageName::GetLongPackageAssetName(PackagePath),FPackageName::GetLongPackagePath(PackagePath),UCurveFloat::StaticClass(),Factory));
    }
    if (!Curve) return nullptr;
    TArray<FRichCurveKey> NativeKeys;
    double Previous=-1.;
    for (const auto& Key:Keys)
    {
        if (Key.X<=Previous || !FMath::IsFinite(Key.X) || !FMath::IsFinite(Key.Y) || !FMath::IsFinite(Key.Z) || !FMath::IsFinite(Key.W)) return nullptr;
        FRichCurveKey Row(Key.X,Key.Y);Row.InterpMode=RCIM_Cubic;Row.TangentMode=RCTM_User;
        Row.ArriveTangent=Key.Z;Row.LeaveTangent=Key.W;NativeKeys.Add(Row);Previous=Key.X;
    }
    Curve->FloatCurve.SetKeys(NativeKeys);Curve->MarkPackageDirty();
    FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;
    return UPackage::SavePackage(Curve->GetOutermost(),Curve,*FPackageName::LongPackageNameToFilename(PackagePath,FPackageName::GetAssetPackageExtension()),Args)?Curve:nullptr;
#else
    return nullptr;
#endif
}

UAnimBlueprint* UReelPartyAssetLibrary::BuildSourceGroundLocomotion(const FString& PackagePath,UReelGroundLocomotionData* Data)
{
#if WITH_EDITOR
    using namespace ReelGroundGraph;
    if (!PackagePath.StartsWith(TEXT("/Game/REEL/PartyCombat/ZZZ/")) || !Data || Data->Poses.IsEmpty()) return nullptr;
    auto* Skeleton=Data->Poses[0].Animation ? Data->Poses[0].Animation->GetSkeleton() : nullptr;
    if (!Skeleton) return nullptr;
    for (const auto& Row:Data->Poses) if (!Row.Animation || Row.Animation->GetSkeleton()!=Skeleton || Row.Duration<=0.f)
    { UE_LOG(LogTemp,Error,TEXT("Ground pose %s has a missing animation, different skeleton or invalid duration"),*Row.State.ToString()); return nullptr; }
    auto* BP=LoadObject<UAnimBlueprint>(nullptr,*PackagePath,nullptr,LOAD_NoWarn);
    if (BP)
    {
        if (BP->TargetSkeleton!=Skeleton || BP->ParentClass!=UReelPartyAnimInstance::StaticClass()) return nullptr;
        TArray<UEdGraph*> Graphs;BP->GetAllGraphs(Graphs);int32 Count=0;
        for (auto* Graph:Graphs) for (UEdGraphNode* N:Graph->Nodes) if (auto* Player=Cast<UAnimGraphNode_SequencePlayer>(N))
        {
            const int32 Index=Count++/2;
            if (!Data->Poses.IsValidIndex(Index)) return nullptr;
            Player->Node.SetSequence(Data->Poses[Index].Animation);
            Player->Node.SetLoopAnimation(Data->Poses[Index].bLoop);
        }
        if (Count!=Data->Poses.Num()*2) return nullptr;
    }
    else
    {
        auto* Factory=NewObject<UAnimBlueprintFactory>();Factory->ParentClass=UReelPartyAnimInstance::StaticClass();Factory->TargetSkeleton=Skeleton;
        auto& Tools=FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
        BP=Cast<UAnimBlueprint>(Tools.CreateAsset(FPackageName::GetLongPackageAssetName(PackagePath),FPackageName::GetLongPackagePath(PackagePath),UAnimBlueprint::StaticClass(),Factory));
        if (!BP) return nullptr;
        TArray<UEdGraph*> Graphs;BP->GetAllGraphs(Graphs);UAnimGraphNode_Root* Root=nullptr;
        for (auto* Graph:Graphs) for (UEdGraphNode* N:Graph->Nodes) if (auto* R=Cast<UAnimGraphNode_Root>(N)) Root=R;
        if (!Root) return nullptr;
        auto* Graph=Root->GetGraph();
        auto* Blend=Node<UAnimGraphNode_BlendListByInt>(Graph,-600,0);
        while (Blend->Node.GetBlendTimes().Num()<Data->Poses.Num()*2) Blend->Node.AddPose();
        auto* Mode=FAnimNode_BlendListBase::StaticStruct()->FindPropertyByName(TEXT("ChildUpateMode"));
        if (!Mode || !Mode->ImportText_Direct(TEXT("ResetChildOnActivate"),Mode->ContainerPtrToValuePtr<void>(&Blend->Node),nullptr,PPF_None))
        { UE_LOG(LogTemp,Error,TEXT("Ground blend child reset mode could not be configured")); return nullptr; }
        for (auto& Pin:Blend->ShowPinForProperties) if (Pin.PropertyName==TEXT("BlendTime")) Pin.bShowPin=true;
        Blend->ReconstructNode();
        bool Valid=Connect(Out(Variable(Graph,GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,GroundPoseIndex),-900,-250)),Blend->FindPin(TEXT("ActiveChildIndex")));
        auto* Offset=Variable(Graph,GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,GroundPoseStartOffset),-1500,-250);
        auto* BlendTime=Variable(Graph,GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,GroundPoseBlendSeconds),-900,-400);
        for (int32 Index=0;Index<Data->Poses.Num()*2;++Index)
        {
            const auto& Row=Data->Poses[Index/2];
            auto* Player=Node<UAnimGraphNode_SequencePlayer>(Graph,-1150,Index*130);
            Player->Node.SetSequence(Row.Animation);Player->Node.SetLoopAnimation(Row.bLoop);
            Player->NodeComment=FString::Printf(TEXT("%s.%d"),*Row.State.ToString(),Index%2);
            Player->AllocateDefaultPins();
            for (auto& Pin:Player->ShowPinForProperties) if (Pin.PropertyName==TEXT("PlayRate") || Pin.PropertyName==TEXT("StartPosition")) Pin.bShowPin=true;
            Player->ReconstructNode();
            Valid&=Connect(Out(Variable(Graph,GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,GroundPoseRate),-1450,Index*130)),Player->FindPin(TEXT("PlayRate")));
            Valid&=Connect(Out(Offset),Player->FindPin(TEXT("StartPosition")));
            Valid&=Connect(Out(Player),Blend->FindPin(FName(*FString::Printf(TEXT("BlendPose_%d"),Index))));
            Valid&=Connect(Out(BlendTime),Blend->FindPin(FName(*FString::Printf(TEXT("BlendTime_%d"),Index))));
            if (!Valid)
            {
                FString PlayerPins,BlendPins;
                for (const auto* Pin:Player->Pins) PlayerPins+=Pin->PinName.ToString()+TEXT(" ");
                for (const auto* Pin:Blend->Pins) BlendPins+=Pin->PinName.ToString()+TEXT(" ");
                UE_LOG(LogTemp,Error,TEXT("Ground pose %s binding failed. Player pins: %s. Blend pins: %s"),*Row.State.ToString(),*PlayerPins,*BlendPins);
                return nullptr;
            }
        }
        auto* Inertial=Node<UAnimGraphNode_Inertialization>(Graph,-350,0);Inertial->AllocateDefaultPins();
        auto* Slot=Node<UAnimGraphNode_Slot>(Graph,-120,0);Slot->Node.SlotName=TEXT("DefaultSlot");Slot->AllocateDefaultPins();
        Valid&=Connect(Out(Blend),Inertial->FindPin(TEXT("Source")));
        Valid&=Connect(Out(Inertial),Slot->FindPin(TEXT("Source")));Valid&=Connect(Out(Slot),Root->FindPin(TEXT("Result")));
        if (!Valid) return nullptr;
    }
    FKismetEditorUtilities::CompileBlueprint(BP);if (BP->Status==BS_Error) return nullptr;
    auto* Defaults=Cast<UReelPartyAnimInstance>(BP->GeneratedClass->GetDefaultObject());
    Defaults->SetRootMotionMode(ERootMotionMode::RootMotionFromMontagesOnly);Defaults->SprintBrakeMontage=nullptr;
    BP->MarkPackageDirty();FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;
    return UPackage::SavePackage(BP->GetOutermost(),BP,*FPackageName::LongPackageNameToFilename(PackagePath,FPackageName::GetAssetPackageExtension()),Args)?BP:nullptr;
#else
    return nullptr;
#endif
}

FString UReelPartyAssetLibrary::InspectSourceGroundLocomotion(UAnimBlueprint* BP,UReelGroundLocomotionData* Data)
{
#if WITH_EDITOR
    if (!BP || !Data || !BP->GeneratedClass) return TEXT("{}");
    TArray<UEdGraph*> Graphs;BP->GetAllGraphs(Graphs);int32 Players=0,Blends=0,Slots=0,LinkedInputs=0;
    bool Matches=true;
    for (auto* Graph:Graphs) for (UEdGraphNode* N:Graph->Nodes)
    {
        if (auto* Player=Cast<UAnimGraphNode_SequencePlayer>(N))
        {
            const int32 Index=Players++/2;
            Matches&=Data->Poses.IsValidIndex(Index) && Player->Node.GetSequence()==Data->Poses[Index].Animation;
            for (const FName Name:{FName(TEXT("PlayRate")),FName(TEXT("StartPosition"))})
                if (const auto* Pin=Player->FindPin(Name);Pin && Pin->LinkedTo.Num()==1) ++LinkedInputs;
        }
        Blends+=N->IsA<UAnimGraphNode_BlendListByInt>();Slots+=N->IsA<UAnimGraphNode_Slot>();
    }
    auto Result=MakeShared<FJsonObject>();Result->SetNumberField(TEXT("poses"),Data->Poses.Num());
    Result->SetNumberField(TEXT("players"),Players);Result->SetNumberField(TEXT("linked_rate_offset_inputs"),LinkedInputs);
    Result->SetNumberField(TEXT("blends"),Blends);Result->SetNumberField(TEXT("slots"),Slots);
    Result->SetBoolField(TEXT("sequences_match"),Matches);
    const auto* Defaults=Cast<UReelPartyAnimInstance>(BP->GeneratedClass->GetDefaultObject());
    Result->SetBoolField(TEXT("montages_only"),Defaults && Defaults->RootMotionMode==ERootMotionMode::RootMotionFromMontagesOnly);
    FString Json;const auto Writer=TJsonWriterFactory<>::Create(&Json);FJsonSerializer::Serialize(Result,Writer);return Json;
#else
    return TEXT("{}");
#endif
}

UAnimBlueprint* UReelPartyAssetLibrary::BuildGroundLocomotionV3(const FString& PackagePath,const TMap<FName,UAnimSequence*>& Clips)
{
#if WITH_EDITOR
    using namespace ReelGroundGraph;
    const TArray<FName> Names={TEXT("Idle"),TEXT("CityIdle"),TEXT("CityWalk"),TEXT("CityRunStart"),TEXT("CityRun"),TEXT("CityRunStop"),TEXT("CombatStart"),TEXT("CombatMove"),TEXT("Sprint"),TEXT("SprintStop")};
    if(!PackagePath.StartsWith(TEXT("/Game/REEL/PartyCombat/ZZZ/")))return nullptr;
    for(FName Name:Names)if(!Clips.FindRef(Name))return nullptr;
    auto* Skeleton=Clips.FindRef(TEXT("Idle"))->GetSkeleton();
    for(FName Name:Names)if(Clips.FindRef(Name)->GetSkeleton()!=Skeleton)return nullptr;
    auto* BP=LoadObject<UAnimBlueprint>(nullptr,*PackagePath,nullptr,LOAD_NoWarn);
    if(BP)
    {
        if(BP->TargetSkeleton!=Skeleton || BP->ParentClass!=UReelPartyAnimInstance::StaticClass())return nullptr;
        TArray<UEdGraph*> Graphs;BP->GetAllGraphs(Graphs);int32 Count=0;bool Inertial=false;
        for(auto* Graph:Graphs)for(UEdGraphNode* N:Graph->Nodes)
        {
            Inertial|=N->IsA<UAnimGraphNode_Inertialization>();
            if(auto* Player=Cast<UAnimGraphNode_SequencePlayer>(N))
                if(auto* Replacement=Clips.FindRef(FName(*Player->NodeComment))){Player->Node.SetSequence(Replacement);++Count;}
        }
        if(Count!=Names.Num() || !Inertial)return nullptr;
    }
    else
    {
        auto* Factory=NewObject<UAnimBlueprintFactory>();Factory->ParentClass=UReelPartyAnimInstance::StaticClass();Factory->TargetSkeleton=Skeleton;
        auto& Tools=FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
        BP=Cast<UAnimBlueprint>(Tools.CreateAsset(FPackageName::GetLongPackageAssetName(PackagePath),FPackageName::GetLongPackagePath(PackagePath),UAnimBlueprint::StaticClass(),Factory));
        if(!BP)return nullptr;
        TArray<UEdGraph*> Graphs;BP->GetAllGraphs(Graphs);UAnimGraphNode_Root* Root=nullptr;
        for(auto* Graph:Graphs)for(UEdGraphNode* N:Graph->Nodes)if(auto* R=Cast<UAnimGraphNode_Root>(N))Root=R;
        if(!Root)return nullptr;
        auto* Graph=Root->GetGraph();auto* Machine=Node<UAnimGraphNode_StateMachine>(Graph,-800,0);Machine->AllocateDefaultPins();
        auto* SM=Machine->EditorStateMachineGraph.Get();FBlueprintEditorUtils::RenameGraph(SM,TEXT("GroundLocomotion"));
        TMap<FName,UAnimStateNode*> States;bool Valid=true;int32 I=0;
        for(FName Name:Names)
        {
            if(Name==TEXT("CityIdle"))continue;
            auto* S=State(SM,*Name.ToString(),(I%4)*300,(I/4)*260);++I;States.Add(Name,S);
            const bool Loop=Name==TEXT("Idle") || Name==TEXT("CityWalk") || Name==TEXT("CityRun") || Name==TEXT("CombatMove") || Name==TEXT("Sprint");
            FName Rate=NAME_None;
            if(Name==TEXT("CityWalk"))Rate=GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,WalkPlayRate);
            if(Name==TEXT("CityRun"))Rate=GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,CityRunPlayRate);
            if(Name==TEXT("CombatMove"))Rate=GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,RunPlayRate);
            if(Name==TEXT("Sprint"))Rate=GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,SprintPlayRate);
            auto* Player=Sequence(S->BoundGraph,Clips.FindRef(Name),Loop,-700,0,Rate);Player->NodeComment=Name.ToString();
            UEdGraphPin* Pose=Out(Player);
            if(Name==TEXT("Idle"))
            {
                auto* City=Sequence(S->BoundGraph,Clips.FindRef(TEXT("CityIdle")),true,-700,200);City->NodeComment=TEXT("CityIdle");
                auto* Blend=Node<UAnimGraphNode_BlendListByBool>(S->BoundGraph,-300,0);Blend->AllocateDefaultPins();
                Valid&=Connect(Out(City),Blend->FindPin(TEXT("BlendPose_0")));
                Valid&=Connect(Pose,Blend->FindPin(TEXT("BlendPose_1")));
                Valid&=Connect(Out(Variable(S->BoundGraph,GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,bInCity),-600,-160)),Blend->FindPin(TEXT("bActiveValue")));
                Pose=Out(Blend);
            }
            Valid&=Connect(Pose,S->GetPoseSinkPinInsideState());
        }
        for(UEdGraphNode* N:SM->Nodes)if(auto* Entry=Cast<UAnimStateEntryNode>(N))Valid&=Connect(Entry->GetOutputPin(),States[TEXT("Idle")]->GetInputPin());
        auto Edge=[&](FName From,FName To,FName Condition,int32 Priority){Valid&=Transition(SM,States[From],States[To],Condition,Priority);};
        const FName Walk=GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,bWantsWalk),CityRun=GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,bWantsCityRun),
            Combat=GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,bWantsCombatMove),Sprint=GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,bWantsSprint),Stop=GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,bWantsStop);
        for(FName From:{FName(TEXT("Idle")),FName(TEXT("CityRunStop")),FName(TEXT("SprintStop"))})
        {
            Edge(From,TEXT("Sprint"),Sprint,1);Edge(From,TEXT("CityWalk"),Walk,2);
            Edge(From,TEXT("CityRunStart"),CityRun,3);Edge(From,TEXT("CombatStart"),Combat,4);
        }
        Edge(TEXT("CityWalk"),TEXT("Idle"),Stop,1);Edge(TEXT("CityWalk"),TEXT("CityRun"),CityRun,2);
        for(FName From:{FName(TEXT("CityRunStart")),FName(TEXT("CityRun"))})
        {Edge(From,TEXT("CityWalk"),Walk,1);Edge(From,TEXT("CityRunStop"),Stop,2);}
        Edge(TEXT("CityRunStart"),TEXT("CityRun"),NAME_None,3);Edge(TEXT("CityRunStop"),TEXT("Idle"),NAME_None,5);
        for(FName From:{FName(TEXT("CombatStart")),FName(TEXT("CombatMove"))})
        {Edge(From,TEXT("Sprint"),Sprint,1);Edge(From,TEXT("Idle"),Stop,2);}
        Edge(TEXT("CombatStart"),TEXT("CombatMove"),NAME_None,3);
        Edge(TEXT("Sprint"),TEXT("SprintStop"),Stop,1);Edge(TEXT("Sprint"),TEXT("CombatMove"),Combat,2);
        Edge(TEXT("SprintStop"),TEXT("Idle"),NAME_None,5);
        auto* Inertial=Node<UAnimGraphNode_Inertialization>(Graph,-550,0);Inertial->AllocateDefaultPins();
        auto* Slot=Node<UAnimGraphNode_Slot>(Graph,-250,0);Slot->Node.SlotName=TEXT("DefaultSlot");Slot->AllocateDefaultPins();
        Valid&=Connect(Out(Machine),Inertial->FindPin(TEXT("Source")));
        Valid&=Connect(Out(Inertial),Slot->FindPin(TEXT("Source")));Valid&=Connect(Out(Slot),Root->FindPin(TEXT("Result")));
        if(!Valid)return nullptr;
    }
    FKismetEditorUtilities::CompileBlueprint(BP);if(BP->Status==BS_Error)return nullptr;
    auto* Defaults=Cast<UReelPartyAnimInstance>(BP->GeneratedClass->GetDefaultObject());
    Defaults->SetRootMotionMode(ERootMotionMode::RootMotionFromMontagesOnly);Defaults->SprintBrakeMontage=nullptr;
    BP->MarkPackageDirty();FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;
    return UPackage::SavePackage(BP->GetOutermost(),BP,*FPackageName::LongPackageNameToFilename(PackagePath,FPackageName::GetAssetPackageExtension()),Args)?BP:nullptr;
#else
    return nullptr;
#endif
}

UAnimBlueprint* UReelPartyAssetLibrary::BuildGroundLocomotion(const FString& PackagePath,
    UAnimSequence* Idle,UAnimSequence* Walk,UAnimSequence* Run,UAnimSequence* Sprint,UAnimSequence* Start,UAnimSequence* Stop)
{
#if WITH_EDITOR
    using namespace ReelGroundGraph;
    if(!PackagePath.StartsWith(TEXT("/Game/REEL/PartyCombat/ZZZ/")) || !Idle || !Run || !Start || !Stop)return nullptr;
    for(auto* Clip:{Walk,Run,Sprint,Start,Stop})if(Clip && Clip->GetSkeleton()!=Idle->GetSkeleton())return nullptr;
    // Update only sequence references in our known states; preserve graph wiring and tuning.
    if(auto* Existing=LoadObject<UAnimBlueprint>(nullptr,*PackagePath,nullptr,LOAD_NoWarn))
    {
        if(Existing->TargetSkeleton!=Idle->GetSkeleton() || Existing->ParentClass!=UReelPartyAnimInstance::StaticClass())return nullptr;
        TArray<UEdGraph*> ExistingGraphs;Existing->GetAllGraphs(ExistingGraphs);
        int32 Updated=0;
        for(auto* ExistingGraph:ExistingGraphs)for(UEdGraphNode* N:ExistingGraph->Nodes)
        {
            auto* Player=Cast<UAnimGraphNode_SequencePlayer>(N);
            if(!Player)continue;
            UAnimSequence* Replacement=nullptr;
            const FString StateName=ExistingGraph->GetName();
            if(StateName==TEXT("Idle"))Replacement=Idle;
            else if(StateName==TEXT("Start") || StateName==TEXT("RunStart"))Replacement=Start;
            else if(StateName==TEXT("Stop") || StateName==TEXT("RunStop"))Replacement=Stop;
            else if(StateName==TEXT("Walk"))Replacement=Walk;
            else if(StateName==TEXT("Run"))Replacement=Run;
            else if(StateName==TEXT("Move") && Player->Node.GetSequence())
            {
                const FString Name=Player->Node.GetSequence()->GetName();
                if(Name.EndsWith(TEXT("_Walk")) || Name.Contains(TEXT("_Walk_")))Replacement=Walk;
                else if(Name.EndsWith(TEXT("_Run")) || Name.EndsWith(TEXT("_Run_Loop")))Replacement=Run;
                else if(Name.EndsWith(TEXT("_Sprint")))Replacement=Sprint;
            }
            if(Replacement){Player->Node.SetSequence(Replacement);++Updated;}
        }
        if(Updated<4)return nullptr;
        if(!EnsureInertialization(Existing))return nullptr;
        FKismetEditorUtilities::CompileBlueprint(Existing);
        if(Existing->Status==BS_Error)return nullptr;
        Existing->MarkPackageDirty();FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;
        return UPackage::SavePackage(Existing->GetOutermost(),Existing,*FPackageName::LongPackageNameToFilename(PackagePath,FPackageName::GetAssetPackageExtension()),Args)?Existing:nullptr;
    }
    auto* Factory=NewObject<UAnimBlueprintFactory>();Factory->ParentClass=UReelPartyAnimInstance::StaticClass();Factory->TargetSkeleton=Idle->GetSkeleton();
    auto& Tools=FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
    auto* BP=Cast<UAnimBlueprint>(Tools.CreateAsset(FPackageName::GetLongPackageAssetName(PackagePath),FPackageName::GetLongPackagePath(PackagePath),UAnimBlueprint::StaticClass(),Factory));
    if(!BP)return nullptr;
    TArray<UEdGraph*> Graphs;BP->GetAllGraphs(Graphs);
    UAnimGraphNode_Root* Root=nullptr;
    for(auto* Graph:Graphs)for(UEdGraphNode* N:Graph->Nodes)if(auto* R=Cast<UAnimGraphNode_Root>(N))Root=R;
    if(!Root)return nullptr;
    auto* Graph=Root->GetGraph();
    auto* Machine=Node<UAnimGraphNode_StateMachine>(Graph,-500,0);Machine->AllocateDefaultPins();
    auto* States=Machine->EditorStateMachineGraph.Get();FBlueprintEditorUtils::RenameGraph(States,TEXT("GroundLocomotion"));
    auto* IdleState=State(States,TEXT("Idle"),0,0);
    auto* WalkState=State(States,TEXT("Walk"),300,-250);
    auto* StartState=State(States,TEXT("RunStart"),300,0);
    auto* MoveState=State(States,TEXT("Run"),600,0);
    auto* StopState=State(States,TEXT("RunStop"),300,250);
    bool Valid=true;
    for(UEdGraphNode* N:States->Nodes)if(auto* Entry=Cast<UAnimStateEntryNode>(N))Valid&=Connect(Entry->GetOutputPin(),IdleState->GetInputPin());
    for(auto Pair:{TPair<UAnimStateNode*,UAnimSequence*>(IdleState,Idle),{StartState,Start},{StopState,Stop}})
        Valid&=Connect(Out(Sequence(Pair.Key->BoundGraph,Pair.Value,Pair.Key==IdleState,-300,0)),Pair.Key->GetPoseSinkPinInsideState());
    auto* MoveGraph=MoveState->BoundGraph.Get();
    const FName RunRate=GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,RunPlayRate);
    auto* RunNode=Sequence(MoveGraph,Run,true,-700,0,RunRate);
    UEdGraphPin* MovePose=Out(RunNode);
    if(Sprint)
    {
        auto* Blend=Node<UAnimGraphNode_BlendListByBool>(MoveGraph,-400,0);Blend->AllocateDefaultPins();
        Valid&=Connect(Out(Sequence(MoveGraph,Sprint,true,-700,200,RunRate)),Blend->FindPin(TEXT("BlendPose_0")));
        Valid&=Connect(MovePose,Blend->FindPin(TEXT("BlendPose_1")));
        Valid&=Connect(Out(Variable(MoveGraph,GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,bSprinting),-650,-160)),Blend->FindPin(TEXT("bActiveValue")));
        MovePose=Out(Blend);
    }
    Valid&=Connect(Out(Sequence(WalkState->BoundGraph,Walk ? Walk : Run,true,-300,0,
        GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,WalkPlayRate))),WalkState->GetPoseSinkPinInsideState());
    Valid&=Connect(MovePose,MoveState->GetPoseSinkPinInsideState());
    const FName Walking=GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,bWantsWalk),Running=GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,bWantsRun),Stopping=GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,bWantsStop);
    Valid&=Transition(States,IdleState,WalkState,Walking,1);
    Valid&=Transition(States,IdleState,StartState,Running,2);
    Valid&=Transition(States,WalkState,IdleState,Stopping,1);
    Valid&=Transition(States,WalkState,MoveState,Running,2);
    Valid&=Transition(States,StartState,StopState,Stopping,1);
    Valid&=Transition(States,StartState,WalkState,Walking,2);
    Valid&=Transition(States,StartState,MoveState,NAME_None,3);
    Valid&=Transition(States,MoveState,StopState,Stopping,1);
    Valid&=Transition(States,MoveState,WalkState,Walking,2);
    Valid&=Transition(States,StopState,WalkState,Walking,1);
    Valid&=Transition(States,StopState,StartState,Running,2);
    Valid&=Transition(States,StopState,IdleState,NAME_None,3);
    auto* Slot=Node<UAnimGraphNode_Slot>(Graph,-200,0);Slot->Node.SlotName=TEXT("DefaultSlot");Slot->AllocateDefaultPins();
    Valid&=Connect(Out(Machine),Slot->FindPin(TEXT("Source")));
    Valid&=Connect(Out(Slot),Root->FindPin(TEXT("Result")));
    Valid&=EnsureInertialization(BP);
    FKismetEditorUtilities::CompileBlueprint(BP);
    if(!Valid || BP->Status==BS_Error)return nullptr;
    auto* Defaults=Cast<UReelPartyAnimInstance>(BP->GeneratedClass->GetDefaultObject());
    if(Defaults)Defaults->SetRootMotionMode(ERootMotionMode::RootMotionFromMontagesOnly);
    BP->MarkPackageDirty();FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;
    return UPackage::SavePackage(BP->GetOutermost(),BP,*FPackageName::LongPackageNameToFilename(PackagePath,FPackageName::GetAssetPackageExtension()),Args)?BP:nullptr;
#else
    return nullptr;
#endif
}

#if WITH_EDITOR
#include "AnimStateAliasNode.h"
#include "K2Node_CallFunction.h"
namespace ReelGroundGraph
{
UK2Node_CallFunction* Call(UEdGraph* Graph,FName Function,int32 X,int32 Y)
{
    auto* N=Node<UK2Node_CallFunction>(Graph,X,Y);
    N->SetFromFunction(UReelPartyAnimInstance::StaticClass()->FindFunctionByName(Function));
    N->AllocateDefaultPins();return N;
}
bool PoseTransition(UEdGraph* Graph,UAnimStateNodeBase* From,UAnimStateNode* To,int32 Pose,float Blend,int32 Priority)
{
    auto* T=Node<UAnimStateTransitionNode>(Graph,(From->NodePosX+To->NodePosX)/2,(From->NodePosY+To->NodePosY)/2);
    T->AllocateDefaultPins();T->CreateConnections(From,To);T->CrossfadeDuration=Blend;T->PriorityOrder=Priority;
    auto* Rule=Cast<UAnimationTransitionGraph>(T->BoundGraph);
    auto* Test=Call(Rule,GET_FUNCTION_NAME_CHECKED(UReelPartyAnimInstance,IsGroundPose),-280,0);
    Test->FindPinChecked(TEXT("Pose"))->DefaultValue=FString::FromInt(Pose);
    return Connect(Test->GetReturnValuePin(),Rule->GetResultNode()->FindPin(TEXT("bCanEnterTransition")));
}
}
#endif

UAnimBlueprint* UReelPartyAssetLibrary::BuildGroundStateMachine(const FString& PackagePath,UReelGroundLocomotionData* Data)
{
#if WITH_EDITOR
    using namespace ReelGroundGraph;
    if(!PackagePath.StartsWith(TEXT("/Game/REEL/PartyCombat/ZZZ/")) || !Data || Data->Poses.IsEmpty())return nullptr;
    auto* Skeleton=Data->Poses[0].Animation ? Data->Poses[0].Animation->GetSkeleton() : nullptr;
    if(!Skeleton || Data->Find(TEXT("City.Idle"))==INDEX_NONE || Data->Find(TEXT("Combat.Idle"))==INDEX_NONE)return nullptr;
    for(const auto& P:Data->Poses)if(!P.Animation || P.Animation->GetSkeleton()!=Skeleton)return nullptr;
    // Versioned asset: leave the previous graph available for rollback.
    auto* BP=LoadObject<UAnimBlueprint>(nullptr,*PackagePath,nullptr,LOAD_NoWarn);
    if(!BP) {
    auto* Factory=NewObject<UAnimBlueprintFactory>();Factory->ParentClass=UReelPartyAnimInstance::StaticClass();Factory->TargetSkeleton=Skeleton;
    auto& Tools=FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
    BP=Cast<UAnimBlueprint>(Tools.CreateAsset(FPackageName::GetLongPackageAssetName(PackagePath),FPackageName::GetLongPackagePath(PackagePath),UAnimBlueprint::StaticClass(),Factory));
    }
    if(!BP)return nullptr;
    TArray<UEdGraph*> Graphs;BP->GetAllGraphs(Graphs);UAnimGraphNode_Root* Root=nullptr;
    for(auto* G:Graphs)for(UEdGraphNode* N:G->Nodes)if(auto* R=Cast<UAnimGraphNode_Root>(N))Root=R;
    if(!Root)return nullptr;
    auto* Graph=Root->GetGraph();bool Valid=true;
    const auto OldNodes=Graph->Nodes;
    for(UEdGraphNode* Old:OldNodes)if(Old!=Root)FBlueprintEditorUtils::RemoveNode(BP,Old,true);
    auto* Top=Node<UAnimGraphNode_StateMachine>(Graph,-800,0);Top->AllocateDefaultPins();
    auto* TopGraph=Top->EditorStateMachineGraph.Get();FBlueprintEditorUtils::RenameGraph(TopGraph,TEXT("Locomotion"));
    UAnimStateNode* Scenes[2];
    for(int32 Scene=0;Scene<2;++Scene)
    {
        const FString Prefix=Scene==0 ? TEXT("City.") : TEXT("Combat.");
        Scenes[Scene]=State(TopGraph,Scene==0 ? TEXT("MainWorld") : TEXT("Combat"),Scene*500,0);
        auto* Inner=Node<UAnimGraphNode_StateMachine>(Scenes[Scene]->BoundGraph,-450,0);Inner->AllocateDefaultPins();
        auto* SM=Inner->EditorStateMachineGraph.Get();FBlueprintEditorUtils::RenameGraph(SM,Scene==0 ? TEXT("CityMovement") : TEXT("CombatMovement"));
        Valid&=Connect(Out(Inner),Scenes[Scene]->GetPoseSinkPinInsideState());
        TMap<int32,UAnimStateNode*> States;int32 Position=0;
        for(int32 I=0;I<Data->Poses.Num();++I)
        {
            const auto& P=Data->Poses[I];if(!P.State.ToString().StartsWith(Prefix))continue;
            auto* S=State(SM,*P.State.ToString().RightChop(Prefix.Len()),(Position%4)*360,(Position/4)*300);++Position;States.Add(I,S);
            S->NodeComment=TEXT("Source transitions selected by predicted control data; this state owns animation playback.");
            // Two alternating players inside each state preserve explicit same-state
            // restarts and replicated entry offsets without duplicating visible states.
            auto* Blend=Node<UAnimGraphNode_BlendListByBool>(S->BoundGraph,-240,0);
            auto* Mode=FAnimNode_BlendListBase::StaticStruct()->FindPropertyByName(TEXT("ChildUpateMode"));
            if(!Mode || !Mode->ImportText_Direct(TEXT("ResetChildOnActivate"),Mode->ContainerPtrToValuePtr<void>(&Blend->Node),nullptr,PPF_None))return nullptr;
            Blend->AllocateDefaultPins();
            Valid&=Connect(Call(S->BoundGraph,GET_FUNCTION_NAME_CHECKED(UReelPartyAnimInstance,IsGroundPoseAlternate),-500,-220)->GetReturnValuePin(),Blend->FindPin(TEXT("bActiveValue")));
            for(int32 Alt=0;Alt<2;++Alt)
            {
                auto* Player=Sequence(S->BoundGraph,P.Animation,P.bLoop,-850,Alt*260,GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,GroundPoseRate));
                Player->NodeComment=P.State.ToString();
                for(auto& Pin:Player->ShowPinForProperties)if(Pin.PropertyName==TEXT("StartPosition"))Pin.bShowPin=true;
                Player->ReconstructNode();
                Valid&=Connect(Out(Variable(S->BoundGraph,GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,GroundPoseStartOffset),-1100,Alt*260+80)),Player->FindPin(TEXT("StartPosition")));
                Valid&=Connect(Out(Player),Blend->FindPin(Alt ? TEXT("BlendPose_0") : TEXT("BlendPose_1")));
                auto* Time=Blend->FindPin(Alt ? TEXT("BlendTime_0") : TEXT("BlendTime_1"));
                if(Time)Time->DefaultValue=TEXT("0.1");
            }
            Valid&=Connect(Out(Blend),S->GetPoseSinkPinInsideState());
        }
        for(UEdGraphNode* N:SM->Nodes)if(auto* E=Cast<UAnimStateEntryNode>(N))Valid&=Connect(E->GetOutputPin(),States[Data->Find(FName(*(Prefix+TEXT("Idle"))))]->GetInputPin());
        // Draw recovered edges explicitly, with original transition durations.
        for(const auto& Pair:States)
        {
            TSet<int32> Seen;int32 Priority=1;
            for(const auto& Edge:Data->Poses[Pair.Key].Transitions)
            {
                const int32 Dest=Data->Find(Edge.Destination);
                if(Dest==Pair.Key || !States.Contains(Dest) || Seen.Contains(Dest))continue;
                Seen.Add(Dest);Valid&=PoseTransition(SM,Pair.Value,States[Dest],Dest,Edge.BlendSeconds,Priority++);
            }
        }
        // Network corrections/interruptions may skip an intermediate state.
        // A global alias handles these cases without an all-to-all edge web.
        for(const auto& Pair:States)
        {
            auto* Sync=Node<UAnimStateAliasNode>(SM,Pair.Value->NodePosX-120,Pair.Value->NodePosY+140);
            Sync->bGlobalAlias=false;Sync->StateAliasName=TEXT("SyncTo_")+Pair.Value->GetStateName();Sync->AllocateDefaultPins();
            for(const auto& Other:States)if(Other.Key!=Pair.Key)Sync->GetAliasedStates().Add(Other.Value);
            Valid&=PoseTransition(SM,Sync,Pair.Value,Pair.Key,.1f,1000+Pair.Key);
        }
    }
    for(UEdGraphNode* N:TopGraph->Nodes)if(auto* E=Cast<UAnimStateEntryNode>(N))Valid&=Connect(E->GetOutputPin(),Scenes[0]->GetInputPin());
    Valid&=Transition(TopGraph,Scenes[1],Scenes[0],GET_MEMBER_NAME_CHECKED(UReelPartyAnimInstance,bInCity),1);
    auto* T=Node<UAnimStateTransitionNode>(TopGraph,250,150);T->AllocateDefaultPins();T->CreateConnections(Scenes[0],Scenes[1]);T->CrossfadeDuration=.1f;
    auto* Rule=Cast<UAnimationTransitionGraph>(T->BoundGraph);
    Valid&=Connect(Call(Rule,GET_FUNCTION_NAME_CHECKED(UReelPartyAnimInstance,IsCombatScene),-250,0)->GetReturnValuePin(),Rule->GetResultNode()->FindPin(TEXT("bCanEnterTransition")));
    auto* Inertial=Node<UAnimGraphNode_Inertialization>(Graph,-500,0);Inertial->AllocateDefaultPins();
    auto* Slot=Node<UAnimGraphNode_Slot>(Graph,-200,0);Slot->Node.SlotName=TEXT("DefaultSlot");Slot->AllocateDefaultPins();
    Valid&=Connect(Out(Top),Inertial->FindPin(TEXT("Source"))) && Connect(Out(Inertial),Slot->FindPin(TEXT("Source"))) && Connect(Out(Slot),Root->FindPin(TEXT("Result")));
    if(!Valid)return nullptr;
    FBlueprintEditorUtils::MarkBlueprintAsStructurallyModified(BP);FKismetEditorUtilities::CompileBlueprint(BP);
    if(BP->Status==BS_Error)return nullptr;
    auto* Defaults=CastChecked<UReelPartyAnimInstance>(BP->GeneratedClass->GetDefaultObject());Defaults->SetRootMotionMode(ERootMotionMode::RootMotionFromMontagesOnly);Defaults->SprintBrakeMontage=nullptr;
    BP->MarkPackageDirty();FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;
    return UPackage::SavePackage(BP->GetOutermost(),BP,*FPackageName::LongPackageNameToFilename(PackagePath,FPackageName::GetAssetPackageExtension()),Args)?BP:nullptr;
#else
    return nullptr;
#endif
}

FString UReelPartyAssetLibrary::InspectGroundStateMachine(UAnimBlueprint* BP,UReelGroundLocomotionData* Data)
{
#if WITH_EDITOR
    if(!BP || !Data || !BP->GeneratedClass)return TEXT("{}");
    TArray<UEdGraph*> Graphs;BP->GetAllGraphs(Graphs);int32 Machines=0,States=0,Edges=0,Players=0,Slots=0;bool Matches=true;
    for(auto* G:Graphs)for(UEdGraphNode* N:G->Nodes)
    {
        Machines+=N->IsA<UAnimGraphNode_StateMachine>();States+=N->IsA<UAnimStateNode>();Edges+=N->IsA<UAnimStateTransitionNode>();Slots+=N->IsA<UAnimGraphNode_Slot>();
        if(auto* P=Cast<UAnimGraphNode_SequencePlayer>(N))
        {++Players;const int32 I=Data->Find(FName(*P->NodeComment));Matches&=Data->Poses.IsValidIndex(I) && Data->Poses[I].Animation==P->Node.GetSequence();}
    }
    auto R=MakeShared<FJsonObject>();R->SetNumberField(TEXT("machines"),Machines);R->SetNumberField(TEXT("states"),States);R->SetNumberField(TEXT("transitions"),Edges);R->SetNumberField(TEXT("players"),Players);R->SetNumberField(TEXT("slots"),Slots);R->SetBoolField(TEXT("sequences_match"),Matches);
    R->SetBoolField(TEXT("montages_only"),CastChecked<UReelPartyAnimInstance>(BP->GeneratedClass->GetDefaultObject())->RootMotionMode==ERootMotionMode::RootMotionFromMontagesOnly);
    FString Json;auto W=TJsonWriterFactory<>::Create(&Json);FJsonSerializer::Serialize(R,W);return Json;
#else
    return TEXT("{}");
#endif
}
