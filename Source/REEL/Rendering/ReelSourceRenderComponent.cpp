#include "Rendering/ReelSourceRenderComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "Player/ReelGASPlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"

UReelSourceRenderComponent::UReelSourceRenderComponent()
{
    PrimaryComponentTick.bCanEverTick = true;
    PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
    bTickInEditor = true;
    SetIsReplicatedByDefault(false);
}

void UReelSourceRenderComponent::OnRegister()
{
    Super::OnRegister();
    if (GetNetMode()==NM_DedicatedServer || IsTemplate()) SetComponentTickEnabled(false);
}

void UReelSourceRenderComponent::ReleaseMaterials()
{
    if (Mesh.IsValid())
        for (int32 Index=0;Index<DynamicMaterials.Num();++Index)
            if (DynamicMaterials[Index] && Mesh->GetMaterial(Index)==DynamicMaterials[Index] && OriginalMaterials.IsValidIndex(Index))
                Mesh->SetMaterial(Index,OriginalMaterials[Index]);
    DynamicMaterials.Reset();OriginalMaterials.Reset();BoundAsset.Reset();
}

void UReelSourceRenderComponent::OnUnregister()
{
    ReleaseMaterials();Mesh.Reset();SceneKeyLight.Reset();
    Super::OnUnregister();
}

bool UReelSourceRenderComponent::RefreshMaterials()
{
    ACharacter* Character=Cast<ACharacter>(GetOwner());
    USkeletalMeshComponent* Target=Character ? Character->GetMesh() : GetOwner()->FindComponentByClass<USkeletalMeshComponent>();
    if (!Target || !Target->GetSkeletalMeshAsset()) return false;
    if (Mesh==Target && BoundAsset==Target->GetSkeletalMeshAsset() && DynamicMaterials.Num()==Target->GetNumMaterials()) return true;
    ReleaseMaterials();Mesh=Target;BoundAsset=Target->GetSkeletalMeshAsset();
    for (int32 Index=0;Index<Target->GetNumMaterials();++Index)
    {
        UMaterialInterface* Source=Target->GetMaterial(Index);
        OriginalMaterials.Add(Source);
        UMaterialInstanceDynamic* Instance=Source ? UMaterialInstanceDynamic::Create(Source,this) : nullptr;
        DynamicMaterials.Add(Instance);
        if (Instance) Target->SetMaterial(Index,Instance);
    }
    return true;
}

void UReelSourceRenderComponent::TickComponent(float DeltaTime,ELevelTick TickType,FActorComponentTickFunction* ThisTickFunction)
{
    Super::TickComponent(DeltaTime,TickType,ThisTickFunction);
    if (GetNetMode()==NM_DedicatedServer || !GetOwner() || !RefreshMaterials()) return;
    LightSearchRemaining-=DeltaTime;
    if (!KeyLightOverride && LightSearchRemaining<=0.f)
    {
        LightSearchRemaining=2.f;
        ADirectionalLight* Best=nullptr;float Intensity=-1.f;
        for(TActorIterator<ADirectionalLight> It(GetWorld());It;++It)
            if(auto* Light=It->GetLightComponent();Light && Light->IsVisible() && Light->Intensity>Intensity)
            { Best=*It;Intensity=Light->Intensity; }
        SceneKeyLight=Best;
    }
    ADirectionalLight* Light=KeyLightOverride ? KeyLightOverride.Get() : SceneKeyLight.Get();
    FVector LightDirection=Light ? -Light->GetActorForwardVector() : FallbackLightDirection.GetSafeNormal();
    const bool bHasHead=Mesh->GetBoneIndex(HeadBone)!=INDEX_NONE;
    const FTransform Head=bHasHead ? Mesh->GetSocketTransform(HeadBone,RTS_World) : GetOwner()->GetActorTransform();
    const FVector Forward=Head.TransformVectorNoScale(HeadForwardAxis).GetSafeNormal();
    const FVector Right=Head.TransformVectorNoScale(HeadRightAxis).GetSafeNormal();
    // The isolated portrait can face away from the yard sun. Use a soft frontal
    // direction for this subject's cel and face-SDF materials for this shot only.
    const auto* Character=Cast<ACharacter>(GetOwner());
    auto* PC=Character ? Cast<AReelGASPlayerController>(Character->GetController()) : nullptr;
    if (PC && PC->IsLocalController() && PC->GetPawn()==Character && PC->IsPortraitActive())
    {
        FVector Eye;
        FRotator View;
        PC->GetPlayerViewPoint(Eye,View);
        const FVector TowardCamera=(Eye-Head.GetLocation()).GetSafeNormal();
        LightDirection=(TowardCamera + Forward*.65 + FVector::UpVector*.35 - Right*.16).GetSafeNormal();
    }
    for(UMaterialInstanceDynamic* Instance:DynamicMaterials)
        if(Instance)
        {
            Instance->SetVectorParameterValue(TEXT("ZZZ_KeyLightDirection"),FLinearColor(LightDirection));
            Instance->SetVectorParameterValue(TEXT("ZZZ_HeadForward"),FLinearColor(Forward));
            Instance->SetVectorParameterValue(TEXT("ZZZ_HeadRight"),FLinearColor(Right));
        }
}
