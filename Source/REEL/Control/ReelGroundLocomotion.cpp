#include "Control/ReelGroundLocomotion.h"
#include "Curves/CurveFloat.h"

int32 UReelGroundLocomotionData::Find(FName State) const
{
    return Poses.IndexOfByPredicate([&](const FReelGroundPose& Row) { return Row.State == State; });
}
const FReelGroundPose* FReelGroundState::GetPose(const UReelGroundLocomotionData& Data) const
{
    return Data.Poses.IsValidIndex(Pose) ? &Data.Poses[Pose] : nullptr;
}
void FReelGroundState::Enter(const UReelGroundLocomotionData& Data, FName Name, float Offset, float BlendSeconds, float DesiredYaw)
{
    const int32 Next = Data.Find(Name);
    if (Next == INDEX_NONE) return;
    Pose = Next; ++Generation;
    Time = StartOffset = FMath::Clamp(Offset, 0.f, FMath::Max(0.f, Data.Poses[Pose].Duration - UE_KINDA_SMALL_NUMBER));
    Blend = FMath::Max(0.f, BlendSeconds);
    TurnYaw = DesiredYaw;
    Rate = Data.Poses[Pose].SourceRate;
}
namespace
{
bool Compare(float Value, int32 Mode, float Threshold)
{
    switch (Mode)
    {
    case 1: return Value != 0.f;
    case 2: return Value == 0.f;
    case 3: return Value > Threshold;
    case 4: return Value < Threshold;
    case 6: return FMath::IsNearlyEqual(Value, Threshold);
    case 7: return !FMath::IsNearlyEqual(Value, Threshold);
    case 8: return Value <= Threshold;
    case 9: return Value >= Threshold;
    default: return false;
    }
}
bool Matches(const FReelGroundTransition& Edge, const FReelGroundPose& Row,
    const FReelGroundIntent& Input, float Time, bool bTurn)
{
    if (Edge.ExitSeconds >= 0.f && Time + UE_KINDA_SMALL_NUMBER < Edge.ExitSeconds) return false;
    for (const auto& C : Edge.Conditions)
    {
        float Value = 0.f;
        if (C.Parameter == TEXT("Bool_IsMoving")) Value = Input.bMoving;
        else if (C.Parameter == TEXT("Bool_WalkToRun")) Value = Input.bSprinting;
        else if (C.Parameter == TEXT("Bool_IsWalking")) Value = Input.bWalking;
        else if (C.Parameter == TEXT("Float_JoyStickForce")) Value = Input.StickForce;
        else if (C.Parameter == TEXT("Trigger_TurnBack")) Value = bTurn;
        else if (C.Parameter == TEXT("FrameCount")) Value = Time * 60.f;
        else if (C.Parameter == TEXT("NormalizedTime")) Value = Time / FMath::Max(.001f, Row.Duration);
        else return false; // Never silently satisfy a condition whose native producer is unavailable.
        if (!Compare(Value, C.Mode, C.Threshold)) return false;
    }
    return true;
}
}
void FReelGroundState::Advance(const UReelGroundLocomotionData& Data, const FReelGroundIntent& Input, float DeltaSeconds)
{
    const FName Idle = Input.bCity ? TEXT("City.Idle") : TEXT("Combat.Idle");
    if (!GetPose(Data) || bCity != Input.bCity)
    {
        bCity = Input.bCity;
        Enter(Data, Idle, 0.f, .1f, Input.DesiredYaw);
    }
    if (!Input.bAllowed)
    {
        if (!bInterrupted) Enter(Data, Idle, 0.f, .1f, Input.DesiredYaw);
        bInterrupted = true;
        return;
    }
    bInterrupted = false;
    const FReelGroundPose* Row = GetPose(Data);
    if (!Row) return;
    Rate = FMath::Max(.01f, Row->SourceRate);
    if (Row->bLoop && Row->AuthoredSpeed > 1.f)
        Rate *= FMath::Clamp(Input.Speed / Row->AuthoredSpeed, .55f, 1.75f);
    Time += FMath::Max(0.f, DeltaSeconds) * Rate;

    // Gait input/speed has already changed in CharacterMovement. Do not wait
    // for a standing start or a loop-end gate before displaying that new gait.
    FName ImmediateGait;
    const FString Name=Row->State.ToString();
    if (Input.bMoving && Input.bCity && !Input.bWalking &&
        (Name.StartsWith(TEXT("City.Walk_")) || Row->State==TEXT("City.RunToWalk")))
        ImmediateGait=TEXT("City.Run_Loop");
    else if (Input.bMoving && !Input.bCity && Input.bSprinting &&
        (Name.StartsWith(TEXT("Combat.Walk_")) || Row->State==Idle))
        ImmediateGait=TEXT("Combat.Run_Loop");
    if (!ImmediateGait.IsNone())
    {
        const int32 Next=Data.Find(ImmediateGait);
        if (Data.Poses.IsValidIndex(Next))
        {
            const float Phase=Row->bLoop ? FMath::Fmod(Time/FMath::Max(.001f,Row->Duration),1.f) : 0.f;
            const auto* SourceEdge=Row->Transitions.FindByPredicate([ImmediateGait](const auto& Edge){return Edge.Destination==ImmediateGait;});
            Enter(Data,ImmediateGait,Phase*Data.Poses[Next].Duration,SourceEdge ? SourceEdge->BlendSeconds : .1f,Input.DesiredYaw);
            return;
        }
    }

    const float ReferenceYaw = Row->State.ToString().Contains(TEXT("TurnBack")) ? TurnYaw : Input.FacingYaw;
    const bool bTurn = Input.bMoving && Input.Speed >= Data.MinimumTurnSpeed &&
        FMath::Abs(FMath::FindDeltaAngleDegrees(ReferenceYaw, Input.DesiredYaw)) >= Data.TurnBackAngle;
    for (const auto& Edge : Row->Transitions)
    {
        if (Matches(Edge, *Row, Input, Time, bTurn))
        {
            Enter(Data, Edge.Destination, Edge.StartOffsetSeconds, Edge.BlendSeconds, Input.DesiredYaw);
            return;
        }
    }
    if (Row->bLoop) Time = FMath::Fmod(Time, FMath::Max(.001f, Row->Duration));
    // The source's AnyState/selectors are shared with combat/UI/native input.
    // This bounded UE bridge chooses only movement states, never combat actions.
    const bool bIdle = Row->State == Idle;
    if (Input.bMoving && (bIdle || Row->bStopping))
    {
        const FName Start = Input.bCity ? (Input.bWalking ? TEXT("City.Walk_Start_F") : TEXT("City.Run_Start_F")) :
            (Input.bSprinting ? TEXT("Combat.Run_Start") : TEXT("Combat.Walk_Start"));
        Enter(Data, Start, 0.f, .1f, Input.DesiredYaw);
    }
    else if (!Input.bMoving && !Row->bLoop && Time >= Row->Duration)
        Enter(Data, Idle, 0.f, .1f, Input.DesiredYaw);
    else if (Input.bCity && Input.bMoving && !Input.bWalking && Row->State == TEXT("City.Walk_Loop"))
        Enter(Data, TEXT("City.Run_Start_F"), 0.f, .1f, Input.DesiredYaw);
    else if (!Input.bCity && Input.bMoving && !Input.bSprinting && Row->State == TEXT("Combat.Run_Loop"))
        Enter(Data, TEXT("Combat.Walk_Loop"), 0.f, .1f, Input.DesiredYaw);
    // Missing terminal/selectors cannot strand a non-looping movement pose.
    else if (Input.bMoving && !Row->bLoop && Time >= Row->Duration)
        Enter(Data, Input.bCity ? (Input.bWalking ? TEXT("City.Walk_Loop") : TEXT("City.Run_Loop")) :
            (Input.bSprinting ? TEXT("Combat.Run_Loop") : TEXT("Combat.Walk_Loop")), 0.f, .1f, Input.DesiredYaw);
}
float FReelGroundState::RotationGain(const UReelGroundLocomotionData& Data) const
{
    const auto* Row = GetPose(Data);
    if (!Row) return Data.DefaultRotationGain;
    if (Time < Row->RotationForbiddenUntil) return 0.f;
    return FMath::Max(0.f, Row->RotationGain ? Row->RotationGain->GetFloatValue(Time) : Data.DefaultRotationGain);
}
