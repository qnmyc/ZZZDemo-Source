#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Camera/ReelParryFraming.h"
#include "Camera/ReelCombatComposition.h"
#include "Camera/ReelCameraFramingProfile.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelParryFramingTest, "REEL.Camera.ParryFramingSeparation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FReelParryFramingTest::RunTest(const FString&)
{
    using Frame = FReelParryFraming;
    for (float Facing : {-179.f, -90.f, 0.f, 90.f, 179.f})
    for (float From : {-180.f, -130.f, -50.f, 0.f, 50.f, 130.f, 180.f})
    {
        const int Side = Frame::ChooseSide(Facing+From,Facing,Facing,53.f,-1);
        const float Orbit = Frame::OrbitYaw(Facing,Side,53.f);
        FRotator Lens;
        const FVector Offset = Frame::PlaceLens(Orbit,Side,FVector2D(.45,.76),1.5f,7.f,
            82.f,405.f,FMath::Tan(FMath::DegreesToRadians(23.f)),16.f/9.f,Lens);
        const FVector Local = FRotator(0.f,Facing,0.f).UnrotateVector(Offset);
        TestTrue(TEXT("Camera stays behind the incoming player"),Local.X < -200.);
        TestTrue(TEXT("Camera is laterally offset"),FMath::Abs(Local.Y) > 290.);
        TestTrue(TEXT("Low lens stays above ground"),Local.Z+82. > 30. && Local.Z+82. < 96.);
        TestTrue(TEXT("Lens looks slightly upward on either side"), Lens.Pitch>0. && Lens.Pitch<3.);
        TestTrue(TEXT("Horizon rises toward the opponent"), Lens.Roll*Side<0.);
        TestEqual(TEXT("Equivalent yaw keeps side"),Side,Frame::ChooseSide(Facing+From+360.f,Facing,Facing,53.f,-1));
    }
    TestEqual(TEXT("Prior screen position cannot force a wide crossover"),
        Frame::ChooseSide(0.f,26.f,26.f,53.f,-1,Frame::ScreenSide(400.f,-54.f)),-1);
    TestEqual(TEXT("Prior screen position can break a close tie"),
        Frame::ChooseSide(0.f,0.f,0.f,53.f,-1,Frame::ScreenSide(400.f,-54.f)),1);
    for (float Aspect : {4.f/3.f,16.f/9.f,21.f/9.f})
    for (int Side : {-1,1})
    for (const FVector2D Anchor : {FVector2D(.455,.766),FVector2D(.425,.790)})
    {
        FRotator Lens;
        const float Heading = Frame::OrbitYaw(0,Side,53.f);
        const float TanV = FMath::Tan(FMath::DegreesToRadians(23.f));
        const FVector Eye = Frame::PlaceLens(Heading,Side,Anchor,1.5f,7.f,82.f,405.f,TanV,Aspect,Lens);
        const float FOV = FReelCameraSelectionLensRuntime::VerticalToHorizontal(46.f,Aspect);
        FVector2D Ground, Enemy;
        TestTrue(TEXT("Anchor in front of camera"),
            FReelCombatComposition::Project(FVector(0,0,-82),Eye,Lens,FOV,Aspect,Ground));
        const double X = Side<0 ? Anchor.X : 1.-Anchor.X;
        TestTrue(TEXT("Anchor stays off centre and mirrors"), Ground.Equals(FVector2D(X,Anchor.Y),.001));
        TestTrue(TEXT("Enemy remains on the opposite side of the player"),
            FReelCombatComposition::Project(FVector(160,0,30),Eye,Lens,FOV,Aspect,Enemy) &&
            Side*(Ground.X-Enemy.X)>.08 && Enemy.Y<Ground.Y);
        const FVector LongEye = Frame::PlaceLens(Heading,Side,Anchor,1.5f,7.f,82.f,650.f,TanV,Aspect,Lens);
        TestTrue(TEXT("Widening the arm retains a low lens"),LongEye.Z+82.<=97. && LongEye.Z+82.>30.);
    }
    TestEqual(TEXT("Enemy screen right before handoff"),
        Frame::ChooseSide(0.f,37.f,37.f,53.f,1,Frame::ScreenSide(400.f,105.f)),-1);
    TestEqual(TEXT("No side signal near centre"),Frame::ScreenSide(400.f,4.f),0);
    TestEqual(TEXT("Ignore targets behind lens"),Frame::ScreenSide(-100.f,40.f),0);
    TestEqual(TEXT("Left shot"),Frame::ChooseSide(-60.f,0.f,0.f,53.f,1),-1);
    TestEqual(TEXT("Right shot"),Frame::ChooseSide(60.f,0.f,0.f,53.f,-1),1);
    TestEqual(TEXT("Front tie retains previous side"),Frame::ChooseSide(180.f,0.f,0.f,53.f,-1),-1);
    TestEqual(TEXT("Avoid overlap with a flanking target"),Frame::ChooseSide(25.f,0.f,53.f,53.f,1),-1);
    return true;
}
#endif
