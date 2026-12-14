#include "Equipment/ReelRifleAssetLibrary.h"

#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "HAL/FileManager.h"
#include "Engine/StaticMesh.h"
#include "Animation/AnimBlueprint.h"
#include "Animation/AnimationAsset.h"
#include "Animation/BlendSpace.h"
#include "AnimGraphNode_Base.h"
#include "EdGraph/EdGraph.h"
#include "Kismet2/KismetEditorUtilities.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#endif

FString UReelRifleAssetLibrary::ImportLyraRifle()
{
#if WITH_EDITOR
    const FString SourceDirectory = TEXT("../../LyraTemplate/Plugins/GameFeatures/SimpleExperience/Content/");
    const FString SourceRoot = TEXT("/SimpleExperience/");
    const FString RiflePackage = TEXT("/SimpleExperience/Item/Weapon/Scar/Mesh/SM_Scar");
    const FString DestinationRoot = TEXT("/Game/REEL/Imported/Lyra/");
    const FString DestinationMesh = DestinationRoot + TEXT("Item/Weapon/Scar/Mesh/SM_Scar.SM_Scar");
    const FString DestinationPackage = DestinationRoot + TEXT("Item/Weapon/Scar/Mesh/SM_Scar");
    if (FPackageName::DoesPackageExist(DestinationPackage) && LoadObject<UStaticMesh>(nullptr, *DestinationMesh, nullptr, LOAD_NoWarn))
        return TEXT("{\"success\":true,\"alreadyImported\":true}");
    if (!IFileManager::Get().DirectoryExists(*SourceDirectory))
        return TEXT("{\"success\":false,\"error\":\"Source Lyra content directory is missing\"}");

    // Mount only for reading and use AssetTools' package copy/remapping; never copy
    // opaque .uasset files or consolidate/delete source objects in the reference project.
    FPackageName::RegisterMountPoint(SourceRoot, SourceDirectory);
    auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry")).Get();
    Registry.ScanPathsSynchronous({SourceRoot.LeftChop(1)}, true);
    TArray<FName> Pending = {FName(*RiflePackage)};
    TSet<FName> Seen;
    TMap<FString, FString> Copies;
    while (!Pending.IsEmpty())
    {
        const FName Package = Pending.Pop(EAllowShrinking::No);
        if (Seen.Contains(Package)) continue;
        Seen.Add(Package);
        const FString Name = Package.ToString();
        if (Name.StartsWith(TEXT("/Engine/")) || Name.StartsWith(TEXT("/Script/"))) continue;
        if (!Name.StartsWith(SourceRoot))
            return FString::Printf(TEXT("{\"success\":false,\"error\":\"External dependency requires inspection: %s\"}"), *Name);
        Copies.Add(Name, DestinationRoot + Name.RightChop(SourceRoot.Len()));
        TArray<FName> Dependencies;
        Registry.GetDependencies(Package, Dependencies, UE::AssetRegistry::EDependencyCategory::Package);
        Pending.Append(Dependencies);
    }
    if (!FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get().AdvancedCopyPackages(Copies, true, false))
        return TEXT("{\"success\":false,\"error\":\"Editor dependency copy failed\"}");
    // The unattended checkout/save path may skip packages without reporting a
    // copy failure. Persist and register every destination explicitly, then
    // verify the physical packages rather than trusting an in-memory load.
    TArray<FString> SavedFiles;
    for (const auto& Copy : Copies)
    {
        UPackage* Package = FindPackage(nullptr, *Copy.Value);
        UObject* Asset = Package ? StaticFindObject(UObject::StaticClass(), Package, *FPackageName::GetLongPackageAssetName(Copy.Value)) : nullptr;
        if (!Asset) return FString::Printf(TEXT("{\"success\":false,\"error\":\"Copied asset missing: %s\"}"), *Copy.Value);
        Asset->ClearFlags(RF_Transient);
        Asset->SetFlags(RF_Public | RF_Standalone);
        Package->ClearFlags(RF_Transient);
        FAssetRegistryModule::AssetCreated(Asset);
        const FString Filename = FPackageName::LongPackageNameToFilename(Copy.Value, FPackageName::GetAssetPackageExtension());
        IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
        FSavePackageArgs Save;
        Save.TopLevelFlags = RF_Public | RF_Standalone;
        if (!UPackage::SavePackage(Package, Asset, *Filename, Save) || !IFileManager::Get().FileExists(*Filename))
            return FString::Printf(TEXT("{\"success\":false,\"error\":\"Copied package was not saved: %s\"}"), *Copy.Value);
        SavedFiles.Add(Filename);
    }
    Registry.ScanFilesSynchronous(SavedFiles, true);
    UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *DestinationMesh);
    return FString::Printf(TEXT("{\"success\":%s,\"packages\":%d,\"mesh\":\"%s\"}"), Mesh ? TEXT("true") : TEXT("false"), Copies.Num(), *DestinationMesh);
#else
    return TEXT("{\"success\":false,\"error\":\"Editor operation only\"}");
#endif
}

FString UReelRifleAssetLibrary::BuildRifleAnimationBlueprint()
{
#if WITH_EDITOR
    const FString Folder = TEXT("/Game/REEL/Combat/Rifle");
    const FString BlueprintPath = Folder + TEXT("/ABP_ReelRifle.ABP_ReelRifle");
    UAnimBlueprint* Blueprint = LoadObject<UAnimBlueprint>(nullptr, *BlueprintPath, nullptr, LOAD_NoWarn);
    if (Blueprint) return TEXT("{\"success\":true,\"alreadyBuilt\":true}");
    UAnimBlueprint* Source = LoadObject<UAnimBlueprint>(nullptr, TEXT("/Game/Characters/Mannequins/Anims/Unarmed/ABP_Unarmed.ABP_Unarmed"));
    if (!Source) return TEXT("{\"success\":false,\"error\":\"Template animation blueprint missing\"}");
    auto& Tools = FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
    Blueprint = Cast<UAnimBlueprint>(Tools.DuplicateAsset(TEXT("ABP_ReelRifle"), Folder, Source));
    if (!Blueprint) return TEXT("{\"success\":false,\"error\":\"Animation blueprint duplication failed\"}");
    TArray<UEdGraph*> Graphs;
    Blueprint->GetAllGraphs(Graphs);
    TArray<UAnimGraphNode_Base*> Nodes;
    TArray<UAnimationAsset*> Referenced;
    for (UEdGraph* Graph : Graphs)
        for (UEdGraphNode* Node : Graph->Nodes)
            if (auto* AnimNode = Cast<UAnimGraphNode_Base>(Node))
            {
                Nodes.Add(AnimNode);
                AnimNode->GetAllAnimationSequencesReferred(Referenced);
            }
    const auto FindRifleSequence = [](UAnimationAsset* Asset) -> UAnimationAsset*
    {
        FString Path = Asset->GetPathName();
        Path.ReplaceInline(TEXT("/Unarmed/"), TEXT("/Rifle/"));
        Path.ReplaceInline(TEXT("Unarmed"), TEXT("Rifle"));
        if (Asset->GetName() == TEXT("MM_Idle")) Path = TEXT("/Game/Characters/Mannequins/Anims/Rifle/MF_Rifle_Idle_ADS.MF_Rifle_Idle_ADS");
        else if (Asset->GetName() == TEXT("MM_Jump")) Path = TEXT("/Game/Characters/Mannequins/Anims/Rifle/Jump/MM_Rifle_Jump_Start.MM_Rifle_Jump_Start");
        else if (Asset->GetName() == TEXT("MM_Fall_Loop")) Path = TEXT("/Game/Characters/Mannequins/Anims/Rifle/Jump/MM_Rifle_Jump_Fall_Loop.MM_Rifle_Jump_Fall_Loop");
        else if (Asset->GetName() == TEXT("MM_Land")) Path = TEXT("/Game/Characters/Mannequins/Anims/Rifle/Jump/MM_Rifle_Jump_Fall_Land.MM_Rifle_Jump_Fall_Land");
        if (Path == Asset->GetPathName()) return nullptr;
        return LoadObject<UAnimationAsset>(nullptr, *Path, nullptr, LOAD_NoWarn);
    };
    TMap<UAnimationAsset*, UAnimationAsset*> Replacements;
    int32 Replaced = 0;
    for (UAnimationAsset* Asset : Referenced)
    {
        if (!Asset || Replacements.Contains(Asset)) continue;
        if (auto* BlendSpace = Cast<UBlendSpace>(Asset))
        {
            auto* Copy = Cast<UAnimationAsset>(Tools.DuplicateAsset(Asset->GetName() + TEXT("_Rifle"), Folder, Asset));
            if (!Copy) continue;
            TArray<UAnimationAsset*> Sequences;
            BlendSpace->GetAllAnimationSequencesReferred(Sequences);
            TMap<UAnimationAsset*, UAnimationAsset*> SequenceMap;
            for (UAnimationAsset* Sequence : Sequences)
                if (Sequence && Sequence != Asset)
                    if (UAnimationAsset* Rifle = FindRifleSequence(Sequence)) { SequenceMap.Add(Sequence, Rifle); ++Replaced; }
            Copy->ReplaceReferredAnimations(SequenceMap);
            Copy->MarkPackageDirty();
            Replacements.Add(Asset, Copy);
        }
        else if (UAnimationAsset* Rifle = FindRifleSequence(Asset)) { Replacements.Add(Asset, Rifle); ++Replaced; }
    }
    for (UAnimGraphNode_Base* Node : Nodes) Node->ReplaceReferredAnimations(Replacements);
    FKismetEditorUtilities::CompileBlueprint(Blueprint);
    Blueprint->MarkPackageDirty();
    return FString::Printf(TEXT("{\"success\":%s,\"replacedAnimations\":%d}"),
        Blueprint->Status == BS_Error ? TEXT("false") : TEXT("true"), Replaced);
#else
    return TEXT("{\"success\":false,\"error\":\"Editor operation only\"}");
#endif
}
