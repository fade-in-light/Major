// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Scene/ScenoViewportModel.h"
#include "Scene/ScenoRoom.h"
#include "Viewport/ScenoViewportClient.h"
#include "Db/ScenoDatabase.h"
#include "Repo/ScenoProjectRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoFixtureRepo.h"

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

// ---------------------------------------------------------------------------
// Sceno.Viewport.Color — E20 : couleur et taille derivees de MetaJson.
//
// Couvre ColorFromString, ParseMetaJson et LoadScene avec MetaJson reel.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoViewportColorTest, "Sceno.Viewport.Color",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoViewportColorTest::RunTest(const FString& Parameters)
{
	// --- ColorFromString : noms courants -------------------------------
	TestTrue(TEXT("white"), FScenoViewportClient::ColorFromString(TEXT("white")).Equals(FLinearColor::White, 1e-4f));
	TestTrue(TEXT("red"), FScenoViewportClient::ColorFromString(TEXT("red")).Equals(FLinearColor::Red, 1e-4f));
	TestTrue(TEXT("green"), FScenoViewportClient::ColorFromString(TEXT("green")).Equals(FLinearColor::Green, 1e-4f));
	TestTrue(TEXT("blue"), FScenoViewportClient::ColorFromString(TEXT("blue")).Equals(FLinearColor::Blue, 1e-4f));
	TestTrue(TEXT("yellow"), FScenoViewportClient::ColorFromString(TEXT("yellow")).Equals(FLinearColor::Yellow, 1e-4f));
	TestTrue(TEXT("black"), FScenoViewportClient::ColorFromString(TEXT("black")).Equals(FLinearColor::Black, 1e-4f));
	TestTrue(TEXT("case-insensitive"), FScenoViewportClient::ColorFromString(TEXT("WHITE")).Equals(FLinearColor::White, 1e-4f));
	TestTrue(TEXT("trim"), FScenoViewportClient::ColorFromString(TEXT("  red  ")).Equals(FLinearColor::Red, 1e-4f));

	// --- ColorFromString : code hex -------------------------------------
	{
		const FLinearColor Hex = FScenoViewportClient::ColorFromString(TEXT("#FF0000"));
		TestTrue(TEXT("hex rouge"), Hex.Equals(FLinearColor::Red, 1e-3f));
	}
	{
		const FLinearColor Hex = FScenoViewportClient::ColorFromString(TEXT("#00FF00"));
		TestTrue(TEXT("hex vert"), Hex.Equals(FLinearColor::Green, 1e-3f));
	}

	// --- ColorFromString : vide -> blanc --------------------------------
	TestTrue(TEXT("vide -> blanc"), FScenoViewportClient::ColorFromString(TEXT("")).Equals(FLinearColor::White, 1e-4f));

	// --- ColorFromString : inconnu -> couleur deterministe (pas blanc) ---
	{
		const FLinearColor Unknown = FScenoViewportClient::ColorFromString(TEXT("type.inconnu"));
		TestFalse(TEXT("inconnu != blanc"), Unknown.Equals(FLinearColor::White, 1e-4f));
		// Determinisme : meme nom -> meme couleur.
		const FLinearColor Again = FScenoViewportClient::ColorFromString(TEXT("type.inconnu"));
		TestTrue(TEXT("deterministe"), Unknown.Equals(Again, 1e-6f));
	}

	// --- ParseMetaJson : vide -------------------------------------------
	{
		FLinearColor C = FLinearColor::Black;
		float S = 999.0f;
		FScenoViewportClient::ParseMetaJson(TEXT(""), C, S);
		TestTrue(TEXT("vide -> blanc"), C.Equals(FLinearColor::White, 1e-4f));
		TestEqual(TEXT("vide -> taille par defaut"), S, 15.0f, 1e-4f);
	}

	// --- ParseMetaJson : JSON invalide ----------------------------------
	{
		FLinearColor C = FLinearColor::Black;
		float S = 999.0f;
		FScenoViewportClient::ParseMetaJson(TEXT("{not json"), C, S);
		TestTrue(TEXT("invalide -> blanc"), C.Equals(FLinearColor::White, 1e-4f));
		TestEqual(TEXT("invalide -> taille par defaut"), S, 15.0f, 1e-4f);
	}

	// --- ParseMetaJson : couleur ----------------------------------------
	{
		FLinearColor C = FLinearColor::Black;
		float S = 0.0f;
		FScenoViewportClient::ParseMetaJson(TEXT("{\"color\":\"red\"}"), C, S);
		TestTrue(TEXT("color red"), C.Equals(FLinearColor::Red, 1e-4f));
		TestEqual(TEXT("taille par defaut si absente"), S, 15.0f, 1e-4f);
	}

	// --- ParseMetaJson : taille via "size" ------------------------------
	{
		FLinearColor C = FLinearColor::Black;
		float S = 0.0f;
		FScenoViewportClient::ParseMetaJson(TEXT("{\"size\":30}"), C, S);
		TestTrue(TEXT("couleur par defaut"), C.Equals(FLinearColor::White, 1e-4f));
		TestEqual(TEXT("size 30"), S, 30.0f, 1e-4f);
	}

	// --- ParseMetaJson : taille via "sizeCm" ----------------------------
	{
		FLinearColor C = FLinearColor::Black;
		float S = 0.0f;
		FScenoViewportClient::ParseMetaJson(TEXT("{\"sizeCm\":45.5}"), C, S);
		TestEqual(TEXT("sizeCm 45.5"), S, 45.5f, 1e-4f);
	}

	// --- ParseMetaJson : taille via "size_cm" ---------------------------
	{
		FLinearColor C = FLinearColor::Black;
		float S = 0.0f;
		FScenoViewportClient::ParseMetaJson(TEXT("{\"size_cm\":12}"), C, S);
		TestEqual(TEXT("size_cm 12"), S, 12.0f, 1e-4f);
	}

	// --- ParseMetaJson : couleur + taille combinees ---------------------
	{
		FLinearColor C = FLinearColor::Black;
		float S = 0.0f;
		FScenoViewportClient::ParseMetaJson(TEXT("{\"color\":\"#0000FF\",\"size\":20}"), C, S);
		TestTrue(TEXT("color blue hex"), C.Equals(FLinearColor::Blue, 1e-3f));
		TestEqual(TEXT("size 20"), S, 20.0f, 1e-4f);
	}

	// --- ParseMetaJson : taille invalide (<=0) ignoree ------------------
	{
		FLinearColor C = FLinearColor::Black;
		float S = 7.0f;
		FScenoViewportClient::ParseMetaJson(TEXT("{\"size\":0}"), C, S);
		// size <= 0 est ignoree : la valeur par defaut (15) est appliquee.
		TestEqual(TEXT("taille 0 ignoree"), S, 15.0f, 1e-4f);
	}

	// --- LoadScene avec MetaJson reel (base) ---------------------------
	{
		const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"), TEXT("ScenoViewportColor"));
		IFileManager::Get().MakeDirectory(*Directory, true);
		const FString DatabasePath = FPaths::Combine(Directory, TEXT("color.db"));
		IFileManager::Get().Delete(*DatabasePath, false, true);

		FScenoDatabase Database;
		FString Error;
		if (!TestTrue(TEXT("base ouverte"), Database.Open(DatabasePath, Error)))
		{
			IFileManager::Get().DeleteDirectory(*Directory, false, true);
			return false;
		}

		FScenoProjectRepo Projects(Database);
		FScenoProject Project;
		Project.Name = TEXT("Projet couleur");
		if (!TestTrue(TEXT("projet cree"), Projects.Create(Project)))
		{
			Database.Close();
			IFileManager::Get().DeleteDirectory(*Directory, false, true);
			return false;
		}

		FScenoLayerRepo Layers(Database);
		FScenoLayer Layer;
		Layer.ProjectId = Project.Id;
		Layer.Name = TEXT("Calque");
		if (!TestTrue(TEXT("calque cree"), Layers.Create(Layer)))
		{
			Database.Close();
			IFileManager::Get().DeleteDirectory(*Directory, false, true);
			return false;
		}

		FScenoFixtureTypeRow Type;
		Type.Id = TEXT("type.color");
		Type.Name = TEXT("Fixture couleur");
		Type.Manufacturer = TEXT("Sceno");
		Type.Footprint = 16;
		FScenoFixtureRepo Fixtures(Database);
		if (!TestTrue(TEXT("type cree"), Fixtures.UpsertType(Type)))
		{
			Database.Close();
			IFileManager::Get().DeleteDirectory(*Directory, false, true);
			return false;
		}

		FScenoFixture Fx;
		Fx.ProjectId = Project.Id;
		Fx.LayerId = Layer.Id;
		Fx.TypeId = TEXT("type.color");
		Fx.DmxMode = TEXT("Basic");
		Fx.Universe = 1;
		Fx.Address = 1;
		Fx.Location = FVector(100.0, 200.0, 0.0);
		Fx.MetaJson = TEXT("{\"color\":\"green\",\"size\":25}");
		if (!TestTrue(TEXT("fixture ecrite"), Fixtures.Insert(Fx)))
		{
			Database.Close();
			IFileManager::Get().DeleteDirectory(*Directory, false, true);
			return false;
		}

		// Fixture sans MetaJson : couleur derivee du TypeId.
		FScenoFixture Fx2;
		Fx2.ProjectId = Project.Id;
		Fx2.LayerId = Layer.Id;
		Fx2.TypeId = TEXT("type.color");
		Fx2.DmxMode = TEXT("Basic");
		Fx2.Universe = 1;
		Fx2.Address = 2;
		Fx2.Location = FVector(300.0, 400.0, 0.0);
		Fx2.MetaJson = TEXT("");
		if (!TestTrue(TEXT("fixture 2 ecrite"), Fixtures.Insert(Fx2)))
		{
			Database.Close();
			IFileManager::Get().DeleteDirectory(*Directory, false, true);
			return false;
		}

		FScenoViewportClient Client;
		Client.SetViewportSize(FVector2D(1280.0, 720.0));
		Client.SetDatabase(&Database, Project.Id, nullptr);

		TestEqual(TEXT("2 fixtures chargees"), Client.GetFixtureCount(), 2);

		const TArray<FScenoViewportFixture>& Loaded = Client.GetFixtures();
		// Fixture 0 : MetaJson avec color green et size 25.
		TestTrue(TEXT("fixture 0 couleur verte"), Loaded[0].Color.Equals(FLinearColor::Green, 1e-4f));
		TestEqual(TEXT("fixture 0 taille 25"), Loaded[0].SizeCm, 25.0f, 1e-4f);
		// Fixture 1 : MetaJson vide -> couleur derivee du TypeId (deterministe), taille par defaut.
		TestEqual(TEXT("fixture 1 taille par defaut"), Loaded[1].SizeCm, 15.0f, 1e-4f);
		TestFalse(TEXT("fixture 1 couleur != blanc (derivee du TypeId)"),
			Loaded[1].Color.Equals(FLinearColor::White, 1e-4f));

		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
	}

	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Viewport.UndoRedo — T1 : historique des actions d'edition.
//
// Chaque commande est rejouee contre la base : l'annulation et le retablissement
// doivent laisser la scene exactement dans l'etat attendu.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoViewportUndoRedoTest, "Sceno.Viewport.UndoRedo",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoViewportUndoRedoTest::RunTest(const FString& Parameters)
{
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"),
		TEXT("ScenoViewportUndoRedo"));
	IFileManager::Get().MakeDirectory(*Directory, true);
	const FString DatabasePath = FPaths::Combine(Directory, TEXT("undo.db"));
	IFileManager::Get().Delete(*DatabasePath, false, true);

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(DatabasePath, Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoProjectRepo Projects(Database);
	FScenoProject Project;
	Project.Name = TEXT("Projet undo");
	if (!TestTrue(TEXT("projet cree"), Projects.Create(Project)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoLayerRepo Layers(Database);
	FScenoLayer Layer;
	Layer.ProjectId = Project.Id;
	Layer.Name = TEXT("Calque undo");
	if (!TestTrue(TEXT("calque cree"), Layers.Create(Layer)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoFixtureTypeRow Type;
	Type.Id = TEXT("type.undo");
	Type.Name = TEXT("Fixture undo");
	Type.Manufacturer = TEXT("Sceno");
	Type.Footprint = 16;
	FScenoFixtureRepo Fixtures(Database);
	if (!TestTrue(TEXT("type cree"), Fixtures.UpsertType(Type)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoViewportClient Client;
	Client.SetViewportSize(FVector2D(1280.0, 720.0));
	Client.SetDatabase(&Database, Project.Id, nullptr);
	Client.SetPlacementTypeId(TEXT("type.undo"));

	TestFalse(TEXT("historique vide au depart"), Client.CanUndo());
	TestFalse(TEXT("pas de redo au depart"), Client.CanRedo());

	// --- placement / undo / redo --------------------------------------------
	TestTrue(TEXT("fixture placee"), Client.PlaceFixture(FVector(100.0, 100.0, 0.0)));
	TestEqual(TEXT("une fixture apres placement"), Client.GetFixtureCount(), 1);
	TestTrue(TEXT("placement annulable"), Client.CanUndo());
	TestTrue(TEXT("undo placement"), Client.Undo());
	TestEqual(TEXT("plus de fixture apres undo"), Client.GetFixtureCount(), 0);
	TestEqual(TEXT("undo deplace vers redo"), Client.GetRedoCount(), 1);
	TestFalse(TEXT("plus rien a annuler"), Client.CanUndo());
	TestTrue(TEXT("redo placement"), Client.Redo());
	TestEqual(TEXT("fixture restauree"), Client.GetFixtureCount(), 1);
	TestFalse(TEXT("redo consomme"), Client.CanRedo());

	// --- rotation / undo / redo ---------------------------------------------
	Client.SelectFixture(0);
	const double YawBefore = Client.GetFixtures()[0].Rotation.Yaw;
	TestTrue(TEXT("rotation appliquee"), Client.RotateSelected(15.0f));
	TestEqual(TEXT("rotation visible"), Client.GetFixtures()[0].Rotation.Yaw, YawBefore + 15.0, 1e-3);
	TestTrue(TEXT("undo rotation"), Client.Undo());
	TestEqual(TEXT("rotation annulee"), Client.GetFixtures()[0].Rotation.Yaw, YawBefore, 1e-3);
	TestTrue(TEXT("redo rotation"), Client.Redo());
	TestEqual(TEXT("rotation retablie"), Client.GetFixtures()[0].Rotation.Yaw, YawBefore + 15.0, 1e-3);

	// --- deplacement / undo / redo ------------------------------------------
	Client.SelectFixture(0);
	const FVector LocationBefore = Client.GetFixtures()[0].Position;
	TestTrue(TEXT("deplacement applique"), Client.MoveSelected(FVector(100.0, 0.0, 0.0)));
	TestEqual(TEXT("X deplace"), Client.GetFixtures()[0].Position.X, LocationBefore.X + 100.0, 1e-3);
	TestTrue(TEXT("undo deplacement"), Client.Undo());
	TestEqual(TEXT("X annule"), Client.GetFixtures()[0].Position.X, LocationBefore.X, 1e-3);
	TestTrue(TEXT("redo deplacement"), Client.Redo());
	TestEqual(TEXT("X retabli"), Client.GetFixtures()[0].Position.X, LocationBefore.X + 100.0, 1e-3);

	// --- duplication / undo / redo ------------------------------------------
	Client.SelectFixture(0);
	TestTrue(TEXT("duplication"), Client.DuplicateSelected());
	TestEqual(TEXT("deux fixtures"), Client.GetFixtureCount(), 2);
	TestTrue(TEXT("undo duplication"), Client.Undo());
	TestEqual(TEXT("une fixture apres undo"), Client.GetFixtureCount(), 1);
	TestTrue(TEXT("redo duplication"), Client.Redo());
	TestEqual(TEXT("deux fixtures apres redo"), Client.GetFixtureCount(), 2);

	// --- suppression / undo / redo ------------------------------------------
	Client.SelectFixture(0);
	TestTrue(TEXT("suppression"), Client.DeleteSelected());
	TestEqual(TEXT("une fixture apres suppression"), Client.GetFixtureCount(), 1);
	TestTrue(TEXT("undo suppression"), Client.Undo());
	TestEqual(TEXT("fixture restauree apres undo"), Client.GetFixtureCount(), 2);
	TestTrue(TEXT("redo suppression"), Client.Redo());
	TestEqual(TEXT("fixture resupprimee apres redo"), Client.GetFixtureCount(), 1);

	// --- une nouvelle action apres undo efface le redo ---------------------
	TestTrue(TEXT("undo avant nouvelle action"), Client.Undo());
	TestTrue(TEXT("redo disponible"), Client.CanRedo());
	TestTrue(TEXT("nouvelle fixture"), Client.PlaceFixture(FVector(300.0, 300.0, 0.0)));
	TestFalse(TEXT("redo efface par une nouvelle action"), Client.CanRedo());

	Database.Close();
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Viewport.MoveShortcut — Maj + W/Z/S/A/Q/D deplace la selection.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoViewportMoveShortcutTest, "Sceno.Viewport.MoveShortcut",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoViewportMoveShortcutTest::RunTest(const FString& Parameters)
{
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"),
		TEXT("ScenoViewportMoveShortcut"));
	IFileManager::Get().MakeDirectory(*Directory, true);
	const FString DatabasePath = FPaths::Combine(Directory, TEXT("shortcut.db"));
	IFileManager::Get().Delete(*DatabasePath, false, true);

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(DatabasePath, Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoProjectRepo Projects(Database);
	FScenoProject Project;
	Project.Name = TEXT("Projet raccourci");
	if (!TestTrue(TEXT("projet cree"), Projects.Create(Project)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoFixtureTypeRow Type;
	Type.Id = TEXT("type.shortcut");
	Type.Name = TEXT("Fixture raccourci");
	Type.Manufacturer = TEXT("Sceno");
	Type.Footprint = 16;
	FScenoFixtureRepo Fixtures(Database);
	if (!TestTrue(TEXT("type cree"), Fixtures.UpsertType(Type)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoViewportClient Client;
	Client.SetViewportSize(FVector2D(1280.0, 720.0));
	Client.SetDatabase(&Database, Project.Id, nullptr);
	Client.SetCamera(ScenoViewport::MakeDefault());
	Client.SetPlacementTypeId(TEXT("type.shortcut"));
	TestTrue(TEXT("fixture placee"), Client.PlaceFixture(FVector(100.0, 100.0, 0.0)));
	Client.SelectFixture(0);

	const FVector Start = Client.GetFixtures()[0].Position;
	TestTrue(TEXT("D deplace a droite"), Client.MoveSelectedByKey(TEXT("d"), 10.0f));
	TestEqual(TEXT("D change Y"), Client.GetFixtures()[0].Position.Y, Start.Y + 10.0, 1e-3);
	TestEqual(TEXT("D ne change pas X"), Client.GetFixtures()[0].Position.X, Start.X, 1e-3);
	TestTrue(TEXT("undo du raccourci"), Client.Undo());
	TestEqual(TEXT("undo restaure la position"), Client.GetFixtures()[0].Position.Y, Start.Y, 1e-3);
	TestTrue(TEXT("redo du raccourci"), Client.Redo());
	TestEqual(TEXT("redo reapplique la position"), Client.GetFixtures()[0].Position.Y,
		Start.Y + 10.0, 1e-3);

	TestTrue(TEXT("Z avance (AZERTY)"), Client.MoveSelectedByKey(TEXT("z"), 10.0f));
	TestEqual(TEXT("Z change X"), Client.GetFixtures()[0].Position.X, Start.X + 10.0, 1e-3);
	TestTrue(TEXT("Q va a gauche (AZERTY)"), Client.MoveSelectedByKey(TEXT("q"), 10.0f));
	TestEqual(TEXT("Q revient en Y"), Client.GetFixtures()[0].Position.Y, Start.Y, 1e-3);
	TestFalse(TEXT("touche sans deplacement ignoree"), Client.MoveSelectedByKey(TEXT("x"), 10.0f));

	Database.Close();
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Viewport.Snap — T2 : grille, fixtures et guides d'alignement.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoViewportSnapTest, "Sceno.Viewport.Snap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoViewportSnapTest::RunTest(const FString& Parameters)
{
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"),
		TEXT("ScenoViewportSnap"));
	IFileManager::Get().MakeDirectory(*Directory, true);
	const FString DatabasePath = FPaths::Combine(Directory, TEXT("snap.db"));
	IFileManager::Get().Delete(*DatabasePath, false, true);

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(DatabasePath, Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoProjectRepo Projects(Database);
	FScenoProject Project;
	Project.Name = TEXT("Projet snap");
	if (!TestTrue(TEXT("projet cree"), Projects.Create(Project)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoFixtureTypeRow Type;
	Type.Id = TEXT("type.snap");
	Type.Name = TEXT("Fixture snap");
	Type.Manufacturer = TEXT("Sceno");
	Type.Footprint = 16;
	FScenoFixtureRepo Fixtures(Database);
	if (!TestTrue(TEXT("type cree"), Fixtures.UpsertType(Type)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoViewportClient Client;
	Client.SetViewportSize(FVector2D(1280.0, 720.0));
	Client.SetDatabase(&Database, Project.Id, nullptr);
	Client.SetCamera(ScenoViewport::MakeDefault());
	Client.SetPlacementTypeId(TEXT("type.snap"));
	Client.SetGridSnapStepCm(50.0f);
	Client.SetSnapToleranceCm(30.0f);

	TestTrue(TEXT("grille visible par defaut"), Client.IsGridVisible());
	Client.SetGridVisible(false);
	TestFalse(TEXT("grille masquable"), Client.IsGridVisible());
	Client.SetGridVisible(true);
	TestEqual(TEXT("pas de snap impose"), Client.GetEffectiveGridStepCm(), 50.0f, 1e-4f);

	TestTrue(TEXT("fixture 1 placee"), Client.PlaceFixture(FVector(200.0, 200.0, 0.0)));
	TestTrue(TEXT("fixture 2 placee"), Client.PlaceFixture(FVector(400.0, 400.0, 0.0)));
	TestEqual(TEXT("deux fixtures"), Client.GetFixtureCount(), 2);

	// --- snap grille -------------------------------------------------------
	FScenoSnapResult GridSnap = Client.SnapPosition(FVector(123.0, 47.0, 0.0));
	TestTrue(TEXT("grille appliquee"), GridSnap.bGridSnapped);
	TestEqual(TEXT("X arrondi au pas 50"), GridSnap.Position.X, 100.0, 1e-4);
	TestEqual(TEXT("Y arrondi au pas 50"), GridSnap.Position.Y, 50.0, 1e-4);
	TestFalse(TEXT("pas de snap fixture"), GridSnap.bFixtureSnapped);
	TestEqual(TEXT("aucun guide"), GridSnap.Guides.Num(), 0);

	// --- snap fixture et guides --------------------------------------------
	FScenoSnapResult FixtureSnap = Client.SnapPosition(FVector(210.0, 190.0, 0.0));
	TestTrue(TEXT("fixture alignee"), FixtureSnap.bFixtureSnapped);
	TestEqual(TEXT("X aligne sur la fixture"), FixtureSnap.Position.X, 200.0, 1e-4);
	TestEqual(TEXT("Y aligne sur la fixture"), FixtureSnap.Position.Y, 200.0, 1e-4);
	TestEqual(TEXT("deux guides"), FixtureSnap.Guides.Num(), 2);

	FScenoSnapResult Ignored = Client.SnapPosition(FVector(210.0, 190.0, 0.0), 0);
	TestFalse(TEXT("fixture ignoree"), Ignored.bFixtureSnapped);
	TestEqual(TEXT("aucun guide si ignoree"), Ignored.Guides.Num(), 0);

	// --- desactivation ------------------------------------------------------
	Client.SetSnapToFixtures(false);
	FScenoSnapResult NoFixtureSnap = Client.SnapPosition(FVector(210.0, 190.0, 0.0));
	TestFalse(TEXT("snap fixture desactive"), NoFixtureSnap.bFixtureSnapped);
	Client.SetSnapEnabled(false);
	FScenoSnapResult Disabled = Client.SnapPosition(FVector(123.0, 47.0, 0.0));
	TestFalse(TEXT("snap desactive"), Disabled.bGridSnapped);
	TestEqual(TEXT("position inchangee"), Disabled.Position.X, 123.0, 1e-4);
	Client.SetSnapEnabled(true);
	Client.SetSnapToFixtures(true);

	// --- placement snappe ---------------------------------------------------
	TestTrue(TEXT("placement snappe"), Client.PlaceFixture(FVector(123.0, 47.0, 0.0)));
	TestEqual(TEXT("trois fixtures"), Client.GetFixtureCount(), 3);
	bool bFoundSnapped = false;
	for (const FScenoViewportFixture& Placed : Client.GetFixtures())
	{
		if (Placed.Position.Equals(FVector(100.0, 50.0, 0.0), 0.001))
		{
			bFoundSnapped = true;
		}
	}
	TestTrue(TEXT("fixture posee sur la grille"), bFoundSnapped);

	// Un placement proche d'une fixture existante produit des guides.
	TestTrue(TEXT("placement aligne"), Client.PlaceFixture(FVector(120.0, 60.0, 0.0)));
	TestTrue(TEXT("guides affiches"), Client.GetSnapGuides().Num() >= 1);
	Client.ClearSnapGuides();
	TestEqual(TEXT("guides effaces"), Client.GetSnapGuides().Num(), 0);

	// --- deplacement snappe ------------------------------------------------
	int32 MoveIndex = -1;
	for (int32 Index = 0; Index < Client.GetFixtures().Num(); ++Index)
	{
		if (Client.GetFixtures()[Index].Position.Equals(FVector(200.0, 200.0, 0.0), 0.001))
		{
			MoveIndex = Index;
			break;
		}
	}
	TestTrue(TEXT("fixture a deplacer trouvee"), MoveIndex >= 0);
	if (MoveIndex >= 0)
	{
		Client.SelectFixture(MoveIndex);
		TestTrue(TEXT("deplacement snappe"), Client.MoveSelected(FVector(30.0, 0.0, 0.0)));
		const FScenoViewportFixture& Moved = Client.GetFixtures()[Client.GetSelectedFixtureIndex()];
		TestEqual(TEXT("X deplace au pas 50"), Moved.Position.X, 250.0, 1e-4);
		TestEqual(TEXT("Y inchange"), Moved.Position.Y, 200.0, 1e-4);
	}

	Database.Close();
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Viewport.Metadata — la fiche technique du type alimente l'inspecteur.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoViewportMetadataTest, "Sceno.Viewport.Metadata",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoViewportMetadataTest::RunTest(const FString& Parameters)
{
	const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests") /
		FString::Printf(TEXT("viewport-metadata-%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
	IFileManager::Get().MakeDirectory(*Directory, true);

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("metadata.db"), Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoProjectRepo Projects(Database);
	FScenoProject Project;
	Project.Name = TEXT("Projet metadonnees");
	if (!TestTrue(TEXT("projet cree"), Projects.Create(Project)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoLayerRepo Layers(Database);
	FScenoLayer Layer;
	Layer.ProjectId = Project.Id;
	Layer.Name = TEXT("Parc");
	if (!TestTrue(TEXT("calque cree"), Layers.Create(Layer)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoFixtureRepo Fixtures(Database);
	FScenoFixtureTypeRow Type;
	Type.Id = TEXT("type.metadata");
	Type.Name = TEXT("Profile 250");
	Type.Manufacturer = TEXT("Sceno");
	Type.Category = TEXT("Profile");
	Type.Footprint = 18;
	Type.WidthCm = 32.0;
	Type.HeightCm = 61.0;
	Type.DepthCm = 28.0;
	Type.WeightKg = 14.2;
	Type.PowerWatts = 250.0;
	Type.Connectors = TEXT("PowerCON, XLR5");
	if (!TestTrue(TEXT("type cree"), Fixtures.UpsertType(Type)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoFixture Fixture;
	Fixture.ProjectId = Project.Id;
	Fixture.LayerId = Layer.Id;
	Fixture.TypeId = Type.Id;
	Fixture.DmxMode = TEXT("Basic");
	Fixture.Universe = 2;
	Fixture.Address = 101;
	if (!TestTrue(TEXT("fixture creee"), Fixtures.Insert(Fixture)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoViewportClient Client;
	Client.SetViewportSize(FVector2D(1280.0, 720.0));
	Client.SetDatabase(&Database, Project.Id, nullptr);

	TestEqual(TEXT("un type charge"), Client.GetFixtureTypes().Num(), 1);
	const FScenoFixtureTypeRow* LoadedType = Client.GetFixtureTypes().Num() > 0
		? &Client.GetFixtureTypes()[0] : nullptr;
	if (LoadedType != nullptr)
	{
		TestEqual(TEXT("categorie chargee"), LoadedType->Category, FString(TEXT("Profile")));
		TestTrue(TEXT("largeur chargee"), FMath::IsNearlyEqual(LoadedType->WidthCm, 32.0, 1.e-4));
		TestTrue(TEXT("poids charge"), FMath::IsNearlyEqual(LoadedType->WeightKg, 14.2, 1.e-4));
		TestTrue(TEXT("puissance chargee"), FMath::IsNearlyEqual(LoadedType->PowerWatts, 250.0, 1.e-4));
		TestEqual(TEXT("connecteurs charges"), LoadedType->Connectors, FString(TEXT("PowerCON, XLR5")));
	}

	TestEqual(TEXT("une fixture chargee"), Client.GetFixtureCount(), 1);
	if (Client.GetFixtureCount() > 0)
	{
		const FScenoViewportFixture& LoadedFixture = Client.GetFixtures()[0];
		TestEqual(TEXT("univers charge"), LoadedFixture.Universe, 2);
		TestEqual(TEXT("adresse chargee"), LoadedFixture.Address, 101);
		TestEqual(TEXT("mode DMX charge"), LoadedFixture.DmxMode, FString(TEXT("Basic")));
		// T7 : le volume 3D reprend les dimensions et le nom du type.
		TestEqual(TEXT("largeur du volume"), static_cast<float>(LoadedFixture.WidthCm), 32.0f, 1e-3f);
		TestEqual(TEXT("profondeur du volume"), static_cast<float>(LoadedFixture.DepthCm), 28.0f, 1e-3f);
		TestEqual(TEXT("hauteur du volume"), static_cast<float>(LoadedFixture.HeightCm), 61.0f, 1e-3f);
		TestEqual(TEXT("etiquette du volume"), LoadedFixture.Label, FString(TEXT("Profile 250")));
	}

	TestFalse(TEXT("aucune fiche sans selection"), Client.GetSelectedFixtureType(Type));
	Client.SelectFixture(0);
	FScenoFixtureTypeRow SelectedType;
	if (TestTrue(TEXT("fiche de la selection"), Client.GetSelectedFixtureType(SelectedType)))
	{
		TestEqual(TEXT("type de la selection"), SelectedType.Id, FString(TEXT("type.metadata")));
		TestTrue(TEXT("puissance de la selection"),
			FMath::IsNearlyEqual(SelectedType.PowerWatts, 250.0, 1.e-4));
	}

	// Une modification de la fiche est relue par le viewport au rechargement.
	FScenoFixtureTypeRow Updated = Type;
	Updated.PowerWatts = 320.0;
	Updated.Category = TEXT("Profile LED");
	TestTrue(TEXT("fiche mise a jour"), Fixtures.UpsertType(Updated));
	Client.LoadFixtureTypes();
	FScenoFixtureTypeRow Reloaded;
	if (TestTrue(TEXT("fiche rechargee"), Client.FindFixtureType(Type.Id, Reloaded)))
	{
		TestTrue(TEXT("puissance rechargee"), FMath::IsNearlyEqual(Reloaded.PowerWatts, 320.0, 1.e-4));
		TestEqual(TEXT("categorie rechargee"), Reloaded.Category, FString(TEXT("Profile LED")));
	}

	Database.Close();
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Viewport.Cabling — creation/suppression de cable, longueur et DMX (T4).
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoViewportCablingTest, "Sceno.Viewport.Cabling",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoViewportCablingTest::RunTest(const FString& Parameters)
{
	const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests") /
		FString::Printf(TEXT("viewport-cabling-%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
	IFileManager::Get().MakeDirectory(*Directory, true);

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("cabling.db"), Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoProjectRepo Projects(Database);
	FScenoProject Project;
	Project.Name = TEXT("Projet cablage");
	if (!TestTrue(TEXT("projet cree"), Projects.Create(Project)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoLayerRepo Layers(Database);
	FScenoLayer Layer;
	Layer.ProjectId = Project.Id;
	Layer.Name = TEXT("Parc");
	if (!TestTrue(TEXT("calque cree"), Layers.Create(Layer)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoFixtureRepo Fixtures(Database);
	FScenoFixtureTypeRow Type;
	Type.Id = TEXT("type.cabling");
	Type.Name = TEXT("PAR cablage");
	Type.Manufacturer = TEXT("Sceno");
	Type.Footprint = 16;
	if (!TestTrue(TEXT("type cree"), Fixtures.UpsertType(Type)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	auto AddFixture = [&](const FVector& Location, int32 Address) -> bool
	{
		FScenoFixture Fixture;
		Fixture.ProjectId = Project.Id;
		Fixture.LayerId = Layer.Id;
		Fixture.TypeId = Type.Id;
		Fixture.DmxMode = TEXT("Basic");
		Fixture.Universe = 1;
		Fixture.Address = Address;
		Fixture.Location = Location;
		return Fixtures.Insert(Fixture);
	};

	TestTrue(TEXT("fixture A"), AddFixture(FVector(0.0, 0.0, 0.0), 1));
	TestTrue(TEXT("fixture B"), AddFixture(FVector(300.0, 400.0, 0.0), 8));

	FScenoViewportClient Client;
	Client.SetViewportSize(FVector2D(1280.0, 720.0));
	Client.SetDatabase(&Database, Project.Id, nullptr);
	TestEqual(TEXT("deux fixtures chargees"), Client.GetFixtureCount(), 2);

	// Les deux blocs de 16 canaux se chevauchent (1..16 et 8..23).
	TestEqual(TEXT("deux fixtures en conflit"), Client.GetDmxConflicts().Num(), 2);

	// --- cable : longueur mesuree ------------------------------------------
	TestTrue(TEXT("cable cree"), Client.CreateCableBetween(0, 1, TEXT("XLR5"), Error));
	TestEqual(TEXT("un cable"), Client.GetCableCount(), 1);
	if (Client.GetCableCount() == 1)
	{
		TestEqual(TEXT("connecteur"), Client.GetCables()[0].Connector, FString(TEXT("XLR5")));
		TestTrue(TEXT("longueur 3-4-5 = 5 m"),
			FMath::IsNearlyEqual(Client.GetCables()[0].LengthM, 5.0, 1.e-4));
		TestFalse(TEXT("cable selectionne"), Client.GetSelectedCableId().IsEmpty());
	}
	TestFalse(TEXT("doublon refuse"), Client.CreateCableBetween(0, 1, TEXT("XLR5"), Error));
	TestTrue(TEXT("cable supprime"), Client.DeleteSelectedCable());
	TestEqual(TEXT("plus de cable"), Client.GetCableCount(), 0);

	// --- mode cable ---------------------------------------------------------
	Client.SelectFixture(0);
	TestTrue(TEXT("mode cable demarre"), Client.BeginCableFromSelected());
	TestTrue(TEXT("mode cable actif"), Client.IsCableMode());
	TestFalse(TEXT("extremite de depart posee"), Client.GetPendingCableFromId().IsEmpty());
	Client.CancelCable();
	TestFalse(TEXT("mode cable annule"), Client.IsCableMode());

	// --- adressage et conflits ---------------------------------------------
	Client.SelectFixture(1);
	TestTrue(TEXT("adresse deplacee hors conflit"), Client.SetSelectedDmx(1, 20, Error));
	TestEqual(TEXT("plus de conflit"), Client.GetDmxConflicts().Num(), 0);
	TestTrue(TEXT("adresse deplacee en conflit"), Client.SetSelectedDmx(1, 9, Error));
	TestEqual(TEXT("conflit detecte"), Client.GetDmxConflicts().Num(), 2);
	TestFalse(TEXT("auto patch refuse un patch en conflit"), Client.AutoPatchDmx(Error));
	TestTrue(TEXT("raison du refus"), Error.Contains(TEXT("conflit")));

	TestTrue(TEXT("conflit resolu"), Client.SetSelectedDmx(1, 100, Error));
	TestTrue(TEXT("auto patch applique"), Client.AutoPatchDmx(Error));
	TestEqual(TEXT("patch coherent"), Client.GetDmxConflicts().Num(), 0);
	bool bFoundFirst = false;
	bool bFoundSecond = false;
	for (const FScenoViewportFixture& Fixture : Client.GetFixtures())
	{
		bFoundFirst |= Fixture.Address == 1;
		bFoundSecond |= Fixture.Address == 17;
	}
	TestTrue(TEXT("premiere adresse compacte"), bFoundFirst);
	TestTrue(TEXT("seconde adresse compacte"), bFoundSecond);

	Database.Close();
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Viewport.Room — la salle active est poussee sans base et peut etre retiree.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoViewportRoomTest, "Sceno.Viewport.Room",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoViewportRoomTest::RunTest(const FString& Parameters)
{
	FScenoViewportClient Client;
	TestFalse(TEXT("aucune salle au depart"), Client.HasRoom());
	TestFalse(TEXT("pas d'obstacle dessine"), Client.GetLastRoomObstacleCount() > 0);

	FScenoRoom Room;
	TestTrue(TEXT("modele trouve"), ScenoRoomLibrary::FindTemplate(TEXT("blackbox-12x8"), Room));
	Client.SetRoom(Room);
	TestTrue(TEXT("salle active"), Client.HasRoom());
	TestEqual(TEXT("nom de salle"), Client.GetRoom().Name, Room.Name);
	TestEqual(TEXT("obstacles de salle"), Client.GetRoom().Obstacles.Num(), Room.Obstacles.Num());
	TestTrue(TEXT("salle visible par defaut"), Client.IsRoomVisible());

	Client.SetRoomVisible(false);
	TestFalse(TEXT("salle masquee"), Client.IsRoomVisible());
	Client.SetRoomVisible(true);
	Client.ClearRoom();
	TestFalse(TEXT("salle retiree"), Client.HasRoom());
	TestEqual(TEXT("compteur remis a zero"), Client.GetLastRoomObstacleCount(), 0);

	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Viewport.RoomLimits — T9 : placement, deplacement et duplication refuses
// hors de l'emprise de la salle active.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoViewportRoomLimitsTest, "Sceno.Viewport.RoomLimits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoViewportRoomLimitsTest::RunTest(const FString& Parameters)
{
	const FString Directory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"),
		TEXT("ScenoViewportRoomLimits"));
	IFileManager::Get().MakeDirectory(*Directory, true);
	const FString DatabasePath = FPaths::Combine(Directory, TEXT("room_limits.db"));
	IFileManager::Get().Delete(*DatabasePath, false, true);

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(DatabasePath, Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoProjectRepo Projects(Database);
	FScenoProject Project;
	Project.Name = TEXT("Projet limites salle");
	if (!TestTrue(TEXT("projet cree"), Projects.Create(Project)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoLayerRepo Layers(Database);
	FScenoLayer Layer;
	Layer.ProjectId = Project.Id;
	Layer.Name = TEXT("Calque");
	if (!TestTrue(TEXT("calque cree"), Layers.Create(Layer)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoFixtureTypeRow Type;
	Type.Id = TEXT("type.room.limits");
	Type.Name = TEXT("Fixture limites");
	Type.Manufacturer = TEXT("Sceno");
	Type.Footprint = 16;
	FScenoFixtureRepo Fixtures(Database);
	if (!TestTrue(TEXT("type cree"), Fixtures.UpsertType(Type)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoRoom Room;
	TestTrue(TEXT("salle trouvee"), ScenoRoomLibrary::FindTemplate(TEXT("blackbox-12x8"), Room));

	FScenoViewportClient Client;
	Client.SetViewportSize(FVector2D(1280.0, 720.0));
	Client.SetDatabase(&Database, Project.Id, nullptr);
	Client.SetRoom(Room);
	Client.SetPlacementTypeId(TEXT("type.room.limits"));
	Client.SetSnapEnabled(false);

	auto CountFixtures = [&Fixtures, &Project]()
	{
		TArray<FScenoFixture> All;
		return Fixtures.ListByProject(Project.Id, All);
	};
	TestTrue(TEXT("salle active"), Client.HasRoom());
	TestTrue(TEXT("largeur active"), FMath::IsNearlyEqual(Client.GetRoom().WidthCm, 1200.0, 0.1));

	// Placement interieur accepte.
	TestTrue(TEXT("placement interieur accepte"), Client.PlaceFixture(FVector(0.0, 0.0, 0.0)));
	TestEqual(TEXT("une fixture apres placement"), CountFixtures(), 1);
	// Placement exterieur refuse : 700 cm > demi-largeur 600 cm.
	TestFalse(TEXT("placement exterieur refuse"), Client.PlaceFixture(FVector(700.0, 0.0, 0.0)));
	TestTrue(TEXT("message de placement"), Client.GetLastActionMessage().Contains(TEXT("hors")));
	TestEqual(TEXT("toujours une fixture apres refus"), CountFixtures(), 1);

	// Fixture pres du bord : +50 cm la ferait sortir.
	TestTrue(TEXT("seconde fixture interieure"), Client.PlaceFixture(FVector(580.0, 0.0, 0.0)));
	TestEqual(TEXT("deux fixtures"), CountFixtures(), 2);
	int32 BorderIndex = -1;
	for (int32 Index = 0; Index < Client.GetFixtures().Num(); ++Index)
	{
		if (FMath::IsNearlyEqual(Client.GetFixtures()[Index].Position.X, 580.0, 0.1))
		{
			BorderIndex = Index;
			break;
		}
	}
	TestTrue(TEXT("fixture de bord trouvee"), BorderIndex >= 0);
	if (BorderIndex >= 0)
	{
		Client.SelectFixture(BorderIndex);
	}

	// Duplication refusee depuis le bord : +50 cm depasserait la demi-largeur.
	TestFalse(TEXT("duplication exterieure refusee"), Client.DuplicateSelected());
	TestTrue(TEXT("message de duplication"), Client.GetLastActionMessage().Contains(TEXT("hors")));
	TestEqual(TEXT("aucune fixture ajoutee par duplication"), CountFixtures(), 2);

	// Deplacement interieur accepte, puis depassement refuse et position inchangee.
	TestTrue(TEXT("deplacement interieur accepte"), Client.MoveSelected(FVector(-100.0, 0.0, 0.0)));
	TestFalse(TEXT("deplacement exterieur refuse"), Client.MoveSelected(FVector(200.0, 0.0, 0.0)));
	TestTrue(TEXT("message de deplacement"), Client.GetLastActionMessage().Contains(TEXT("hors")));
	TestTrue(TEXT("position conservee"), Client.GetFixtures().IsValidIndex(BorderIndex)
		&& FMath::IsNearlyEqual(Client.GetFixtures()[BorderIndex].Position.X, 480.0, 0.1));

	Database.Close();
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

#endif
