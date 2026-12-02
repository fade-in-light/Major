// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Scene/ScenoFrameStats.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoFrameStatsTest,
	"Sceno.Viewport.FrameStats",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoFrameStatsTest::RunTest(const FString& Parameters)
{
	FScenoFrameStats Stats;

	TestFalse(TEXT("rien a annoncer avant la premiere image"), Stats.IsReady());
	Stats.AddFrame(100.0);
	TestFalse(TEXT("une seule image ne donne pas de fps"), Stats.IsReady());
	TestEqual(TEXT("compteur a une image"), Stats.GetFrameCount(), 1);

	// 120 images a 60 Hz : 119 intervalles de 1/60 s.
	for (int32 Index = 1; Index <= 119; ++Index)
	{
		Stats.AddFrame(100.0 + Index / 60.0);
	}

	TestEqual(TEXT("120 images"), Stats.GetFrameCount(), 120);
	TestEqual(TEXT("duree couverte"), Stats.GetElapsedSeconds(), 119.0 / 60.0, 1e-6);
	TestEqual(TEXT("60 fps"), Stats.AverageFps(), 60.0, 0.001);
	TestEqual(TEXT("pire image a 16,7 ms"), Stats.GetWorstFrameSeconds() * 1000.0, 1000.0 / 60.0, 0.01);
	TestTrue(TEXT("le resume est lisible"), Stats.Describe().Contains(TEXT("fps")));

	// Une image lente fait baisser la moyenne sans la fausser : 60 images a 30 Hz.
	FScenoFrameStats Slow;
	Slow.AddFrame(0.0);
	for (int32 Index = 1; Index <= 60; ++Index)
	{
		Slow.AddFrame(Index / 30.0);
	}
	TestEqual(TEXT("30 fps"), Slow.AverageFps(), 30.0, 0.001);

	// Une remise a zero repart de la premiere image.
	Slow.Reset();
	TestEqual(TEXT("compteur remis a zero"), Slow.GetFrameCount(), 0);
	TestFalse(TEXT("plus de mesure apres remise a zero"), Slow.IsReady());
	return true;
}

#endif
