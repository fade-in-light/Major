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

#endif
