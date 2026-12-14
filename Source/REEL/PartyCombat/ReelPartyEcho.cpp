#include "PartyCombat/ReelPartyEcho.h"
#include "PartyCombat/ReelPartyClock.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Net/UnrealNetwork.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyCombatData.h"
#include "PartyCombat/ReelPartyHitResolver.h"
#include "PartyCombat/ReelTrainingEnemy.h"
#include "PartyCombat/ReelCombatEffectContext.h"
#include "EngineUtils.h"
#include "GameplayEffect.h"
#include "Animation/ReelSourcePresentation.h"
AReelPartyEcho::AReelPartyEcho()
{
    bReplicates = true;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    SetReplicateMovement(true);
    MeshComponent = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("EchoMesh"));
    RootComponent = MeshComponent;
    MeshComponent->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    MeshComponent->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
}
void AReelPartyEcho::Initialize(USkeletalMeshComponent* Source, UAnimSequence* Animation, UReelSourceCueTimeline* Cues)
{
    if (!HasAuthority() || !Source || !Animation) return;
    Presentation.Mesh = Source->GetSkeletalMeshAsset();
    Presentation.Animation = Animation;
    Presentation.StartedAt = ReelPartyServerTime(GetWorld());
    Presentation.Cues = Cues;
    Presentation.BodyFrame = Source->GetOwner()->GetActorTransform();
    SetActorTransform(Source->GetComponentTransform());
    OnRep_Presentation();
    SetLifeSpan(Animation->GetPlayLength() + .3f);
    ForceNetUpdate();
}
void AReelPartyEcho::InitializeDamage(AReelPartyMemberState* Source, const FGameplayEffectSpecHandle& Spec,
    const UReelCombatActionData* Data, int32 Phase, uint32 Instance)
{
    if (!HasAuthority() || !Source || !Spec.IsValid() || !Data || !Data->Steps.IsValidIndex(Phase)) return;
    SourceMember = Source;
    DamageSpec = Spec;
    ActionData = Data;
    DamagePhase = Phase;
    ActionInstance = Instance;
    DamageFacing = GetOwner() ? GetOwner()->GetActorQuat() : GetActorQuat();
    NextHit = 0;
    const auto& Times = Data->Steps[Phase].EchoHitTimes;
    SetActorTickEnabled(!Times.IsEmpty() || Presentation.Cues != nullptr);
    if (!Times.IsEmpty()) SetLifeSpan(FMath::Max(GetLifeSpan(), Times.Last() + .3f));
}
void AReelPartyEcho::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    PresentationAge += DeltaSeconds;
    const float Age = PresentationAge;
    if (GetNetMode() != NM_DedicatedServer && Presentation.Cues)
    {
        const auto& Cues = Presentation.Cues->Cues;
        while (Cues.IsValidIndex(NextCue) && Age >= Cues[NextCue].Time)
            AReelSourceEffect::PlayCue(MeshComponent, Presentation.BodyFrame, Cues[NextCue++]);
    }
    const bool bCuesPending = Presentation.Cues && NextCue < Presentation.Cues->Cues.Num() && GetNetMode() != NM_DedicatedServer;
    if (!HasAuthority() || !SourceMember.IsValid() || !ActionData || !DamageSpec.IsValid())
    {
        SetActorTickEnabled(bCuesPending);
        return;
    }
    const auto& Step = ActionData->Steps[DamagePhase];
    while (NextHit < Step.EchoHitTimes.Num() && Age >= Step.EchoHitTimes[NextHit])
    {
        const int32 HitIndex = NextHit++;
        const FVector Center = GetActorLocation() + DamageFacing.RotateVector(Step.EchoDamageOffset);
        FGameplayEffectSpecHandle HitSpec(new FGameplayEffectSpec(*DamageSpec.Data.Get()));
        auto Context = HitSpec.Data->GetContext().Duplicate();
        if (Context.Get() && Context.Get()->GetScriptStruct()->IsChildOf(FReelCombatEffectContext::StaticStruct()))
            static_cast<FReelCombatEffectContext*>(Context.Get())->HitId = DamagePhase * 1000 + HitIndex;
        HitSpec.Data->SetContext(Context);
        // The detached executor retains its member/spec, not the current Pawn's active ability.
        // Each scheduled pulse visits each enemy once; the casting montage never duplicates it.
        FReelAttackRange Range;
        Range.Radius = Step.EchoDamageRadius;
        TArray<AActor*> Targets;
        FReelAttackRangeQuery::Gather(GetWorld(), FTransform(DamageFacing, Center), {Range}, 0.f, nullptr, Targets);
        for (AActor* Target : Targets)
            FReelPartyHitResolver::Apply(SourceMember.Get(), ActionData, DamagePhase, ActionInstance, Target, HitSpec, nullptr);
    }
    if (NextHit == Step.EchoHitTimes.Num()) SetActorTickEnabled(bCuesPending);
}
void AReelPartyEcho::OnRep_Presentation()
{
    if (!Presentation.Mesh || !Presentation.Animation) return;
    MeshComponent->SetSkeletalMeshAsset(Presentation.Mesh);
    MeshComponent->PlayAnimation(Presentation.Animation, false);
    MeshComponent->SetPosition(FMath::Clamp(ReelPartyServerTime(GetWorld()) - Presentation.StartedAt, 0.f, Presentation.Animation->GetPlayLength()), false);
    NextCue = 0;
    PresentationAge = FMath::Max(0.f, ReelPartyServerTime(GetWorld())-Presentation.StartedAt);
    const float Age = ReelPartyServerTime(GetWorld()) - Presentation.StartedAt;
    // Late relevance must not replay all the clone's past bursts at once.
    if (Presentation.Cues)
        while (Presentation.Cues->Cues.IsValidIndex(NextCue) && Presentation.Cues->Cues[NextCue].Time < Age - .1f) ++NextCue;
    SetActorTickEnabled(Presentation.Cues != nullptr);
}
void AReelPartyEcho::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(ThisClass, Presentation);
}
