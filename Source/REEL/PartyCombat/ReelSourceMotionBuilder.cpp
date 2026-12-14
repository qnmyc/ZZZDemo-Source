#include "PartyCombat/ReelPartyAssetLibrary.h"
#if WITH_EDITOR
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "Animation/AnimData/IAnimationDataController.h"
#include "Animation/AnimData/IAnimationDataModel.h"
#include "AssetToolsModule.h"
#include "IAssetTools.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#include "Misc/AutomationTest.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/SkeletalMeshSocket.h"
#endif

bool UReelPartyAssetLibrary::ConfigureSourceSocket(USkeletalMesh* Mesh,FName SocketName,FName BoneName,FTransform ComponentTransform)
{
#if WITH_EDITOR
    if(!Mesh || !Mesh->GetPathName().StartsWith(TEXT("/Game/ZZZ/")) || SocketName.IsNone() || ComponentTransform.ContainsNaN())return false;
    const auto& Ref=Mesh->GetRefSkeleton();const int32 Bone=Ref.FindBoneIndex(BoneName);
    if(Bone==INDEX_NONE)return false;
    FTransform ParentWorld=Ref.GetRefBonePose()[Bone];
    for(int32 Parent=Ref.GetParentIndex(Bone);Parent!=INDEX_NONE;Parent=Ref.GetParentIndex(Parent))ParentWorld*=Ref.GetRefBonePose()[Parent];
    const FTransform Local=ComponentTransform.GetRelativeTransform(ParentWorld);
    USkeletalMeshSocket* Socket=nullptr;
    for(auto& Candidate:Mesh->GetMeshOnlySocketList())if(Candidate && Candidate->SocketName==SocketName)Socket=Candidate;
    if(!Socket){Socket=NewObject<USkeletalMeshSocket>(Mesh);Mesh->GetMeshOnlySocketList().Add(Socket);}
    Socket->SocketName=SocketName;Socket->BoneName=BoneName;Socket->RelativeLocation=Local.GetLocation();
    Socket->RelativeRotation=Local.Rotator();Socket->RelativeScale=Local.GetScale3D();
    Mesh->PostEditChange();Mesh->MarkPackageDirty();FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;
    return UPackage::SavePackage(Mesh->GetOutermost(),Mesh,*FPackageName::LongPackageNameToFilename(Mesh->GetOutermost()->GetName(),FPackageName::GetAssetPackageExtension()),Args);
#else
    return false;
#endif
}

UAnimSequence* UReelPartyAssetLibrary::BuildSourceRootMotion(UAnimSequence* Source,const FString& PackagePath,
    const TArray<FVector>& Positions,const TArray<FQuat>& Rotations,bool bCombat)
{
#if WITH_EDITOR
    if(!Source || !Source->GetSkeleton() || !PackagePath.StartsWith(TEXT("/Game/REEL/PartyCombat/ZZZ/")))return nullptr;
    const auto* Model=Source->GetDataModel();
    const int32 Count=Model ? Model->GetNumberOfKeys() : 0;
    if(Count<2 || Positions.Num()!=Count || Rotations.Num()!=Count)return nullptr;
    for(int32 Frame=0;Frame<Count;++Frame)
        if(Positions[Frame].ContainsNaN() || Rotations[Frame].ContainsNaN() || !Rotations[Frame].IsNormalized())return nullptr;
    auto* Existing=LoadObject<UAnimSequence>(nullptr,*PackagePath,nullptr,LOAD_NoWarn);
    if(Existing && Existing->GetSkeleton()!=Source->GetSkeleton())return nullptr;
    const auto& Ref=Source->GetSkeleton()->GetReferenceSkeleton();
    if(Ref.GetNum()==0)return nullptr;
    const FName RootName=Ref.GetBoneName(0);
    TArray<FTransform> OriginalRoots,NewRoots;
    const FTransform InitialMotion(Rotations[0],Positions[0]);
    for(int32 Frame=0;Frame<Count;++Frame)
    {
        const FTransform Original=Model->IsValidBoneTrackName(RootName) ? Model->GetBoneTrackTransform(RootName,FFrameNumber(Frame)) : Ref.GetRefBonePose()[0];
        const FTransform Motion=FTransform(Rotations[Frame],Positions[Frame]).GetRelativeTransform(InitialMotion);
        FTransform Root=Original*Motion;
        // Retain the FBX root scale. UE removes the reference root transform during
        // extraction; normalizing only the animation scale would multiply travel by 100.
        OriginalRoots.Add(Original);NewRoots.Add(Root);
    }
    auto& Tools=FModuleManager::LoadModuleChecked<FAssetToolsModule>(TEXT("AssetTools")).Get();
    auto* Result=Existing ? Existing : Cast<UAnimSequence>(Tools.DuplicateAsset(FPackageName::GetLongPackageAssetName(PackagePath),FPackageName::GetLongPackagePath(PackagePath),Source));
    if(!Result)return nullptr;
    auto& Controller=Result->GetController();
    Controller.OpenBracket(FText::FromString(TEXT("Recover source root motion")),false);
    bool Valid=true;
    for(int32 Bone=0;Bone<Ref.GetNum();++Bone)
    {
        if(Bone!=0 && Ref.GetParentIndex(Bone)!=0)continue;
        const FName Name=Ref.GetBoneName(Bone);
        TArray<FVector> Translations,Scales;TArray<FQuat> Quaternions;
        for(int32 Frame=0;Frame<Count;++Frame)
        {
            FTransform Converted=NewRoots[Frame];
            if(Bone!=0)
            {
                const FTransform Local=Model->IsValidBoneTrackName(Name) ? Model->GetBoneTrackTransform(Name,FFrameNumber(Frame)) : Ref.GetRefBonePose()[Bone];
                // Recovery clips retain the previous attack's absolute source offset.
                // Rebase the WHOLE pose, not only the motion delta, to this clip's origin.
                // Otherwise an End clip starts metres ahead of the capsule and snaps back at idle.
                const FTransform PhaseWorld=(Local*OriginalRoots[Frame]).GetRelativeTransform(InitialMotion);
                Converted=PhaseWorld.GetRelativeTransform(NewRoots[Frame]);
                Valid&=(Converted*NewRoots[Frame]).Equals(PhaseWorld,.001f);
            }
            Translations.Add(Converted.GetTranslation());Quaternions.Add(Converted.GetRotation());Scales.Add(Converted.GetScale3D());
        }
        if(!Result->GetDataModel()->IsValidBoneTrackName(Name))Valid&=Controller.AddBoneCurve(Name,false);
        Valid&=Controller.SetBoneTrackKeys(Name,Translations,Quaternions,Scales,false);
    }
    Controller.CloseBracket(false);
    if(!Valid)return nullptr;
    Result->bEnableRootMotion=bCombat;
    Result->bUseNormalizedRootMotionScale=false;
    Result->bForceRootLock=true;
    Result->RootMotionRootLock=ERootMotionRootLock::AnimFirstFrame;
    Result->MarkPackageDirty();FSavePackageArgs Args;Args.TopLevelFlags=RF_Public|RF_Standalone;
    return UPackage::SavePackage(Result->GetOutermost(),Result,*FPackageName::LongPackageNameToFilename(PackagePath,FPackageName::GetAssetPackageExtension()),Args)?Result:nullptr;
#else
    return nullptr;
#endif
}

FString UReelPartyAssetLibrary::RunDevelopmentLoginChecks()
{
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
    auto& Framework=FAutomationTestFramework::Get();
    if (Framework.GetCurrentTest()) return TEXT("ERROR: another automation check is active");
    Framework.StartTestByName(TEXT("FReelDemoLoginTest"),0);
    if (!Framework.GetCurrentTest()) return TEXT("ERROR: login check was not registered");
    FAutomationTestExecutionInfo Info;
    const bool Success=Framework.StopTest(Info);
    FString Result;
    for (const auto& Entry:Info.GetEntries()) if (Entry.Event.Type==EAutomationEventType::Error) Result+=Entry.Event.Message+TEXT("\n");
    return Result+FString::Printf(TEXT("FReelDemoLoginTest: %s (%d errors)"),Success && Info.GetErrorTotal()==0 ? TEXT("PASS") : TEXT("FAIL"),Info.GetErrorTotal());
#else
    return TEXT("ERROR: editor development checks unavailable");
#endif
}

FString UReelPartyAssetLibrary::RunSourceGroundDataChecks()
{
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
    auto& Framework=FAutomationTestFramework::Get();
    if (Framework.GetCurrentTest()) return TEXT("ERROR: another automation check is active");
    Framework.StartTestByName(TEXT("FReelSourceGroundTest"),0);
    if (!Framework.GetCurrentTest()) return TEXT("ERROR: ground data check was not registered");
    FAutomationTestExecutionInfo Info;
    const bool Success=Framework.StopTest(Info);
    FString Result;
    for (const auto& Entry:Info.GetEntries()) if (Entry.Event.Type==EAutomationEventType::Error) Result+=Entry.Event.Message+TEXT("\n");
    return Result+FString::Printf(TEXT("FReelSourceGroundTest: %s (%d errors)"),Success && Info.GetErrorTotal()==0 ? TEXT("PASS") : TEXT("FAIL"),Info.GetErrorTotal());
#else
    return TEXT("ERROR: editor development checks unavailable");
#endif
}

FString UReelPartyAssetLibrary::RunSourceDataChecks()
{
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
    auto& Framework=FAutomationTestFramework::Get();
    if(Framework.GetCurrentTest())return TEXT("ERROR: another automation check is active");
    FString Result;
    for(const TCHAR* Name:{TEXT("FReelSourceGroundTest"),TEXT("FReelWorkbenchPreviewTest"),TEXT("FReelControlGenerationTest"),TEXT("FReelControlSceneTest"),TEXT("FReelControlFacingTest"),TEXT("FReelSourceHitScheduleTest"),TEXT("FReelSourceComboWindowTest"),TEXT("FReelCombatTravelFollowTest"),TEXT("FReelSprintTransitionTest"),TEXT("FReelCameraCollisionRecoveryTest"),TEXT("FReelCameraViewTargetResetTest"),TEXT("FReelCombatInputRegressionTest"),TEXT("FReelCityWidgetTest")})
    {
        Framework.StartTestByName(Name,0);
        if(!Framework.GetCurrentTest())return TEXT("ERROR: source data test was not registered");
        FAutomationTestExecutionInfo Info;
        const bool Success=Framework.StopTest(Info);
        for(const auto& Entry:Info.GetEntries()) if(Entry.Event.Type==EAutomationEventType::Error) Result+=Entry.Event.Message+TEXT("\n");
        Result+=FString::Printf(TEXT("%s: %s (%d errors, %d warnings)\n"),Name,Success && Info.GetErrorTotal()==0 ? TEXT("PASS") : TEXT("FAIL"),Info.GetErrorTotal(),Info.GetWarningTotal());
    }
    return Result;
#else
    return TEXT("ERROR: editor development checks unavailable");
#endif
}


