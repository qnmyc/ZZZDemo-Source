#include "PartyCombat/ReelPartyAssetLibrary.h"
#if WITH_EDITOR
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "ReferenceSkeleton.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#endif

USkeletalMesh* UReelPartyAssetLibrary::BuildRetargetMesh(USkeletalMesh* Source, const FString& PackagePath, UAnimSequence* ReferenceAnimation)
{
#if WITH_EDITOR
    if (!Source || !PackagePath.StartsWith(TEXT("/Game/REEL/PartyCombat/ZZZLocomotion/Rigs/"))) return nullptr;
    auto* Package = CreatePackage(*PackagePath);
    // On a fresh editor session the generated package may exist only on disk.
    // Resolve its exports before finding/reusing objects or saving the package.
    Package->FullyLoad();
    const FName Name(*FPackageName::GetLongPackageAssetName(PackagePath));
    auto* Result = FindObject<USkeletalMesh>(Package, *Name.ToString());
    if (Result == Source) return nullptr;
    if (!Result)
    {
        Result = DuplicateObject<USkeletalMesh>(Source, Package, Name);
        if (!Result) return nullptr;
        Result->SetFlags(RF_Public | RF_Standalone);
        FAssetRegistryModule::AssetCreated(Result);
    }
    // UE 5.8's IK processor strips local reference scales before applying pose
    // offsets, then recomposes globals. Imported 100x roots therefore need a
    // unit-scale preview reference. Keep the source mesh and shared skeleton
    // untouched; the animation author restores their scale representation later.
    FReferenceSkeleton Reference = Source->GetRefSkeleton();
    TArray<FTransform> Globals = Reference.GetRawRefBonePose();
    // Extracted ZZZ prefab transforms differ from the clip's authored bone axes
    // and translations. Calibrate the source reference to a real animation pose,
    // so FK deltas are measured in the same local basis as the source tracks.
    if (ReferenceAnimation)
    {
        if (ReferenceAnimation->GetSkeleton() != Source->GetSkeleton()) return nullptr;
        const auto* Model = ReferenceAnimation->GetDataModel();
        if (!Model) return nullptr;
        for (int32 Index = 0; Index < Globals.Num(); ++Index)
        {
            const FName Bone = Reference.GetBoneName(Index);
            if (Model->IsValidBoneTrackName(Bone)) Globals[Index] = Model->GetBoneTrackTransform(Bone, FFrameNumber(0));
        }
    }
    for (int32 Index = 0; Index < Globals.Num(); ++Index)
    {
        const int32 Parent = Reference.GetRawParentIndex(Index);
        if (Parent != INDEX_NONE) Globals[Index] = Globals[Index] * Globals[Parent];
    }
    for (FTransform& Transform : Globals) Transform.SetScale3D(FVector::OneVector);
    {
        FReferenceSkeletonModifier Modifier(Reference, nullptr);
        for (int32 Index = 0; Index < Globals.Num(); ++Index)
        {
            const int32 Parent = Reference.GetRawParentIndex(Index);
            Modifier.UpdateRefPoseTransform(Index, Parent == INDEX_NONE ? Globals[Index] : Globals[Index].GetRelativeTransform(Globals[Parent]));
        }
    }
    Result->SetRefSkeleton(Reference);
    Result->CalculateInvRefMatrices();
    Result->MarkPackageDirty();
    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    return UPackage::SavePackage(Package, Result,
        *FPackageName::LongPackageNameToFilename(PackagePath, FPackageName::GetAssetPackageExtension()), Args) ? Result : nullptr;
#else
    return nullptr;
#endif
}
