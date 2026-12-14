#include "AI/ReelAIAssetLibrary.h"

#if WITH_EDITOR
#include "AI/ReelBehaviorNodes.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "BehaviorTree/BehaviorTree.h"
#include "BehaviorTree/BlackboardData.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Object.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Bool.h"
#include "BehaviorTree/Blackboard/BlackboardKeyType_Vector.h"
#include "BehaviorTree/Composites/BTComposite_Selector.h"
#include "BehaviorTree/Composites/BTComposite_Sequence.h"
#include "BehaviorTree/Tasks/BTTask_Wait.h"
#include "Editor.h"
#include "Builders/CubeBuilder.h"
#include "ActorFactories/ActorFactory.h"
#include "GameFramework/PlayerStart.h"
#include "EngineUtils.h"
#include "NavMesh/NavMeshBoundsVolume.h"
#include "NavigationSystem.h"
#include "Misc/PackageName.h"
#include "AI/ReelEncounterDirector.h"

namespace
{
template<typename T> T* MakeAsset(const FString& Name)
{
    const FString PackageName = TEXT("/Game/REEL/AI/") + Name;
    if (T* Existing = LoadObject<T>(nullptr, *(PackageName + TEXT(".") + Name), nullptr, LOAD_NoWarn)) return Existing;
    UPackage* Package = CreatePackage(*PackageName);
    T* Asset = NewObject<T>(Package, *Name, RF_Public | RF_Standalone | RF_Transactional);
    FAssetRegistryModule::AssetCreated(Asset);
    Asset->MarkPackageDirty();
    return Asset;
}
}
#endif

FString UReelAIAssetLibrary::PrepareCombatAI()
{
#if WITH_EDITOR
    UBlackboardData* Blackboard = MakeAsset<UBlackboardData>(TEXT("BB_ReelEnemy"));
    // BlackboardData creates its built-in SelfActor entry during construction.
    // An existing built-in entry does not mean our combat keys were authored.
    if (!Blackboard->Keys.ContainsByPredicate([](const FBlackboardEntry& Entry) { return Entry.EntryName == TEXT("TargetActor"); }))
    {
        FBlackboardEntry& Target = Blackboard->Keys.AddDefaulted_GetRef();
        Target.EntryName = TEXT("TargetActor");
        auto* KeyType = NewObject<UBlackboardKeyType_Object>(Blackboard);
        KeyType->BaseClass = AActor::StaticClass();
        Target.KeyType = KeyType;
        for (const FName Key : {FName(TEXT("Disabled")), FName(TEXT("InAttackRange")), FName(TEXT("Threat")), FName(TEXT("TooClose"))})
        {
            auto& Entry = Blackboard->Keys.AddDefaulted_GetRef();
            Entry.EntryName = Key;
            Entry.KeyType = NewObject<UBlackboardKeyType_Bool>(Blackboard);
        }
        auto& Retreat = Blackboard->Keys.AddDefaulted_GetRef();
        Retreat.EntryName = TEXT("RetreatLocation");
        Retreat.KeyType = NewObject<UBlackboardKeyType_Vector>(Blackboard);
        Blackboard->MarkPackageDirty();
    }
    UBehaviorTree* Tree = MakeAsset<UBehaviorTree>(TEXT("BT_ReelEnemy"));
    if (!Tree->RootNode)
    {
        Tree->BlackboardAsset = Blackboard;
        auto* Root = NewObject<UBTComposite_Selector>(Tree, TEXT("CombatSelector"), RF_Transactional);
        Tree->RootNode = Root;
        Root->Services.Add(NewObject<UReelBTService_CombatState>(Tree, NAME_None, RF_Transactional));
        const auto Wait = [Tree](float Seconds)
        {
            auto* Node = NewObject<UBTTask_Wait>(Tree, NAME_None, RF_Transactional);
            Node->WaitTime = Seconds;
            Node->RandomDeviation = 0.f;
            return Node;
        };
        const auto Flag = [Tree](FName Key, bool Expected)
        {
            auto* Node = NewObject<UReelBTDecorator_CombatFlag>(Tree, NAME_None, RF_Transactional);
            Node->Configure(Key, Expected);
            return Node;
        };
        auto& Disabled = Root->Children.AddDefaulted_GetRef();
        Disabled.ChildTask = Wait(.2f);
        Disabled.Decorators.Add(Flag(TEXT("Disabled"), true));

        auto& Retreat = Root->Children.AddDefaulted_GetRef();
        Retreat.ChildTask = NewObject<UReelBTTask_Retreat>(Tree, NAME_None, RF_Transactional);
        Retreat.Decorators.Add(Flag(TEXT("TooClose"), true));

        auto* Defend = NewObject<UBTComposite_Sequence>(Tree, TEXT("Defend"), RF_Transactional);
        auto& DefenseEntry = Root->Children.AddDefaulted_GetRef();
        DefenseEntry.ChildComposite = Defend;
        DefenseEntry.Decorators.Add(Flag(TEXT("Threat"), true));
        auto* DefenseAction = NewObject<UReelBTTask_CombatAction>(Tree, NAME_None, RF_Transactional);
        DefenseAction->bDefend = true;
        Defend->Children.AddDefaulted_GetRef().ChildTask = DefenseAction;
        Defend->Children.AddDefaulted_GetRef().ChildTask = Wait(.8f);

        auto* Attack = NewObject<UBTComposite_Sequence>(Tree, TEXT("Attack"), RF_Transactional);
        auto& AttackEntry = Root->Children.AddDefaulted_GetRef();
        AttackEntry.ChildComposite = Attack;
        AttackEntry.Decorators.Add(Flag(TEXT("InAttackRange"), true));
        Attack->Children.AddDefaulted_GetRef().ChildTask = NewObject<UReelBTTask_CombatAction>(Tree, NAME_None, RF_Transactional);
        Attack->Children.AddDefaulted_GetRef().ChildTask = Wait(1.1f);

        auto& Chase = Root->Children.AddDefaulted_GetRef();
        Chase.ChildTask = NewObject<UReelBTTask_Chase>(Tree, NAME_None, RF_Transactional);
        // TargetActor is an object key; the same basic Set/NotSet operation applies.
        Chase.Decorators.Add(Flag(TEXT("TargetActor"), true));
        Root->Children.AddDefaulted_GetRef().ChildTask = Wait(.25f);
        Tree->MarkPackageDirty();
    }

    UWorld* World = GEditor->GetEditorWorldContext().World();
    if (!World || (World->GetPackage()->GetName() != TEXT("/Game/ThirdPerson/Lvl_ThirdPerson") &&
        World->GetPackage()->GetName() != TEXT("/Game/REEL/Maps/CombatYard")))
        return TEXT("{\"success\":false,\"error\":\"Load the REEL ThirdPerson map\"}");
    ANavMeshBoundsVolume* Bounds = nullptr;
    for (TActorIterator<ANavMeshBoundsVolume> It(World); It; ++It)
        if (It->GetActorLabel() == TEXT("REEL_NavigationBounds")) Bounds = *It;
    if (!Bounds)
    {
        FVector Center = FVector::ZeroVector;
        for (TActorIterator<APlayerStart> It(World); It; ++It) { Center = It->GetActorLocation(); break; }
        Bounds = World->SpawnActor<ANavMeshBoundsVolume>(Center, FRotator::ZeroRotator);
        Bounds->SetActorLabel(TEXT("REEL_NavigationBounds"));
    }
    auto* Builder = NewObject<UCubeBuilder>(GetTransientPackage());
    Builder->X = 7000.f;
    Builder->Y = 7000.f;
    Builder->Z = 3000.f;
    // Match the editor's volume factory: it initializes the UModel, polys and
    // brush component before invoking the builder and preparing its collision.
    UActorFactory::CreateBrushForVolumeActor(Bounds, Builder);
    Bounds->SetIsSpatiallyLoaded(false);
    Bounds->MarkPackageDirty();
    for (TActorIterator<AReelEncounterDirector> It(World); It; ++It)
    {
        It->SetIsSpatiallyLoaded(false);
        It->MarkPackageDirty();
    }
    if (auto* Nav = UNavigationSystemV1::GetCurrent(World))
    {
        Nav->OnNavigationBoundsUpdated(Bounds);
        Nav->Build();
    }
    return TEXT("{\"success\":true,\"tree\":\"/Game/REEL/AI/BT_ReelEnemy\",\"blackboard\":\"/Game/REEL/AI/BB_ReelEnemy\"}");
#else
    return TEXT("{\"success\":false,\"error\":\"Editor only\"}");
#endif
}
