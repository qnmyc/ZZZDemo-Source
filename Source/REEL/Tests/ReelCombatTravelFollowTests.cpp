#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Camera/ReelCombatFollow.h"
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelCombatTravelFollowTest,"REEL.Camera.CombatTravelFollow",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelCombatTravelFollowTest::RunTest(const FString& Parameters)
{
    const FVector Damping(.65,.45,.85), Offset(0,0,90);
    for (int32 Rate : {30,60,120})
    {
        FReelCombatFollow Rig;
        const auto& S = *GetDefault<UReelCombatCameraSettings>();
        const float Dt = 1.f / Rate;
        float Yaw = 0.f;
        for (int32 I=0; I<Rate/8; ++I)
            Yaw=Rig.UpdateOrbit(Yaw,180.f,{},0.f,true,false,Dt,S);
        TestTrue(TEXT("Free reversal starts without a dead interval"),FMath::Abs(Yaw)>35.f);
        TestTrue(TEXT("No reversal snap"),FMath::Abs(Yaw)<=S.ReversalRate*Dt*(Rate/8)+.01f);
        for (int32 I=0; I<Rate*3; ++I)
            Yaw=Rig.UpdateOrbit(Yaw,180.f,{},0.f,true,false,Dt,S);
        TestTrue(TEXT("Sustained retreat brings camera behind player"),FMath::Abs(Yaw)>140.f);
        Rig.Reset();
        Yaw=0.f;
        for (int32 I=0; I<Rate*2; ++I)
            Yaw=Rig.UpdateOrbit(Yaw,0.f,165.f,180.f,false,false,Dt,S);
        TestTrue(TEXT("Lock acquires a rear target"),Yaw>160.f);
        TestEqual(TEXT("Authored shot holds"),Rig.UpdateOrbit(Yaw,0.f,-80.f,20.f,true,true,Dt,S),Yaw);
        const float Safe = Rig.TargetAllowance(220.f,405.f,.8f,.2f);
        for (int32 I=0; I<Rate*2; ++I)
            Yaw=Rig.UpdateOrbit(Yaw,90.f,120.f,0.f,true,false,Dt,S,Safe);
        TestTrue(TEXT("Visible enemy does not leave view stuck side-on"),FMath::Abs(Yaw-90.f)<16.f);
        TestTrue(TEXT("A distant target leaves less room to orbit"),Rig.TargetAllowance(1100.f,405.f,.8f,.2f)<Safe);
        TestEqual(TEXT("Unlock while idle never snaps"),Rig.UpdateOrbit(Yaw,0.f,{},0.f,false,false,Dt,S),Yaw);
        TestTrue(TEXT("Unlock returns to free"),Rig.Mode==FReelCombatFollow::EView::Free);
        TestTrue(TEXT("Lock crosses +/-180 by short arc"),Rig.UpdateOrbit(179.f,0.f,-179.f,10.f,false,false,Dt,S)>179.f);
        TestEqual(TEXT("Comfort zone"),Rig.ScreenError(FVector(100,50,0),1.f,.2f),0.f);
        TestTrue(TEXT("Outside zone"),Rig.ScreenError(FVector(100,80,0),1.f,.2f)>0.f);
        Rig.Reset();
        Yaw = 0.f;
        for (int32 I=0; I<Rate; ++I)
            Yaw=Rig.UpdateOrbit(Yaw,140.f,22.f,0.f,false,false,Dt,S,65.f);
        TestEqual(TEXT("An on-screen target and rotating pose leave the view alone"),Yaw,0.f);
        for (int32 I=0; I<Rate/3; ++I)
            Yaw=Rig.UpdateOrbit(Yaw,90.f,12.f,0.f,true,false,Dt,S,65.f);
        TestEqual(TEXT("Brief lateral travel does not swing the camera"),Yaw,0.f);
        for (int32 I=0; I<Rate/2; ++I)
            Yaw=Rig.UpdateOrbit(Yaw,-90.f,-145.f,90.f,false,Rig.HoldDodge(true,Dt,S),Dt,S,60.f);
        TestEqual(TEXT("Dodge preserves the entry direction during a crossing"),Yaw,0.f);
        TestTrue(TEXT("Dodge release holds briefly"),Rig.HoldDodge(false,Dt,S));
        for (int32 I=0; I<Rate*2; ++I)
            Yaw=Rig.UpdateOrbit(Yaw,-90.f,-70.f,0.f,false,Rig.HoldDodge(false,Dt,S),Dt,S,60.f);
        TestTrue(TEXT("A stable flank after dodge re-establishes the attack line"),Yaw < -50.f);
        Rig.Reset();
        TestTrue(TEXT("Explicit lock starts acquiring a visible flank immediately"),
            Rig.UpdateOrbit(0.f,0.f,35.f,0.f,false,false,Dt,S,60.f,true)>0.f);
        for (bool bLocked : {false,true})
        {
            Rig.Reset();
            Yaw = 0.f;
            for (int32 I=0; I<Rate*2; ++I)
            {
                const bool bPressed=I<Rate/4;
                Rig.UpdateIntent(nullptr,bPressed,false,false,false);
                Yaw=Rig.UpdateOrbit(Yaw,178.f,bLocked ? TOptional<float>(0.f) : TOptional<float>(),
                    0.f,bPressed,false,Dt,S,42.f,false,bLocked);
                if (bLocked) TestTrue(TEXT("Retreat retains locked target"),FMath::Abs(Yaw)<=42.f);
            }
            if (!bLocked) TestTrue(TEXT("Free reversal finishes after key release"),
                FMath::Abs(FMath::FindDeltaAngleDegrees(Yaw,178.f))<16.f);
        }
        Rig.Reset();
        TestEqual(TEXT("Retreat keeps locked framing"),Rig.SubjectWeight(180.f,0.f,true),1.f);
        Rig.bFollowBody=true;
        TestEqual(TEXT("Soft target behind fighter may fade"),Rig.SubjectWeight(180.f,0.f,false),0.f);
        TestTrue(TEXT("Screen edge overrides strafe delay even at zero body error"),
            Rig.UpdateOrbit(0.f,0.f,85.f,30.f,true,false,Dt,S,35.f,false,true)>0.f);
        TestTrue(TEXT("Lock cone respects wrap"),
            FMath::Abs(Rig.LockOffset(-179.f,179.f,40.f)-2.f)<.1f);
        Rig.Reset();
        TestTrue(TEXT("Dodge alone holds"),Rig.HoldDodge(true,Dt,S));
        TestFalse(TEXT("Counter releases dodge immediately"),Rig.HoldDodge(false,Dt,S,true));
        Yaw=Rig.UpdateOrbit(0.f,94.f,{},0.f,false,false,Dt,S,0.f,false,false,true);
        TestTrue(TEXT("Counter turns on its first frame"),Yaw>0.f && Yaw<=S.CounterRate*Dt+.01f);
        for (int32 I=0; I<Rate/3; ++I)
        {
            const float Body=FRotator::NormalizeAxis(94.f+280.f*(I+1)*Dt);
            const float Next=Rig.UpdateOrbit(Yaw,Body,{},0.f,false,false,Dt,S,0.f,false,false,true);
            const float Step=FMath::FindDeltaAngleDegrees(Yaw,Next);
            TestTrue(TEXT("Counter crosses 180 on a bounded arc"),Step>=0.f && Step<=S.CounterRate*Dt+.01f);
            Yaw=Next;
        }
        TestEqual(TEXT("Manual look interrupts counter"),
            Rig.UpdateOrbit(Yaw,65.f,{},0.f,false,true,Dt,S,0.f,false,false,true),Yaw);
        for (float Side : {-1.f,1.f})
        {
            Rig.Reset();
            Rig.PairSide=Side;
            Rig.UpdatePairOffset(0.f,0.f,140.f,28.f,Dt,true,true);
            TestTrue(TEXT("Close recovery preserves shot side"),Side*Rig.PairOffset>0.f);
            for (int32 I=0; I<Rate;++I)
                Rig.UpdatePairOffset(0.f,0.f,500.f,28.f,Dt,false,false);
            TestTrue(TEXT("Distance releases bias"),FMath::Abs(Rig.PairOffset)<.1f);
        }
        Rig.Reset();
        Yaw=0.f;
        for (int32 I=0; I<Rate*2; ++I)
        {
            Rig.UpdateIntent(nullptr,false,I<Rate/2,false,false);
            Yaw=Rig.UpdateOrbit(Yaw,82.f,I<Rate/2 ? 82.f : -110.f,90.f,false,false,Dt,S,50.f,false,false);
        }
        TestTrue(TEXT("Soft focus cannot drag recovery away from the attack heading"),FMath::Abs(Yaw-82.f)<16.f);
        Rig.UpdateIntent(nullptr,false,false,true,false);
        TestEqual(TEXT("Manual yaw cancels a pending turn while resting"),
            Rig.UpdateOrbit(0.f,82.f,{},0.f,false,false,Dt,S),0.f);
        Rig.Reset();
        FVector Anchor(0,0,82);
        Rig.FollowPivot(Anchor+Offset,Anchor,FRotator::ZeroRotator,Damping,1.f/Rate,1000.f);
        for (int32 Frame=0;Frame<Rate;++Frame)
        {
            // A two-metre combat lunge must not leave its camera behind.
            Anchor.X+=200.f/Rate;
            Rig.FollowPivot(Anchor+Offset,Anchor,FRotator::ZeroRotator,Damping,1.f/Rate,1000.f);
            TestTrue(TEXT("Capsule travel preserves framing at every rate"),(Rig.Pivot-Anchor).Equals(Offset,.001));
        }
        const FVector Pan(0,100,0);
        Rig.FollowPivot(Anchor+Offset+Pan,Anchor,FRotator::ZeroRotator,Damping,1.f/Rate,1000.f);
        TestTrue(TEXT("New target composition still blends"),Rig.Pivot.Y>0 && Rig.Pivot.Y<100);
        Anchor.Y+=300;
        Rig.FollowPivot(Anchor+Offset,Anchor,FRotator::ZeroRotator,Damping,Dt,1000.f,55.f);
        TestTrue(TEXT("Dodge side travel stays bounded"),Anchor.Y>Rig.Pivot.Y && Anchor.Y-Rig.Pivot.Y<=55.);
        Anchor.X+=2000;
        Rig.FollowPivot(Anchor+Offset,Anchor,FRotator::ZeroRotator,Damping,1.f/Rate,1000.f);
        TestTrue(TEXT("Teleport resets stale framing"),Rig.Pivot.Equals(Anchor+Offset,.001));
    }
    return true;
}
#endif
