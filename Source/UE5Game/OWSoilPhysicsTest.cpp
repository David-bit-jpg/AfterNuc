#include "OWSoilPhysics.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS
// The worked examples of design/gdd/burrowing.md (clay, 30 m deep, the default home).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FOWSoilPhysicsTest, "UE5Game.Burrowing.Formulas", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FOWSoilPhysicsTest::RunTest(const FString&)
{
	const FSoilLayer Clay;
	auto Near = [this](const TCHAR* What, double Got, double Want) { TestTrue(FString::Printf(TEXT("%s: got %f, want %f"), What, Got, Want), FMath::Abs(Got - Want) <= FMath::Abs(Want) * 0.01); };
	const double Sv = OWSoil3::VerticalPressure(Clay, 4.8, 0.5, 30.0), S = OWSoil3::Strength(Clay, Sv, 0.5), Sr = OWSoil3::Remoulded(Clay, S);
	Near(TEXT("F1 pressure"), Sv, 218900);
	Near(TEXT("F2 strength"), S, 64840);
	Near(TEXT("F2 remoulded"), Sr, 21610);
	Near(TEXT("F3 speed"), OWSoil3::Advance(80e6, 0.6, Clay, 12.96, 132, Sr, 1.0), 3.02);
	TestEqual(TEXT("F3 no power"), OWSoil3::Advance(0, 0.6, Clay, 12.96, 132, Sr, 1.0), 0.0);
	TestEqual(TEXT("F1 above ground"), OWSoil3::VerticalPressure(Clay, 4.8, 0.5, -3.0), 0.0);
	TestEqual(TEXT("F4 held"), OWSoil3::Drift(Clay, 124, 40000, 132, S), 0.0);
	// Strength lost completely: rises at net / (area * viscosity) = 1.902 MN / (132 * 30 kPa s/m).
	Near(TEXT("F4 rising"), OWSoil3::Drift(Clay, 124, 40000, 132, 0.0), 0.4803);
	TestTrue(TEXT("F4 heavy sinks"), OWSoil3::Drift(Clay, 124, 400000, 132, 0.0) < 0.0);
	TestTrue(TEXT("F1 levels off with depth"), OWSoil3::VerticalPressure(Clay, 4.8, 0.5, 400) < 245000);
	return true;
}
#endif
