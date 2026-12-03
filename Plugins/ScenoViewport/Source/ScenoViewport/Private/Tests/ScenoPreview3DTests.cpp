// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/PlatformTime.h"
#include "Scene/ScenoPreview3D.h"
#include "Viewport/ScenoViewportClient.h"

// ---------------------------------------------------------------------------
// Sceno.Preview3D — volumes boites, projection et cout CPU (T7).
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoPreview3DTest, "Sceno.Preview3D",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoPreview3DTest::RunTest(const FString& Parameters)
{
	// --- Boite non tournee : dimensions et appui au sol ---------------------
	const FScenoPreviewBox Box = ScenoPreview::MakeBox(FVector(100.0, 200.0, 50.0),
		FRotator::ZeroRotator, 40.0, 20.0, 60.0, 15.0);
	TestEqual(TEXT("8 coins"), Box.Corners.Num(), ScenoPreview::BoxCornerCount);
	TestEqual(TEXT("largeur conservee"), static_cast<float>(Box.WidthCm), 40.0f, 1e-3f);
	TestEqual(TEXT("profondeur conservee"), static_cast<float>(Box.DepthCm), 20.0f, 1e-3f);
	TestEqual(TEXT("hauteur conservee"), static_cast<float>(Box.HeightCm), 60.0f, 1e-3f);
	TestEqual(TEXT("centre au demi-volume"), static_cast<float>(Box.Center.Z), 80.0f, 1e-3f);
	TestEqual(TEXT("bas du volume sur l'ancrage"), static_cast<float>(Box.BoundsMin.Z), 50.0f, 1e-3f);
	TestEqual(TEXT("haut du volume"), static_cast<float>(Box.BoundsMax.Z), 110.0f, 1e-3f);
	TestEqual(TEXT("etendue X"), static_cast<float>(Box.BoundsMin.X), 80.0f, 1e-3f);
	TestEqual(TEXT("etendue X max"), static_cast<float>(Box.BoundsMax.X), 120.0f, 1e-3f);
	TestEqual(TEXT("etendue Y"), static_cast<float>(Box.BoundsMin.Y), 190.0f, 1e-3f);
	TestEqual(TEXT("etendue Y max"), static_cast<float>(Box.BoundsMax.Y), 210.0f, 1e-3f);

	// --- Rotation lacet de 90 degres : largeur et profondeur echangees ------
	const FScenoPreviewBox Rotated = ScenoPreview::MakeBox(FVector(100.0, 200.0, 50.0),
		FRotator(0.0, 90.0, 0.0), 40.0, 20.0, 60.0, 15.0);
	TestEqual(TEXT("rotation X min"), static_cast<float>(Rotated.BoundsMin.X), 90.0f, 1e-3f);
	TestEqual(TEXT("rotation X max"), static_cast<float>(Rotated.BoundsMax.X), 110.0f, 1e-3f);
	TestEqual(TEXT("rotation Y min"), static_cast<float>(Rotated.BoundsMin.Y), 180.0f, 1e-3f);
	TestEqual(TEXT("rotation Y max"), static_cast<float>(Rotated.BoundsMax.Y), 220.0f, 1e-3f);

	// --- Repli : une dimension inconnue ne produit pas un volume nul --------
	const FScenoPreviewBox Fallback = ScenoPreview::MakeBox(FVector::ZeroVector,
		FRotator::ZeroRotator, 0.0, 0.0, 0.0, 30.0);
	TestEqual(TEXT("repli largeur"), static_cast<float>(Fallback.WidthCm), 30.0f, 1e-3f);
	TestEqual(TEXT("repli profondeur"), static_cast<float>(Fallback.DepthCm), 30.0f, 1e-3f);
	TestEqual(TEXT("repli hauteur"), static_cast<float>(Fallback.HeightCm), 37.5f, 1e-3f);

	// --- 12 aretes, toutes dans les coins ----------------------------------
	const TArray<FIntPoint>& Edges = ScenoPreview::GetBoxEdges();
	TestEqual(TEXT("12 aretes"), Edges.Num(), ScenoPreview::BoxEdgeCount);
	TSet<FIntPoint> UniqueEdges;
	for (const FIntPoint& Edge : Edges)
	{
		TestTrue(TEXT("indice d'arete valide"), Box.Corners.IsValidIndex(Edge.X) && Box.Corners.IsValidIndex(Edge.Y));
		const FIntPoint Sorted(FMath::Min(Edge.X, Edge.Y), FMath::Max(Edge.X, Edge.Y));
		UniqueEdges.Add(Sorted);
	}
	TestEqual(TEXT("aretes uniques"), UniqueEdges.Num(), ScenoPreview::BoxEdgeCount);

	// --- Projection : les huit coins devant la camera ----------------------
	const FVector2D ViewportSize(1280.0, 720.0);
	const FScenoViewportCamera Camera = ScenoViewport::MakeDefault();
	const FScenoPreviewBox FrontBox = ScenoPreview::MakeBox(FVector::ZeroVector,
		FRotator::ZeroRotator, 100.0, 100.0, 100.0, 20.0);
	FScenoPreviewProjectedBox Projected;
	TestTrue(TEXT("boite devant la camera projetee"), ScenoPreview::ProjectBox(Camera, ViewportSize,
		ScenoViewport::DefaultFov, FrontBox, Projected));
	TestEqual(TEXT("8 coins projetes"), Projected.VisibleCount, ScenoPreview::BoxCornerCount);
	TestEqual(TEXT("8 coins a l'ecran"), Projected.Corners.Num(), ScenoPreview::BoxCornerCount);
	TestEqual(TEXT("8 profondeurs"), Projected.Depths.Num(), ScenoPreview::BoxCornerCount);
	TestTrue(TEXT("centre proche du milieu horizontal"), FMath::Abs(Projected.CenterScreen.X - 640.0) < 2.0);
	TestTrue(TEXT("centre au-dessus du milieu vertical"), Projected.CenterScreen.Y < 360.0);
	TestTrue(TEXT("distance de tri positive"), Projected.CenterDistance > 1000.0);

	// --- Derriere la camera : rien n'est dessine ---------------------------
	const FScenoPreviewBox BehindBox = ScenoPreview::MakeBox(FVector(-3000.0, 0.0, 0.0),
		FRotator::ZeroRotator, 100.0, 100.0, 100.0, 20.0);
	FScenoPreviewProjectedBox Hidden;
	TestFalse(TEXT("boite derriere refusee"), ScenoPreview::ProjectBox(Camera, ViewportSize,
		ScenoViewport::DefaultFov, BehindBox, Hidden));
	TestEqual(TEXT("aucun coin visible derriere"), Hidden.VisibleCount, 0);

	// --- Cadrage : distance lisible et bornee ------------------------------
	TestEqual(TEXT("cadrage proportionne"), static_cast<float>(ScenoPreview::SuggestFocusDistance(Box)),
		480.0f, 1e-3f);
	const FScenoPreviewBox Tiny = ScenoPreview::MakeBox(FVector::ZeroVector, FRotator::ZeroRotator,
		2.0, 2.0, 2.0, 2.0);
	TestEqual(TEXT("cadrage minimal"), static_cast<float>(ScenoPreview::SuggestFocusDistance(Tiny)),
		200.0f, 1e-3f);

	// --- Cout CPU : 400 volumes construits et projetes ---------------------
	const double Start = FPlatformTime::Seconds();
	int32 VisibleBoxes = 0;
	for (int32 Index = 0; Index < 400; ++Index)
	{
		const int32 X = Index % 20;
		const int32 Y = Index / 20;
		const FScenoPreviewBox PerfBox = ScenoPreview::MakeBox(
			FVector(X * 100.0, Y * 100.0, 0.0), FRotator(0.0, (Index % 8) * 45.0, 0.0),
			30.0, 30.0, 40.0, 15.0);
		FScenoPreviewProjectedBox PerfProjected;
		if (ScenoPreview::ProjectBox(Camera, ViewportSize, ScenoViewport::DefaultFov, PerfBox, PerfProjected))
		{
			++VisibleBoxes;
		}
	}
	const double ElapsedMs = (FPlatformTime::Seconds() - Start) * 1000.0;
	AddInfo(FString::Printf(TEXT("400 volumes : %d visibles, %.3f ms"), VisibleBoxes, ElapsedMs));
	TestTrue(TEXT("volumes visibles dans la grille de test"), VisibleBoxes > 0);
	TestTrue(TEXT("400 volumes sous 250 ms"), ElapsedMs < 250.0);

	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Viewport.Preview3D — options d'affichage et cadrage du client.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoViewportPreview3DTest, "Sceno.Viewport.Preview3D",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoViewportPreview3DTest::RunTest(const FString& Parameters)
{
	FScenoViewportClient Client;
	Client.SetViewportSize(FVector2D(1280.0, 720.0));

	// --- Etat par defaut ---------------------------------------------------
	TestTrue(TEXT("volumes actifs par defaut"), Client.IsPreview3DEnabled());
	TestTrue(TEXT("marqueurs actifs par defaut"), Client.AreFixtureMarkersVisible());
	TestTrue(TEXT("cables actifs par defaut"), Client.AreCablesVisible());
	TestFalse(TEXT("etiquettes masquees par defaut"), Client.AreLabelsVisible());
	TestEqual(TEXT("aucun volume dessine avant Draw"), Client.GetLastVolumeCount(), 0);

	// --- Bascule par touches ----------------------------------------------
	TestTrue(TEXT("P traite"), Client.OnKeyDown(TEXT("p")));
	TestFalse(TEXT("P masque les volumes"), Client.IsPreview3DEnabled());
	TestTrue(TEXT("L traite"), Client.OnKeyDown(TEXT("l")));
	TestTrue(TEXT("L affiche les etiquettes"), Client.AreLabelsVisible());

	// --- Options directes --------------------------------------------------
	Client.SetPreview3DEnabled(true);
	Client.SetFixtureMarkersVisible(false);
	Client.SetCablesVisible(false);
	Client.SetLabelsVisible(false);
	TestTrue(TEXT("volumes retablis"), Client.IsPreview3DEnabled());
	TestFalse(TEXT("marqueurs masques"), Client.AreFixtureMarkersVisible());
	TestFalse(TEXT("cables masques"), Client.AreCablesVisible());
	TestFalse(TEXT("etiquettes masquees"), Client.AreLabelsVisible());

	// --- Cadrage sur la selection -----------------------------------------
	FScenoViewportFixture Fixture;
	Fixture.Id = TEXT("fixture-preview");
	Fixture.Label = TEXT("Moving head");
	Fixture.Position = FVector(100.0, 200.0, 50.0);
	Fixture.SizeCm = 15.0f;
	Fixture.WidthCm = 40.0f;
	Fixture.DepthCm = 20.0f;
	Fixture.HeightCm = 60.0f;
	Client.SetFixtures({Fixture});

	TestFalse(TEXT("sans selection, pas de cadrage"), Client.FocusSelection());
	Client.SelectFixture(0);
	TestTrue(TEXT("cadrage de la selection"), Client.FocusSelection());
	TestEqual(TEXT("cible X du cadrage"), static_cast<float>(Client.GetCamera().Target.X), 100.0f, 1e-3f);
	TestEqual(TEXT("cible Y du cadrage"), static_cast<float>(Client.GetCamera().Target.Y), 200.0f, 1e-3f);
	TestEqual(TEXT("cible Z au centre du volume"), static_cast<float>(Client.GetCamera().Target.Z), 80.0f, 1e-3f);
	TestEqual(TEXT("distance de cadrage"), static_cast<float>(Client.GetCamera().Distance), 480.0f, 1e-3f);
	TestTrue(TEXT("touche F traitee"), Client.OnKeyDown(TEXT("f")));

	return true;
}

#endif
