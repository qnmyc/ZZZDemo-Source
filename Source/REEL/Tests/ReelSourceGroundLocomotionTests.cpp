#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Control/ReelGroundLocomotion.h"
#include "Curves/CurveFloat.h"
#include "PartyCombat/ReelActionRecovery.h"
#include "Game/ReelGameEngine.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelSourceGroundTest,"REEL.Party.SourceGroundLocomotion",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReelSourceGroundTest::RunTest(const FString& Parameters)
{
    auto* Data=NewObject<UReelGroundLocomotionData>();
    auto Add=[&](FName Name,bool Loop=false,bool Stop=false)->FReelGroundPose&
    { auto& P=Data->Poses.AddDefaulted_GetRef();P.State=Name;P.Duration=1.f;P.bLoop=Loop;P.bStopping=Stop;return P; };
    Add(TEXT("Combat.Idle"),true);Add(TEXT("Combat.Walk_Start"));
    Add(TEXT("Combat.Walk_Loop"),true);Add(TEXT("Combat.Run_Start"));Add(TEXT("Combat.Run_Loop"),true);
    Add(TEXT("Combat.Run_End"),false,true);Add(TEXT("Combat.TurnBack"));
    Add(TEXT("City.Idle"),true);Add(TEXT("City.Walk_Start_F"));Add(TEXT("City.Walk_Loop"),true);
    Add(TEXT("City.Run_Loop"),true);Add(TEXT("City.RunToWalk"));
    auto& Walk=Data->Poses[Data->Find(TEXT("Combat.Walk_Loop"))];Walk.Duration=32.f/60.f;
    FReelGroundTransition Run;Run.Destination=TEXT("Combat.Run_Loop");Run.ExitSeconds=32.f/60.f;
    FReelGroundCondition Sprint;Sprint.Parameter=TEXT("Bool_WalkToRun");Run.Conditions.Add(Sprint);Walk.Transitions.Add(Run);
    auto& Loop=Data->Poses[Data->Find(TEXT("Combat.Run_Loop"))];
    FReelGroundTransition Turn;Turn.Destination=TEXT("Combat.TurnBack");Turn.BlendSeconds=.03f;
    FReelGroundCondition Reverse;Reverse.Parameter=TEXT("Trigger_TurnBack");Turn.Conditions.Add(Reverse);Loop.Transitions.Add(Turn);
    auto& TurnPose=Data->Poses[Data->Find(TEXT("Combat.TurnBack"))];TurnPose.RotationForbiddenUntil=18.f/60.f;
    TurnPose.bKeepJoystickRotation=true;TurnPose.RotationGain=NewObject<UCurveFloat>(Data);
    TurnPose.RotationGain->FloatCurve.AddKey(0.f,6.f);TurnPose.RotationGain->FloatCurve.AddKey(2.f,6.f);
    FReelGroundIntent Intent;Intent.bMoving=true;Intent.Speed=500.f;
    FReelGroundState State;State.Advance(*Data,Intent,.016f);
    TestEqual(TEXT("Movement starts through the movement-only selector bridge"),State.Pose,Data->Find(TEXT("Combat.Walk_Start")));
    State.Pose=Data->Find(TEXT("Combat.Walk_Loop"));State.Time=31.f/60.f;
    Intent.bSprinting=true;State.Advance(*Data,Intent,1.1f/60.f);
    TestEqual(TEXT("Sprint gait follows movement eligibility without waiting for a loop end"),State.Pose,Data->Find(TEXT("Combat.Run_Loop")));
    Intent.DesiredYaw=180.f;State.Advance(*Data,Intent,.016f);
    TestEqual(TEXT("A sprint reversal enters the recovered turn pose"),State.Pose,Data->Find(TEXT("Combat.TurnBack")));
    TestEqual(TEXT("Anbi's first eighteen source frames forbid ordinary yaw steering"),State.RotationGain(*Data),0.f);
    State.Advance(*Data,Intent,19.f/60.f);
    TestEqual(TEXT("Steering resumes independently of montage callbacks"),State.RotationGain(*Data),6.f);
    Intent.bAllowed=false;State.Advance(*Data,Intent,.016f);
    TestEqual(TEXT("Combat action immediately releases locomotion presentation"),State.Pose,Data->Find(TEXT("Combat.Idle")));
    Intent.bAllowed=true;Intent.bSprinting=false;State.Advance(*Data,Intent,.016f);
    TestEqual(TEXT("Held movement resumes after action interruption without another press"),State.Pose,Data->Find(TEXT("Combat.Walk_Start")));
    State.Pose=Data->Find(TEXT("Combat.Run_End"));Intent.bMoving=false;State.Time=1.f;
    State.Advance(*Data,Intent,.016f);
    TestEqual(TEXT("An unavailable terminal selector cannot strand a stop pose"),State.Pose,Data->Find(TEXT("Combat.Idle")));
    State.Pose=Data->Find(TEXT("Combat.Run_End"));Intent.bMoving=true;State.Time=.05f;
    State.Advance(*Data,Intent,.016f);
    TestEqual(TEXT("A stop pose never locks renewed movement input"),State.Pose,Data->Find(TEXT("Combat.Walk_Start")));
    FReelGroundState City;
    FReelGroundIntent CityInput;CityInput.bCity=true;CityInput.bMoving=true;CityInput.bWalking=true;
    City.Advance(*Data,CityInput,.016f);
    TestEqual(TEXT("City walking starts in its own source pose"),City.Pose,Data->Find(TEXT("City.Walk_Start_F")));
    CityInput.bWalking=false;City.Advance(*Data,CityInput,.016f);
    TestEqual(TEXT("Shift during the first walk-start frames changes gait immediately"),City.Pose,Data->Find(TEXT("City.Run_Loop")));
    City.Pose=Data->Find(TEXT("City.RunToWalk"));City.Time=.01f;City.Advance(*Data,CityInput,.016f);
    TestEqual(TEXT("Shift can interrupt a previous run-to-walk transition"),City.Pose,Data->Find(TEXT("City.Run_Loop")));
    State.Pose=Data->Find(TEXT("Combat.Walk_Start"));State.Time=.01f;Intent.bSprinting=true;
    State.Advance(*Data,Intent,.016f);
    TestEqual(TEXT("Dodge sprint does not replay a stationary running start"),State.Pose,Data->Find(TEXT("Combat.Run_Loop")));
    TestTrue(TEXT("Released root-motion tail yields to input even while its override holds velocity at zero"),FReelActionRecovery::CanReleaseToMovement(true,false,true,false));
    TestFalse(TEXT("A live stun still protects its hit pose"),FReelActionRecovery::CanReleaseToMovement(true,true,true,false));
    TestFalse(TEXT("Authored dodge exit still owns its pre-exit interval"),FReelActionRecovery::CanReleaseToMovement(true,false,true,true));
    TestEqual(TEXT("Focused client receives its bounded render budget"),UReelGameEngine::ResolveFrameBudget(0,60,60,10,true,false),60.f);
    TestEqual(TEXT("Visible background client is not slowed by focus loss"),UReelGameEngine::ResolveFrameBudget(0,60,60,10,false,false),60.f);
    TestEqual(TEXT("Minimized client releases rendering capacity"),UReelGameEngine::ResolveFrameBudget(0,60,60,10,false,true),10.f);
    TestEqual(TEXT("Lower user frame limits remain respected"),UReelGameEngine::ResolveFrameBudget(30,60,60,10,true,false),30.f);
    return true;
}
#endif
