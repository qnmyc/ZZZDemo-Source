#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Camera/ReelCameraComponent.h"
#include "Camera/ReelCameraMode_ThirdPerson.h"
#include "UObject/UnrealType.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FReelCameraViewTargetResetTest, "REEL.Camera.ViewTargetReset",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FReelCameraViewTargetResetTest::RunTest(const FString& Parameters)
{
    auto* Camera = NewObject<UReelCameraComponent>();
    auto* Stack = NewObject<UReelCameraModeStack>(Camera);
    Stack->PushCameraMode(UReelCameraMode_ThirdPerson::StaticClass());

    // Inspect the real stack cache without creating a Pawn, world, or test map.
    auto* CacheProperty = FindFProperty<FArrayProperty>(UReelCameraModeStack::StaticClass(), TEXT("CameraModeInstances"));
    auto* ResetProperty = FindFProperty<FBoolProperty>(UReelCameraMode::StaticClass(), TEXT("bResetInterpolation"));
    if (!TestNotNull(TEXT("Mode cache is reflected"), CacheProperty) ||
        !TestNotNull(TEXT("One-frame reset request is reflected"), ResetProperty))
    {
        return false;
    }
    auto* ModeProperty = CastField<FObjectPropertyBase>(CacheProperty->Inner);
    if (!TestNotNull(TEXT("Mode cache contains object references"), ModeProperty))
    {
        return false;
    }
    FScriptArrayHelper Cache(CacheProperty, CacheProperty->ContainerPtrToValuePtr<void>(Stack));
    if (!TestEqual(TEXT("First push creates a cached mode"), Cache.Num(), 1))
    {
        return false;
    }
    auto* Active = CastChecked<UReelCameraMode_ThirdPerson>(ModeProperty->GetObjectPropertyValue(Cache.GetRawPtr(0)));
    auto* CachedInactive = NewObject<UReelCameraMode_ThirdPerson>(Camera);
    ModeProperty->SetObjectPropertyValue(Cache.GetRawPtr(Cache.AddValue()), CachedInactive);

    for (auto* Mode : {Active, CachedInactive})
    {
        Mode->AimLineToDesiredPosBlockedPct = .12f;
        Mode->PenetrationRecoveryHoldRemaining = .08f;
        for (auto& Feeler : Mode->PenetrationAvoidanceFeelers)
        {
            Feeler.FramesUntilNextTrace = 5;
        }
        ResetProperty->SetPropertyValue_InContainer(Mode, false);
    }

    // This is the previously missed path: the existing top mode does not reactivate.
    Stack->PushCameraMode(UReelCameraMode_ThirdPerson::StaticClass());
    TestEqual(TEXT("Re-pushing the active mode preserves the old collision history"), Active->AimLineToDesiredPosBlockedPct, .12f);
    Stack->ResetInterpolation();
    for (auto* Mode : {Active, CachedInactive})
    {
        TestEqual(TEXT("View-target reset discards the previous wall distance"), Mode->AimLineToDesiredPosBlockedPct, 1.f);
        TestEqual(TEXT("View-target reset discards the previous recovery delay"), Mode->PenetrationRecoveryHoldRemaining, 0.f);
        TestTrue(TEXT("Next camera evaluation receives a reset request"), ResetProperty->GetPropertyValue_InContainer(Mode));
        for (const auto& Feeler : Mode->PenetrationAvoidanceFeelers)
        {
            TestEqual(TEXT("Every probe is ready to trace the new view immediately"), Feeler.FramesUntilNextTrace, 0);
        }
    }
    TestTrue(TEXT("Resetting view history does not disable the mode stack"), Stack->IsStackActivate());
    TestEqual(TEXT("Resetting view history preserves the active blend weight"), Active->GetBlendWeight(), 1.f);

    Active->AimLineToDesiredPosBlockedPct = .2f;
    Active->PenetrationAvoidanceFeelers.Last().FramesUntilNextTrace = 4;
    Active->OnActivation();
    TestEqual(TEXT("Normal mode activation uses the same collision reset"), Active->AimLineToDesiredPosBlockedPct, 1.f);
    TestEqual(TEXT("Normal activation also restarts side probes"), Active->PenetrationAvoidanceFeelers.Last().FramesUntilNextTrace, 0);
    return true;
}
#endif
