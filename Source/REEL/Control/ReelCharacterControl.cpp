#include "Control/ReelCharacterControl.h"
#include "PartyCombat/ReelPartyCharacter.h"
#include "PartyCombat/ReelPartyMemberState.h"
#include "PartyCombat/ReelPartyActionAbility.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/ReelGameplayTags.h"
#include "Character/ReelCharacterMovementComponent.h"
#include "Combat/ReelTargetingComponent.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "GameFramework/GameStateBase.h"

AReel3CWorldContext::AReel3CWorldContext() { bReplicates=true; bAlwaysRelevant=true; }
void AReel3CWorldContext::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps); DOREPLIFETIME(ThisClass, Scene);
}
bool FReelFacingLease::Acquire(UObject* InOwner, uint32 InGeneration, FName InSource)
{
    if (!IsValid(InOwner)) return false;
    // A different action must release its control before another action takes it.
    if (Owner.IsValid() && Owner.Get()!=InOwner) return false;
    if (Owner.Get()==InOwner && InGeneration<Generation) return false;
    Owner=InOwner; Generation=InGeneration; Source=InSource; return true;
}
bool FReelFacingLease::Release(const UObject* InOwner,uint32 InGeneration)
{
    if (Owner.Get()!=InOwner || Generation!=InGeneration) return false;
    Reset(); return true;
}
UReelCharacterControlComponent::UReelCharacterControlComponent() { SetIsReplicatedByDefault(true); }
bool UReelCharacterControlComponent::IsCity() const
{
    if (!Context.IsValid() && GetWorld())
        for (TActorIterator<AReel3CWorldContext> It(GetWorld());It;++It) { Context=*It; break; }
    return Context.IsValid() ? Context->Scene==EReelControlScene::City : (GetWorld() && GetWorld()->GetMapName().Contains(TEXT("MainWorld")));
}
bool UReelCharacterControlComponent::IsSprinting() const
{
    const auto* Pawn=Cast<AReelPartyCharacter>(GetOwner());
    return bSprinting && Pawn && !Pawn->IsAssistApproaching();
}
void UReelCharacterControlComponent::SetCityRunning(bool bRunning)
{
    const auto* Pawn=Cast<APawn>(GetOwner());
    if (!Pawn || (!Pawn->HasAuthority() && !Pawn->IsLocallyControlled()) || !IsCity()) return;
    bCityRunning=bRunning;
}
void UReelCharacterControlComponent::ResetSprint() { Sprint.Reset(); bSprinting=false; }
void UReelCharacterControlComponent::ArmFromDodge(bool bForward) { Sprint.ArmFromDodge(bForward); bSprinting=false; }
float UReelCharacterControlComponent::GetWalkSpeed() const { return Profile ? FMath::Max(1.f,Profile->WalkSpeed) : 180.f; }
float UReelCharacterControlComponent::GetRunSpeed(float Fallback) const { return Profile ? FMath::Max(1.f,Profile->RunSpeed) : Fallback; }
float UReelCharacterControlComponent::GetSprintMultiplier() const
{
    const auto* Pawn=CastChecked<AReelPartyCharacter>(GetOwner());
    return FMath::Max(1.f,Profile ? Profile->SprintMultiplier : Pawn->SprintSpeedMultiplier);
}
float UReelCharacterControlComponent::GetSprintAnimationRate() const
{
    const auto* Pawn=CastChecked<AReelPartyCharacter>(GetOwner());
    return FMath::Max(.01f,Profile ? Profile->SprintAnimationRate : Pawn->SprintAnimationRate);
}
bool UReelCharacterControlComponent::IsMovementBlocked() const
{
    const auto* ASC=UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwner());
    const auto* Pawn=Cast<AReelPartyCharacter>(GetOwner());
    const auto* Action=Pawn ? Pawn->GetAction() : nullptr;
    return ASC && ((Action && Action->HasLocomotionConstraint(TAG_Reel_MovementStopped)) || ASC->HasMatchingGameplayTag(ReelTags::State_Dead) || ASC->HasMatchingGameplayTag(ReelTags::State_Stunned));
}
bool UReelCharacterControlComponent::AllowsMovementFacing() const
{
    const auto* Pawn=Cast<AReelPartyCharacter>(GetOwner());
    return Pawn && !IsMovementBlocked() && !Pawn->GetAction() && !Pawn->IsCameraEntering() && !Facing.Owner.IsValid();
}
void UReelCharacterControlComponent::UpdateLocomotion(float DeltaSeconds,bool bRecoveryBlocksSprint)
{
    auto* Pawn=CastChecked<AReelPartyCharacter>(GetOwner());
    if (!Pawn->HasAuthority() && !Pawn->IsLocallyControlled()) return;
    if (IsCity()) ResetSprint();
    else if (DeltaSeconds>0.f) // A facing-only refresh must not consume a pending dodge sprint.
    {
        const auto* Move=Pawn->GetCharacterMovement(); const auto* Member=Pawn->GetMember();
        const bool bRunning=Member && Member->IsControlled() && Member->IsAlive() && !IsMovementBlocked() &&
            !Move->IsFalling() && Sprint.HasRunningIntent(!Move->GetCurrentAcceleration().IsNearlyZero(),Move->Velocity.SizeSquared2D()) &&
            !Pawn->GetAction() && !Pawn->IsCameraEntering();
        Sprint.Advance(DeltaSeconds,bRunning,bRecoveryBlocksSprint,Profile ? Profile->SprintDelay : Pawn->SprintRunSeconds);
        bSprinting=Sprint.bSprinting;
    }
    Pawn->bUseControllerRotationYaw=false;
    Pawn->GetCharacterMovement()->bOrientRotationToMovement=AllowsMovementFacing();
}
void UReelCharacterControlComponent::BeginFacing(UObject* Owner,uint32 Generation,FName Source)
{
    const auto* Pawn=Cast<AReelPartyCharacter>(GetOwner());
    if (!Pawn || (!Pawn->HasAuthority() && !Pawn->IsLocallyControlled()) || Pawn->GetAction()!=Owner) return;
    Facing.Acquire(Owner,Generation,Source);
    Pawn->GetCharacterMovement()->bOrientRotationToMovement=false;
}
bool UReelCharacterControlComponent::ApplyFacing(UObject* Owner,uint32 Generation,float Yaw,float Speed,float DeltaSeconds)
{
    auto* Pawn=Cast<AReelPartyCharacter>(GetOwner());
    if (!Pawn || Pawn->GetAction()!=Owner || Facing.Owner.Get()!=Owner || Facing.Generation!=Generation || IsMovementBlocked() ||
        (!Pawn->HasAuthority() && !Pawn->IsLocallyControlled()) || !FMath::IsFinite(Yaw)) return false;
    const float Next=DeltaSeconds<=0.f ? Yaw : FMath::FixedTurn(Pawn->GetActorRotation().Yaw,Yaw,FMath::Max(0.f,Speed)*DeltaSeconds);
    Pawn->SetActorRotation(FRotator(0.f,Next,0.f)); return true;
}
void UReelCharacterControlComponent::ReleaseFacing(const UObject* Owner,uint32 Generation)
{
    Facing.Release(Owner,Generation);
    if (auto* Pawn=Cast<AReelPartyCharacter>(GetOwner());Pawn && (Pawn->HasAuthority() || Pawn->IsLocallyControlled()))
        Pawn->GetCharacterMovement()->bOrientRotationToMovement=AllowsMovementFacing();
}
void UReelCharacterControlComponent::ResetControl() { ResetSprint(); Facing.Reset(); MovementAxis=FVector2D::ZeroVector; GroundState.Reset(); GroundPresentation=FReelGroundPresentation(); }
float UReelCharacterControlComponent::ResolveMovementYaw(FVector2D Input,float ViewYaw)
{
    const FVector2D Axis=Input.GetSafeNormal();
    const auto* Data=GetGroundData();
    const auto* Pose=Data ? GroundState.GetPose(*Data) : nullptr;
    if (MovementAxis.IsNearlyZero() || ((!Pose || !Pose->bKeepJoystickRotation) && !Axis.Equals(MovementAxis,.05f))) MovementYaw=ViewYaw;
    MovementAxis=Axis;
    return MovementYaw;
}
void UReelCharacterControlComponent::NotifyManualYaw(float Degrees)
{
    if (!MovementAxis.IsNearlyZero()) MovementYaw=FRotator::NormalizeAxis(MovementYaw+Degrees);
}
void UReelCharacterControlComponent::AdvanceGroundMovement(float DeltaSeconds)
{
    const auto* Data=GetGroundData();
    const auto* Pawn=Cast<AReelPartyCharacter>(GetOwner());
    if (!Data || !Pawn || (!Pawn->HasAuthority() && !Pawn->IsLocallyControlled())) return;
    const auto* Move=Pawn->GetCharacterMovement();
    const auto* Member=Pawn->GetMember();
    const FVector Acceleration=Move->GetCurrentAcceleration();
    FReelGroundIntent Intent;
    Intent.bCity=IsCity();
    Intent.bMoving=Acceleration.SizeSquared2D()>1.f;
    Intent.StickForce=FMath::Clamp(Acceleration.Size2D()/FMath::Max(1.f,Move->MaxAcceleration),0.f,1.f);
    const auto* ReelMove=CastChecked<UReelCharacterMovementComponent>(Move);
    const bool bWalk=ReelMove->IsWalkingMove();
    Intent.bWalking=Intent.bCity && (bWalk || Intent.StickForce<.9f);
    Intent.bSprinting=ReelMove->IsSprintMove();
    Intent.Speed=Move->Velocity.Size2D();
    Intent.FacingYaw=Pawn->GetActorRotation().Yaw;
    Intent.DesiredYaw=Intent.bMoving ? Acceleration.Rotation().Yaw : Intent.FacingYaw;
    Intent.bAllowed=Member && Member->IsControlled() && Member->IsAlive() && Move->IsMovingOnGround() &&
        AllowsMovementFacing() && !Pawn->IsAssistApproaching();
    const uint32 Previous=GroundState.Generation;
    GroundState.Advance(*Data,Intent,DeltaSeconds);
    if (Pawn->HasAuthority() && (GroundPresentation.Pose!=GroundState.Pose || Previous!=GroundState.Generation))
    {
        GroundPresentation.Pose=GroundState.Pose;
        GroundPresentation.Generation=GroundState.Generation;
        GroundPresentation.StartOffset=GroundState.StartOffset;
        GroundPresentation.Blend=GroundState.Blend;
        GroundPresentation.ServerStartedAt=GetWorld()->GetGameState() ? GetWorld()->GetGameState()->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    }
}
bool UReelCharacterControlComponent::GetGroundRotation(float DeltaSeconds,float DesiredYaw,float& OutYawStep,float& OutFacingYaw) const
{
    const auto* Data=GetGroundData();
    const auto* Pawn=Cast<AReelPartyCharacter>(GetOwner());
    if (!Data || !Pawn || !AllowsMovementFacing()) return false;
    const auto* Pose=GroundState.GetPose(*Data);
    OutFacingYaw=Pose && Pose->bKeepJoystickRotation ? GroundState.TurnYaw : DesiredYaw;
    // Original curves supply gains, not degrees/second. Exponential steering is
    // an explicit frame-rate-independent UE adapter; native integration is unavailable.
    OutYawStep=FMath::Abs(FMath::FindDeltaAngleDegrees(Pawn->GetActorRotation().Yaw,OutFacingYaw))*
        (1.f-FMath::Exp(-GroundState.RotationGain(*Data)*FMath::Max(0.f,DeltaSeconds)));
    return true;
}
void UReelCharacterControlComponent::GetGroundPresentation(int32& OutPose,float& OutOffset,float& OutBlend,float& OutRate) const
{
    const auto* Pawn=Cast<AReelPartyCharacter>(GetOwner());
    const auto* Data=GetGroundData();
    const bool bSimulated=Pawn && !Pawn->HasAuthority() && !Pawn->IsLocallyControlled();
    const int32 Index=bSimulated ? GroundPresentation.Pose : GroundState.Pose;
    const uint32 Generation=bSimulated ? GroundPresentation.Generation : GroundState.Generation;
    OutPose=FMath::Max(0,Index)*2+(Generation&1u);
    OutOffset=bSimulated ? GroundPresentation.StartOffset : GroundState.StartOffset;
    OutBlend=bSimulated ? GroundPresentation.Blend : GroundState.Blend;
    OutRate=GroundState.Rate;
    if (bSimulated && Data && Data->Poses.IsValidIndex(Index))
    {
        const auto& Pose=Data->Poses[Index];
        OutRate=Pose.SourceRate;
        if (Pose.bLoop && Pose.AuthoredSpeed>1.f)
            OutRate*=FMath::Clamp(Pawn->GetVelocity().Size2D()/Pose.AuthoredSpeed,.55f,1.75f);
        const double Now=GetWorld()->GetGameState() ? GetWorld()->GetGameState()->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
        OutOffset+=FMath::Max(0.,Now-GroundPresentation.ServerStartedAt)*OutRate;
        if (Pose.bLoop) OutOffset=FMath::Fmod(OutOffset,FMath::Max(.001f,Pose.Duration));
        else OutOffset=FMath::Min(OutOffset,FMath::Max(0.f,Pose.Duration-.001f));
    }
}
void UReelCharacterControlComponent::EndPlay(const EEndPlayReason::Type Reason) { ResetControl(); InputBuffer.Reset(); Super::EndPlay(Reason); }
FReelLocomotionSnapshot UReelCharacterControlComponent::SampleLocomotion() const
{
    FReelLocomotionSnapshot S; const auto* Pawn=Cast<AReelPartyCharacter>(GetOwner()); if (!Pawn) return S;
    const auto* Move=Pawn->GetCharacterMovement(); const auto* Member=Pawn->GetMember();
    S.LocalVelocity=Pawn->GetActorRotation().UnrotateVector(Move->Velocity);
    S.LocalAcceleration=Pawn->GetActorRotation().UnrotateVector(Move->GetCurrentAcceleration());
    S.GroundSpeed=Move->Velocity.Size2D(); S.bCity=IsCity(); S.bSprinting=IsSprinting();
    S.bWalking=S.bCity && !bCityRunning && !Pawn->IsCameraEntering();
    const bool bInput=S.LocalAcceleration.SizeSquared2D()>1.f;
    S.bWantsMove=bInput || Pawn->IsAssistApproaching() || Pawn->IsCameraEntering();
    S.bCanBrake=Member && Member->IsControlled() && Member->IsAlive() && Move->IsMovingOnGround() && !IsMovementBlocked() &&
        !Pawn->GetAction() && !Pawn->IsAssistApproaching() && !Pawn->IsCameraEntering() && !bInput;
    S.StopReason=IsMovementBlocked() ? TEXT("能力状态限制") : Pawn->GetAction() ? TEXT("技能") :
        Pawn->IsCameraEntering() ? TEXT("换人入场") : S.bWantsMove ? NAME_None : FName(TEXT("松开输入"));
    return S;
}
FString UReelCharacterControlComponent::Describe() const
{
    const auto S=SampleLocomotion(); const auto* Pawn=Cast<AReelPartyCharacter>(GetOwner()); if (!Pawn) return TEXT("未选中队伍人物");
    const auto* Action=Pawn->GetAction(); const auto* Target=Pawn->FindComponentByClass<UReelTargetingComponent>();
    FString Result=FString::Printf(TEXT("人物：%s｜网络角色 %d｜本地控制 %d\n场景：%s（%s）\n参数：%s\n速度：%.1f｜移动意图 %d｜行走 %d｜冲刺 %d\n移动控制：%s｜停止原因：%s\n朝向控制：%s｜阶段编号 %u\n动作：%s｜阶段 %d\n攻击目标：%s\n手动锁定：%s｜镜头跟随抑制 %d\n"),
        *Pawn->GetName(),int32(Pawn->GetLocalRole()),Pawn->IsLocallyControlled(),S.bCity ? TEXT("城市") : TEXT("战斗"),
        Context.IsValid() ? *Context->GetName() : TEXT("缺少场景配置，使用战斗回退"),*GetPathNameSafe(Profile),S.GroundSpeed,S.bWantsMove,S.bWalking,S.bSprinting,
        IsMovementBlocked() ? TEXT("能力状态禁止移动") : Action ? TEXT("技能位移／角色移动组件") : TEXT("普通移动／角色移动组件"),*S.StopReason.ToString(),
        Facing.Owner.IsValid() ? *Facing.Source.ToString() : AllowsMovementFacing() ? TEXT("移动方向") : TEXT("保持方向"),Facing.Generation,
        *GetNameSafe(Action ? Action->ActionData.Get() : nullptr),Action ? Action->PhaseIndex : -1,
        *GetNameSafe(Target ? Target->GetCombatTarget() : nullptr),*GetNameSafe(Target ? Target->GetTarget() : nullptr),Target && Target->IsCameraMuted());
    if(const auto* PC=Cast<APlayerController>(Pawn->GetController()))
        Result+=FString::Printf(TEXT("输入：禁止移动 %d｜禁止观察 %d｜显示鼠标 %d｜缓存 %s｜按住操作 %d\n"),PC->IsMoveInputIgnored(),PC->IsLookInputIgnored(),PC->bShowMouseCursor,*InputBuffer.Pending.ToString(),InputBuffer.HeldRoutes.Num());
    if (const auto* ASC=Pawn->GetAbilitySystemComponent())
    {
        FGameplayTagContainer Tags;ASC->GetOwnedGameplayTags(Tags);
        Result+=FString::Printf(TEXT("入场状态 %d｜动作有效 %d｜移动模式 %d｜局部时间倍率 %.3f\n能力标签：%s\n"),Pawn->IsCameraEntering(),Action && Action->IsActive(),int32(Pawn->GetCharacterMovement()->MovementMode),Pawn->CustomTimeDilation,*Tags.ToString());
    }
    return Result;
}
void UReelCharacterControlComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(ThisClass,bSprinting,COND_SimulatedOnly);
    DOREPLIFETIME_CONDITION(ThisClass,bCityRunning,COND_SimulatedOnly);
    DOREPLIFETIME_CONDITION(ThisClass,GroundPresentation,COND_SimulatedOnly);
}


