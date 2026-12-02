// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Scene/ScenoViewportGrid.h"
#include "Scene/ScenoViewportInput.h"
#include "Scene/ScenoViewportModel.h"

// ---------------------------------------------------------------------------
// Sceno.Viewport.Projection — un point du monde en pixels, sans rendu.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoViewportProjectionTest, "Sceno.Viewport.Projection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoViewportProjectionTest::RunTest(const FString& Parameters)
{
	const FVector2D Size(1920.0, 1080.0);
	const FScenoViewportCamera Camera = ScenoViewport::MakeDefault();

	FVector2D Screen;
	double Depth = 0.0;

	TestTrue(TEXT("cible projetee"), ScenoViewport::ProjectToScreen(Camera, FVector::ZeroVector,
		Size, 50.0, Screen, Depth));
	TestEqual(TEXT("centre X"), static_cast<float>(Screen.X), 960.0f, 0.5f);
	TestEqual(TEXT("centre Y"), static_cast<float>(Screen.Y), 540.0f, 0.5f);
	TestEqual(TEXT("profondeur de la cible"), static_cast<float>(Depth), 1200.0f, 0.01f);

	// 540 / tan(25 degres) = 1158,04 px de focale ; 100 cm a 2400 cm donnent 48,25 px.
	TestTrue(TEXT("point decale"), ScenoViewport::ProjectToScreen(Camera, FVector(1200.0, 100.0, 0.0),
		Size, 50.0, Screen, Depth));
	TestEqual(TEXT("decalage horizontal"), static_cast<float>(Screen.X), 1008.25f, 0.05f);
	TestEqual(TEXT("reste sur la ligne"), static_cast<float>(Screen.Y), 540.0f, 0.05f);

	TestTrue(TEXT("point en hauteur"), ScenoViewport::ProjectToScreen(Camera, FVector(1200.0, 0.0, 100.0),
		Size, 50.0, Screen, Depth));
	TestEqual(TEXT("monte a l'ecran"), static_cast<float>(Screen.Y), 491.75f, 0.05f);

	TestFalse(TEXT("point derriere ignore"), ScenoViewport::ProjectToScreen(Camera,
		FVector(-2000.0, 0.0, 0.0), Size, 50.0, Screen, Depth));

	TestFalse(TEXT("vue degeneree"), ScenoViewport::ProjectToScreen(Camera, FVector::ZeroVector,
		FVector2D(0.0, 0.0), 50.0, Screen, Depth));

	// Orthographique : 1920 px pour 1200 cm, soit 1,6 px/cm.
	FScenoViewportCamera Narrow = ScenoViewport::MakeDefault();
	ScenoViewport::SetOrtho(Narrow, true);
	Narrow.OrthoWidth = 1200.0;
	TestTrue(TEXT("projection ortho"), ScenoViewport::ProjectToScreen(Narrow, FVector(1200.0, 100.0, 0.0),
		Size, 50.0, Screen, Depth));
	TestEqual(TEXT("100 cm = 160 px en ortho"), static_cast<float>(Screen.X), 1120.0f, 0.01f);

	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Viewport.Grid — pas adaptatif, etendue, axes, projection.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoViewportGridTest, "Sceno.Viewport.Grid",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoViewportGridTest::RunTest(const FString& Parameters)
{
	const FVector2D Size(1920.0, 1080.0);

	FScenoViewportCamera Top = ScenoViewport::MakeDefault();
	ScenoViewport::SetPreset(Top, EScenoViewPreset::Top);

	const FScenoGrid Grid = ScenoViewport::BuildGrid(Top, Size);
	// Vue de dessus orthographique : 10 cm couvrent 17 px, le pas reste a 10 cm.
	TestEqual(TEXT("pas de 10 cm en vue de dessus"), static_cast<float>(Grid.StepCm), 10.0f, 1e-4f);
	// 32 pas de chaque cote : la grille couvre la hauteur visible en orthographique.
	TestEqual(TEXT("etendue couvrant la vue"), static_cast<float>(Grid.ExtentCm), 320.0f, 1e-4f);
	// Dimensionnement automatique : la grille couvre la hauteur visible (ici 1200 cm de
	// distance en perspective donnent 10 pas de chaque cote au minimum).
	TestTrue(TEXT("grille dimensionnee sur l'ecran"), Grid.LineCount >= 42);
	TestEqual(TEXT("un segment par ligne en vue de dessus"), Grid.Segments.Num(), Grid.LineCount);
	TestEqual(TEXT("deux axes du monde"), Grid.AxisCount, 2);
	TestTrue(TEXT("etendue couvrant l'ecran"), Grid.ExtentCm >= 300.0);

	bool bAllFinite = true;
	bool bCrossesCenter = false;
	for (const FScenoGridSegment& Segment : Grid.Segments)
	{
		bAllFinite &= FMath::IsFinite(Segment.Start.X) && FMath::IsFinite(Segment.Start.Y)
			&& FMath::IsFinite(Segment.End.X) && FMath::IsFinite(Segment.End.Y);
		bCrossesCenter |= FMath::IsNearlyEqual(Segment.Start.X, 960.0, 2.0)
			&& FMath::IsNearlyEqual(Segment.End.X, 960.0, 2.0);
	}
	TestTrue(TEXT("coordonnees finies"), bAllFinite);
	TestTrue(TEXT("la grille passe par le centre de l'ecran"), bCrossesCenter);

	// La grille est ancree sur la cible : deplacer la camera deplace le quadrillage avec elle,
	// donc l'image reste la meme. Ce qui change, c'est ce que la grille couvre du monde : a
	// 200 cm en Y, l'axe X (Y = 0) sort de l'etendue de ±100 cm et sa ligne disparait, tandis
	// que l'axe Y (X = 0) reste dans le cadre.
	FScenoViewportCamera Moved = Top;
	Moved.Target = FVector(0.0, 200.0, 0.0);
	const FScenoGrid MovedGrid = ScenoViewport::BuildGrid(Moved, Size, 50.0, 10);
	TestEqual(TEXT("meme nombre de lignes"), MovedGrid.Segments.Num(), 42);
	TestEqual(TEXT("l'axe X sort de la grille"), MovedGrid.AxisCount, 1);

	// En perspective, le pas depend de la place qu'il occupe a l'ecran : 10 cm a 12 m font
	// 9,65 px sur 1080 de haut (on garde 10 cm) mais 6,4 px sur 720 (on monte a 1 m).
	TestEqual(TEXT("10 cm tiennent sur un ecran de 1080 px"),
		static_cast<float>(ScenoViewport::BuildGrid(ScenoViewport::MakeDefault(), Size).StepCm), 10.0f, 1e-4f);
	TestEqual(TEXT("1 m sur un ecran de 720 px"),
		static_cast<float>(ScenoViewport::BuildGrid(ScenoViewport::MakeDefault(), FVector2D(1280.0, 720.0)).StepCm),
		100.0f, 1e-4f);

	FScenoViewportCamera FarAway = ScenoViewport::MakeDefault();
	FarAway.Distance = 3000.0;
	TestEqual(TEXT("pas de 1 m a 30 m"),
		static_cast<float>(ScenoViewport::BuildGrid(FarAway, Size).StepCm), 100.0f, 1e-4f);

	FScenoViewportCamera CloseUp = ScenoViewport::MakeDefault();
	CloseUp.Distance = 100.0;
	TestEqual(TEXT("pas de 1 cm a 1 m"),
		static_cast<float>(ScenoViewport::BuildGrid(CloseUp, Size).StepCm), 1.0f, 1e-4f);

	// Vue par la tranche : les lignes derriere la camera disparaissent au lieu de partir a
	// l'infini, donc il y a moins de segments que de lignes demandees.
	const FScenoGrid Sideways = ScenoViewport::BuildGrid(ScenoViewport::MakeDefault(), Size, 50.0, 10);
	TestEqual(TEXT("lignes demandees"), Sideways.LineCount, 42);
	TestTrue(TEXT("segments projetes au plus egaux"), Sideways.Segments.Num() <= Sideways.LineCount);

	const FScenoGrid EmptyGrid = ScenoViewport::BuildGrid(Top, Size, 50.0, -1);
	TestEqual(TEXT("aucune ligne"), EmptyGrid.Segments.Num(), 0);

	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Viewport.Input — gestes, molette, presets, touches.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoViewportInputTest, "Sceno.Viewport.Input",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoViewportInputTest::RunTest(const FString& Parameters)
{
	TestEqual(TEXT("bouton gauche = orbite"), static_cast<int32>(ScenoViewportInput::DragForButton(0)),
		static_cast<int32>(EScenoViewportDrag::Orbit));
	TestEqual(TEXT("bouton milieu = pan"), static_cast<int32>(ScenoViewportInput::DragForButton(2)),
		static_cast<int32>(EScenoViewportDrag::Pan));
	TestEqual(TEXT("bouton droit = rien"), static_cast<int32>(ScenoViewportInput::DragForButton(1)),
		static_cast<int32>(EScenoViewportDrag::None));

	FScenoViewportCamera Camera = ScenoViewport::MakeDefault();
	ScenoViewportInput::ApplyDrag(Camera, EScenoViewportDrag::Orbit, FVector2D(10.0, -5.0),
		FVector2D(1920.0, 1080.0));
	TestEqual(TEXT("10 px = 3 degres"), static_cast<float>(Camera.Yaw), 3.0f, 1e-4f);
	TestEqual(TEXT("glisser vers le haut incline vers le haut"), static_cast<float>(Camera.Pitch),
		1.5f, 1e-4f);

	FScenoViewportCamera Panned = ScenoViewport::MakeDefault();
	Panned.Distance = 1000.0;
	ScenoViewportInput::ApplyDrag(Panned, EScenoViewportDrag::Pan, FVector2D(100.0, 0.0),
		FVector2D(1920.0, 1080.0));
	TestEqual(TEXT("pan a l'echelle de la distance"), static_cast<float>(Panned.Target.Y), -86.353f, 0.02f);

	FScenoViewportCamera Zoomed = ScenoViewport::MakeDefault();
	ScenoViewportInput::ApplyWheel(Zoomed, 240.0);
	TestEqual(TEXT("deux crans"), static_cast<float>(Zoomed.Distance), 991.74f, 0.05f);
	const double Before = Zoomed.Distance;
	ScenoViewportInput::ApplyWheel(Zoomed, 0.0);
	TestEqual(TEXT("molette nulle ignoree"), static_cast<float>(Zoomed.Distance),
		static_cast<float>(Before), 1e-4f);

	EScenoViewPreset Preset = EScenoViewPreset::Perspective;
	TestTrue(TEXT("pave 1 = face"), ScenoViewportInput::PresetForKeyName(TEXT("NumPadOne"), Preset));
	TestEqual(TEXT("preset lu"), static_cast<int32>(Preset), static_cast<int32>(EScenoViewPreset::Front));
	TestTrue(TEXT("pave 3 = cote"), ScenoViewportInput::PresetForKeyName(TEXT("NumPadThree"), Preset));
	TestTrue(TEXT("pave 7 = dessus"), ScenoViewportInput::PresetForKeyName(TEXT("7"), Preset));
	TestEqual(TEXT("preset dessus"), static_cast<int32>(Preset), static_cast<int32>(EScenoViewPreset::Top));
	TestTrue(TEXT("pave 5 = perspective"), ScenoViewportInput::PresetForKeyName(TEXT("NumpadFive"), Preset));
	TestFalse(TEXT("touche inconnue"), ScenoViewportInput::PresetForKeyName(TEXT("F9"), Preset));

	TestEqual(TEXT("avant seul"),
		static_cast<float>(ScenoViewportInput::MovementForKeys(true, false, false, false, false, false).X),
		1.0f, 1e-5f);
	TestEqual(TEXT("avant + arriere s'annulent"),
		static_cast<float>(ScenoViewportInput::MovementForKeys(true, true, false, false, false, false).X),
		0.0f, 1e-5f);
	const FVector Diagonal = ScenoViewportInput::MovementForKeys(true, false, false, true, false, false);
	TestEqual(TEXT("diagonale normalisee"), static_cast<float>(Diagonal.Size()), 1.0f, 1e-4f);

	FScenoViewportCamera Flying = ScenoViewport::MakeDefault();
	ScenoViewportInput::ApplyKeyMovement(Flying, true, false, false, false, false, false, 0.5, 1000.0);
	TestEqual(TEXT("vol de 5 m"), static_cast<float>(Flying.Target.X), 500.0f, 1e-3f);
	ScenoViewportInput::ApplyKeyMovement(Flying, false, false, false, false, true, false, 1.0, 1000.0);
	TestEqual(TEXT("montee"), static_cast<float>(Flying.Target.Z), 1000.0f, 1e-3f);

	return true;
}

#endif
