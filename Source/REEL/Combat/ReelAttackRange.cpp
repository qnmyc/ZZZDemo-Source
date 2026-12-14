#include "Combat/ReelAttackRange.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "PartyCombat/ReelTrainingEnemy.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Character.h"
#include "Engine/World.h"
#include "Engine/OverlapResult.h"

bool FReelAttackRange::HasValidGeometry() const
{
    if (Offset.ContainsNaN() || !FMath::IsFinite(Yaw)) return false;
    if (bSingleTarget) return true;
    if (Shape==EReelAttackShape::Box)
        return !BoxExtent.ContainsNaN() && BoxExtent.GetMin()>0.f;
    return FMath::IsFinite(Radius) && (Radius>0.f || !RadiusKeys.IsEmpty()) && (Shape!=EReelAttackShape::Sector ||
        (FMath::IsFinite(Height) && Height>0.f && FMath::IsFinite(FanAngle) && FanAngle>0.f && FanAngle<=360.f));
}
bool FReelAttackRange::ContainsSectorVolume(const FVector& LocalCenter, float TargetRadius, float TargetHalfHeight) const
{
    if (FMath::Abs(LocalCenter.Z)>Height*.5f+TargetHalfHeight) return false;
    const float Distance=LocalCenter.Size2D();
    if(Distance+TargetRadius<InnerRadius)return false;
    if (Distance>Radius+TargetRadius) return false;
    if (FanAngle>=360.f || Distance<=TargetRadius) return true;
    const float Margin=FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(TargetRadius/Distance,0.f,1.f)));
    return FMath::Abs(FMath::RadiansToDegrees(FMath::Atan2(LocalCenter.Y,LocalCenter.X)))<=FanAngle*.5f+Margin;
}
FReelAttackRange FReelAttackRange::AtTime(float Time) const
{
    FReelAttackRange Result=*this;
    const auto Sample=[Time](const TArray<FVector2D>& Keys,float Fallback)
    {
        if(Keys.IsEmpty())return Fallback;
        if(Time<=Keys[0].X)return float(Keys[0].Y);
        for(int32 I=1;I<Keys.Num();++I)if(Time<=Keys[I].X)
            return FMath::Lerp(float(Keys[I-1].Y),float(Keys[I].Y),FMath::Clamp((Time-Keys[I-1].X)/FMath::Max(.0001,Keys[I].X-Keys[I-1].X),0.,1.));
        return float(Keys.Last().Y);
    };
    Result.Radius=FMath::Max(0.f,Sample(RadiusKeys,Radius));
    Result.InnerRadius=FMath::Max(0.f,Sample(InnerRadiusKeys,InnerRadius));return Result;
}

FTransform FReelAttackRangeQuery::FeetFrame(const AActor* Actor)
{
    if (!Actor) return FTransform::Identity;
    FVector Origin = Actor->GetActorLocation();
    if (const auto* Character = Cast<ACharacter>(Actor))
        Origin.Z -= Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    return FTransform(Actor->GetActorQuat(), Origin);
}
bool FReelAttackRangeQuery::IsEnemy(const AActor* Actor)
{
    if (!IsValid(Actor) || !Actor->IsA<AReelTrainingEnemy>()) return false;
    const auto* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(const_cast<AActor*>(Actor));
    return ASC && !ASC->HasMatchingGameplayTag(ReelTags::State_Dead);
}
void FReelAttackRangeQuery::Gather(UWorld* World, const FTransform& Frame, const TArray<FReelAttackRange>& Ranges,
    float SourceTime, AActor* Primary, TArray<AActor*>& Out, const TMap<FName,FTransform>* Anchors,const AActor* SourceActor)
{
    GatherTargets(World,Frame,Ranges,SourceTime,Primary,Out,IsEnemy,Anchors,SourceActor);
}
void FReelAttackRangeQuery::GatherTargets(UWorld* World,const FTransform& Frame,const TArray<FReelAttackRange>& Ranges,
    float SourceTime,AActor* Primary,TArray<AActor*>& Out,TFunctionRef<bool(const AActor*)> IsTarget,
    const TMap<FName,FTransform>* Anchors,const AActor* SourceActor)
{
    if (!World) return;
    FCollisionObjectQueryParams Objects(ECC_Pawn);
    for (const auto& Definition : Ranges)
    {
        const auto Range=Definition.AtTime(SourceTime);
        if (SourceTime < Range.FromTime || SourceTime >= Range.UntilTime) continue;
        if (Range.bSingleTarget)
        {
            if (IsTarget(Primary)) Out.AddUnique(Primary);
            continue;
        }
        if (!Range.HasValidGeometry()) continue;
        TArray<FOverlapResult> Hits;
        const FTransform* AnchorFrame=Range.Anchor.IsNone() ? &Frame : Anchors ? Anchors->Find(Range.Anchor) : nullptr;
        if(!AnchorFrame)continue;
        FTransform SocketFrame;
        if(!Range.Socket.IsNone())
        {
            const auto* Mesh=SourceActor ? SourceActor->FindComponentByClass<USkeletalMeshComponent>() : nullptr;
            if(!Mesh || !Mesh->DoesSocketExist(Range.Socket))continue;
            SocketFrame=Mesh->GetSocketTransform(Range.Socket);SocketFrame.SetScale3D(FVector::OneVector);AnchorFrame=&SocketFrame;
        }
        const FTransform ShapeFrame(AnchorFrame->GetRotation()*FRotator(0.f,Range.Yaw,0.f).Quaternion(),AnchorFrame->TransformPosition(Range.Offset));
        const FVector Extent=Range.Shape==EReelAttackShape::Box ? Range.BoxExtent : FVector(Range.Radius,Range.Radius,Range.Height*.5f);
        World->OverlapMultiByObjectType(Hits, ShapeFrame.GetLocation(), ShapeFrame.GetRotation(), Objects,
            Range.Shape==EReelAttackShape::Sphere ? FCollisionShape::MakeSphere(Range.Radius) : FCollisionShape::MakeBox(Extent));
        for (const auto& Hit : Hits)
            if (IsTarget(Hit.GetActor()) && (!Range.bExcludePrimary || Hit.GetActor() != Primary))
            {
                if (Range.Shape==EReelAttackShape::Sector)
                {
                    const auto* Character=Cast<ACharacter>(Hit.GetActor());
                    const auto* Capsule=Character ? Character->GetCapsuleComponent() : nullptr;
                    if (!Range.ContainsSectorVolume(ShapeFrame.InverseTransformPosition(Hit.GetActor()->GetActorLocation()),
                        Capsule ? Capsule->GetScaledCapsuleRadius() : 0.f,Capsule ? Capsule->GetScaledCapsuleHalfHeight() : 0.f)) continue;
                }
                Out.AddUnique(Hit.GetActor());
            }
    }
}
AActor* FReelAttackRangeQuery::FindPrimary(UWorld* World, const FTransform& Frame, float Radius)
{
    FReelAttackRange Range;
    Range.Radius = Radius;
    TArray<AActor*> Candidates;
    Gather(World, Frame, {Range}, 0.f, nullptr, Candidates);
    AActor* Best = nullptr;
    double Distance = TNumericLimits<double>::Max();
    for (AActor* Candidate : Candidates)
    {
        const double Current = FVector::DistSquared(Frame.GetLocation(), Candidate->GetActorLocation());
        if (Current < Distance) { Best = Candidate; Distance = Current; }
    }
    return Best;
}
