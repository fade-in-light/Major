// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Scene/ScenoViewportModel.h"
#include "Viewport/ScenoViewportClient.h"

// ---------------------------------------------------------------------------
// Sceno.Viewport.Client — l'hote repond a la souris et au clavier sans fenetre.
//
// Aucun FViewport ni FCanvas ici : on teste le cablage des entrees sur la camera, ce qui est
// exactement ce que le widget transmet. Le dessin (Draw) n'est pas couvert.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoViewportClientTest, "Sceno.Viewport.Client",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoViewportClientTest::RunTest(const FString& Parameters)
{
	// Orientation neutre : les valeurs attendues ne dependent pas de la vue 3/4 par defaut.
	const FScenoViewportCamera Neutral = ScenoViewport::MakeDefault();

	FScenoViewportClient Client;
	Client.SetViewportSize(FVector2D(1920.0, 1080.0));
	Client.SetCamera(Neutral);

	TestEqual(TEXT("camera par defaut"), static_cast<float>(Client.GetCamera().Distance), 1200.0f, 1e-4f);
	TestFalse(TEXT("pas de geste au depart"), Client.IsDragging());

	// --- orbite : bouton gauche --------------------------------------------
	Client.OnMouseButtonDown(0, FVector2D(900.0, 500.0));
	TestEqual(TEXT("orbite en cours"), static_cast<int32>(Client.GetDrag()),
		static_cast<int32>(EScenoViewportDrag::Orbit));
	Client.OnMouseMove(FVector2D(930.0, 520.0));
	// 30 px * 0,3 = 9 degres de lacet ; 20 px vers le bas inclinent la camera de -6.
	TestEqual(TEXT("lacet apres glissement"), static_cast<float>(Client.GetCamera().Yaw), 9.0f, 1e-3f);
	TestEqual(TEXT("elevation apres glissement"), static_cast<float>(Client.GetCamera().Pitch), -6.0f, 1e-3f);

	Client.OnMouseButtonUp(0);
	TestFalse(TEXT("geste termine"), Client.IsDragging());
	const double YawAfterRelease = Client.GetCamera().Yaw;
	Client.OnMouseMove(FVector2D(1500.0, 900.0));
	TestEqual(TEXT("sans geste, la camera ne bouge pas"), static_cast<float>(Client.GetCamera().Yaw),
		static_cast<float>(YawAfterRelease), 1e-4f);

	// --- panoramique : bouton milieu ---------------------------------------
	FScenoViewportClient PanClient;
	PanClient.SetViewportSize(FVector2D(1920.0, 1080.0));
	PanClient.SetCamera(Neutral);
	PanClient.OnMouseButtonDown(2, FVector2D(960.0, 540.0));
	TestEqual(TEXT("pan en cours"), static_cast<int32>(PanClient.GetDrag()),
		static_cast<int32>(EScenoViewportDrag::Pan));
	PanClient.OnMouseMove(FVector2D(1060.0, 540.0));
	// 2 * 1200 * tan(25°) / 1080 = 1,0362 cm/px -> 103,62 cm pour 100 px, vers la gauche.
	TestEqual(TEXT("cible deplacee par le pan"), static_cast<float>(PanClient.GetCamera().Target.Y),
		-103.62f, 0.05f);
	PanClient.OnMouseButtonUp(2);

	// --- molette ------------------------------------------------------------
	const double DistanceBefore = Client.GetCamera().Distance;
	Client.OnMouseWheel(120.0);
	TestEqual(TEXT("un cran de molette"), static_cast<float>(Client.GetCamera().Distance),
		static_cast<float>(DistanceBefore / 1.1), 0.05f);
	Client.OnMouseWheel(0.0);
	TestEqual(TEXT("molette nulle ignoree"), static_cast<float>(Client.GetCamera().Distance),
		static_cast<float>(DistanceBefore / 1.1), 0.05f);

	// --- vol libre ----------------------------------------------------------
	FScenoViewportClient FlyClient;
	FlyClient.SetViewportSize(FVector2D(1920.0, 1080.0));
	FlyClient.SetCamera(Neutral);
	TestTrue(TEXT("W pris en compte"), FlyClient.OnKeyDown(TEXT("W")));
	FlyClient.Tick(0.5f);
	TestEqual(TEXT("500 cm en 0,5 s"), static_cast<float>(FlyClient.GetCamera().Target.X), 500.0f, 1e-3f);
	FlyClient.OnKeyUp(TEXT("W"));
	FlyClient.Tick(0.5f);
	TestEqual(TEXT("relacher la touche arrete le vol"), static_cast<float>(FlyClient.GetCamera().Target.X),
		500.0f, 1e-3f);

	TestTrue(TEXT("S pris en compte"), FlyClient.OnKeyDown(TEXT("s")));
	FlyClient.Tick(1.0f);
	TestEqual(TEXT("retour arriere"), static_cast<float>(FlyClient.GetCamera().Target.X), -500.0f, 1e-3f);
	FlyClient.OnKeyUp(TEXT("s"));

	// --- presets clavier ----------------------------------------------------
	FScenoViewportClient PresetClient;
	TestTrue(TEXT("touche 7 traitee"), PresetClient.OnKeyDown(TEXT("NumPadSeven")));
	TestTrue(TEXT("dessus orthographique"), PresetClient.GetCamera().bOrtho);
	TestEqual(TEXT("elevation du preset dessus"), static_cast<float>(PresetClient.GetCamera().Pitch),
		-89.9f, 1e-4f);
	TestTrue(TEXT("touche 1 traitee"), PresetClient.OnKeyDown(TEXT("one")));
	TestEqual(TEXT("preset face : elevation 0"), static_cast<float>(PresetClient.GetCamera().Pitch),
		0.0f, 1e-4f);
	TestFalse(TEXT("touche inconnue ignoree"), PresetClient.OnKeyDown(TEXT("F12")));

	// --- camera hors bornes ramenee ----------------------------------------
	FScenoViewportCamera Broken = ScenoViewport::MakeDefault();
	Broken.Pitch = 300.0;
	Broken.Distance = 0.0;
	FScenoViewportClient Bounded;
	Bounded.SetCamera(Broken);
	TestEqual(TEXT("elevation bornee a la pose"), static_cast<float>(Bounded.GetCamera().Pitch), 89.9f, 1e-4f);
	TestEqual(TEXT("distance bornee a la pose"), static_cast<float>(Bounded.GetCamera().Distance), 10.0f, 1e-4f);

	// --- persistance sans depot --------------------------------------------
	Bounded.SaveCamera();
	TestFalse(TEXT("sans depot, rien a charger"), Bounded.LoadCamera());
	TestEqual(TEXT("camera inchangee"), static_cast<float>(Bounded.GetCamera().Pitch), 89.9f, 1e-4f);

	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Viewport.Scene — donnees de scene (E18) : fixtures et cables.
//
// Couvre GenerateDemoScene, SetFixtures, SetCables et les compteurs associes.
// Le dessin lui-meme (Draw) n'est pas couvert ici : il exige un FViewport et un
// FCanvas, qui ne sont disponibles qu'avec une fenetre reelle.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoViewportSceneTest, "Sceno.Viewport.Scene",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoViewportSceneTest::RunTest(const FString& Parameters)
{
	FScenoViewportClient Client;
	Client.SetViewportSize(FVector2D(1280.0, 720.0));

	// --- Etat initial : aucune donnee de scene ------------------------------
	TestEqual(TEXT("aucune fixture au depart"), Client.GetFixtureCount(), 0);
	TestEqual(TEXT("aucun cable au depart"), Client.GetCableCount(), 0);
	TestEqual(TEXT("aucune fixture dessinee"), Client.GetLastFixtureCount(), 0);
	TestEqual(TEXT("aucun cable dessine"), Client.GetLastCableCount(), 0);

	// --- GenerateDemoScene : 300 fixtures ------------------------------------
	Client.GenerateDemoScene(300, 200.0);
	TestEqual(TEXT("300 fixtures generees"), Client.GetFixtureCount(), 300);
	// Cables : grille 18x17 -> 17*18 (horiz) + 18*17 (vert) = 612, mais borne par FixtureCount.
	TestTrue(TEXT("cables generes"), Client.GetCableCount() > 0);

	// --- SetFixtures : remplacer par un tableau vide -------------------------
	TArray<FScenoViewportFixture> EmptyFixtures;
	Client.SetFixtures(EmptyFixtures);
	TestEqual(TEXT("fixtures videes"), Client.GetFixtureCount(), 0);

	// --- SetFixtures : tableau personnalise ---------------------------------
	TArray<FScenoViewportFixture> CustomFixtures;
	FScenoViewportFixture F1;
	F1.Position = FVector(100.0, 200.0, 0.0);
	F1.Color = FLinearColor::Red;
	F1.SizeCm = 30.0f;
	CustomFixtures.Add(F1);

	FScenoViewportFixture F2;
	F2.Position = FVector(400.0, 500.0, 50.0);
	F2.Color = FLinearColor::Green;
	F2.SizeCm = 15.0f;
	CustomFixtures.Add(F2);

	Client.SetFixtures(CustomFixtures);
	TestEqual(TEXT("2 fixtures personnalisees"), Client.GetFixtureCount(), 2);

	// --- SetCables : tableau personnalise -----------------------------------
	TArray<FScenoViewportCable> CustomCables;
	FScenoViewportCable C1;
	C1.Start = FVector(0.0, 0.0, 0.0);
	C1.End = FVector(100.0, 0.0, 0.0);
	C1.Color = FLinearColor::Blue;
	CustomCables.Add(C1);

	Client.SetCables(CustomCables);
	TestEqual(TEXT("1 cable personnalise"), Client.GetCableCount(), 1);

	// --- SetCables : vide ---------------------------------------------------
	TArray<FScenoViewportCable> EmptyCables;
	Client.SetCables(EmptyCables);
	TestEqual(TEXT("cables vides"), Client.GetCableCount(), 0);

	// --- GenerateDemoScene : petits nombres ---------------------------------
	Client.GenerateDemoScene(1, 100.0);
	TestEqual(TEXT("1 fixture"), Client.GetFixtureCount(), 1);
	TestEqual(TEXT("0 cable pour 1 fixture"), Client.GetCableCount(), 0);

	Client.GenerateDemoScene(4, 100.0);
	TestEqual(TEXT("4 fixtures"), Client.GetFixtureCount(), 4);
	// Grille 2x2 : 2 cables horiz + 2 cables vert = 4.
	TestEqual(TEXT("4 cables pour 4 fixtures"), Client.GetCableCount(), 4);

	Client.GenerateDemoScene(9, 50.0);
	TestEqual(TEXT("9 fixtures"), Client.GetFixtureCount(), 9);
	// Grille 3x3 : 3*2 horiz + 3*2 vert = 12.
	TestEqual(TEXT("12 cables pour 9 fixtures"), Client.GetCableCount(), 12);

	// --- GenerateDemoScene : 0 fixtures -------------------------------------
	Client.GenerateDemoScene(0, 100.0);
	TestEqual(TEXT("0 fixture"), Client.GetFixtureCount(), 0);
	TestEqual(TEXT("0 cable"), Client.GetCableCount(), 0);

	// --- Verifier que Draw ne plante pas avec un canvas null ----------------
	Client.Draw(nullptr, nullptr);
	TestEqual(TEXT("Draw(null,null) sans crash"), Client.GetLastFixtureCount(), 0);

	return true;
}

#endif
