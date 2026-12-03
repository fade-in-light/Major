// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "Repo/ScenoProjectRepo.h"
#include "Repo/ScenoViewportCameraRepo.h"
#include "Scene/ScenoViewportModel.h"
#include "Scene/ScenoViewportGrid.h"

namespace
{
	FString MakeViewportTestDirectory()
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests/Viewport") /
			FString::Printf(TEXT("view-%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return FPaths::ConvertRelativePathToFull(Directory);
	}
}

// ---------------------------------------------------------------------------
// Sceno.Viewport.Navigation — orbite, pan, zoom, vol, presets, grille.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoViewportNavigationTest, "Sceno.Viewport.Navigation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoViewportNavigationTest::RunTest(const FString& Parameters)
{
	// --- lacet normalise ----------------------------------------------------
	TestEqual(TEXT("370 -> 10"), static_cast<float>(ScenoViewport::NormalizeYaw(370.0)), 10.0f, 1e-4f);
	TestEqual(TEXT("-10 -> 350"), static_cast<float>(ScenoViewport::NormalizeYaw(-10.0)), 350.0f, 1e-4f);
	TestEqual(TEXT("0 reste 0"), static_cast<float>(ScenoViewport::NormalizeYaw(0.0)), 0.0f, 1e-4f);

	// --- camera par defaut --------------------------------------------------
	const FScenoViewportCamera Default = ScenoViewport::MakeDefault();
	TestEqual(TEXT("distance par defaut"), static_cast<float>(Default.Distance), 1200.0f, 1e-4f);
	TestEqual(TEXT("largeur ortho coherente"), static_cast<float>(Default.OrthoWidth), 1119.14f, 0.05f);
	TestFalse(TEXT("perspective par defaut"), Default.bOrtho);
	TestEqual(TEXT("mode ombre par defaut"), static_cast<int32>(Default.ViewMode),
		static_cast<int32>(EScenoViewMode::Shaded));

	// --- orbite et bornes d'elevation --------------------------------------
	FScenoViewportCamera Camera = Default;
	ScenoViewport::Orbit(Camera, 30.0, 10.0);
	TestEqual(TEXT("lacet +30"), static_cast<float>(Camera.Yaw), 30.0f, 1e-4f);
	TestEqual(TEXT("elevation +10"), static_cast<float>(Camera.Pitch), 10.0f, 1e-4f);

	ScenoViewport::Orbit(Camera, 0.0, 200.0);
	TestEqual(TEXT("elevation bornee a 89,9"), static_cast<float>(Camera.Pitch), 89.9f, 1e-4f);
	ScenoViewport::Orbit(Camera, 0.0, -400.0);
	TestEqual(TEXT("elevation bornee a -89,9"), static_cast<float>(Camera.Pitch), -89.9f, 1e-4f);
	ScenoViewport::Orbit(Camera, 340.0, 0.0);
	TestEqual(TEXT("lacet revient dans [0,360)"), static_cast<float>(Camera.Yaw), 10.0f, 1e-3f);

	// --- position et visee --------------------------------------------------
	FScenoViewportCamera Placed = ScenoViewport::MakeDefault();
	Placed.Target = FVector(100.0, 200.0, 300.0);
	Placed.Distance = 500.0;
	Placed.Yaw = 0.0;
	Placed.Pitch = 0.0;

	const FVector Direction = ScenoViewport::CameraDirection(Placed);
	TestEqual(TEXT("visee +X"), static_cast<float>(Direction.X), 1.0f, 1e-5f);
	TestEqual(TEXT("visee sans Y"), static_cast<float>(Direction.Y), 0.0f, 1e-5f);
	TestEqual(TEXT("visee sans Z"), static_cast<float>(Direction.Z), 0.0f, 1e-5f);

	const FVector Location = ScenoViewport::CameraLocation(Placed);
	TestEqual(TEXT("camera derriere la cible en X"), static_cast<float>(Location.X), -400.0f, 1e-4f);
	TestEqual(TEXT("meme Y que la cible"), static_cast<float>(Location.Y), 200.0f, 1e-4f);
	TestEqual(TEXT("meme Z que la cible"), static_cast<float>(Location.Z), 300.0f, 1e-4f);

	Placed.Yaw = 90.0;
	TestEqual(TEXT("lacet 90 vise +Y"), static_cast<float>(ScenoViewport::CameraDirection(Placed).Y),
		1.0f, 1e-5f);

	// La cible est a la distance demandee devant la camera, dans son espace.
	FScenoViewportCamera Centered = ScenoViewport::MakeDefault();
	Centered.Distance = 1200.0;
	const FVector InView = ScenoViewport::ViewMatrix(Centered).TransformPosition(FVector::ZeroVector);
	TestEqual(TEXT("cible a 1200 cm devant"), static_cast<float>(InView.X), 1200.0f, 0.5f);
	TestEqual(TEXT("centre en Y"), static_cast<float>(InView.Y), 0.0f, 1e-3f);
	TestEqual(TEXT("centre en Z"), static_cast<float>(InView.Z), 0.0f, 1e-3f);

	// --- zoom ---------------------------------------------------------------
	FScenoViewportCamera Zoomed = ScenoViewport::MakeDefault();
	ScenoViewport::Dolly(Zoomed, 3.0);
	TestEqual(TEXT("trois crans de molette"), static_cast<float>(Zoomed.Distance), 901.58f, 0.05f);

	FScenoViewportCamera Close = ScenoViewport::MakeDefault();
	Close.Distance = 10.0;
	ScenoViewport::Dolly(Close, 5.0);
	TestEqual(TEXT("zoom borne au minimum"), static_cast<float>(Close.Distance), 10.0f, 1e-4f);

	FScenoViewportCamera Far = ScenoViewport::MakeDefault();
	Far.Distance = 100000.0;
	ScenoViewport::Dolly(Far, -5.0);
	TestEqual(TEXT("zoom borne au maximum"), static_cast<float>(Far.Distance), 100000.0f, 1e-2f);

	FScenoViewportCamera OrthoZoom = ScenoViewport::MakeDefault();
	ScenoViewport::SetOrtho(OrthoZoom, true);
	const double WidthBefore = OrthoZoom.OrthoWidth;
	ScenoViewport::Dolly(OrthoZoom, 1.0);
	TestEqual(TEXT("largeur ortho zoomee"), static_cast<float>(OrthoZoom.OrthoWidth),
		static_cast<float>(WidthBefore / 1.1), 0.05f);

	// --- panoramique --------------------------------------------------------
	FScenoViewportCamera Panned = ScenoViewport::MakeDefault();
	Panned.Distance = 1000.0;
	// 2 * 1000 * tan(25°) = 932,615 cm sur 1080 px -> 0,8635 cm/px.
	ScenoViewport::Pan(Panned, FVector2D(100.0, 50.0), FVector2D(1920.0, 1080.0), 50.0);
	TestEqual(TEXT("pan horizontal"), static_cast<float>(Panned.Target.Y), -86.353f, 0.02f);
	TestEqual(TEXT("pan vertical"), static_cast<float>(Panned.Target.Z), 43.177f, 0.02f);
	TestEqual(TEXT("pan ne touche pas X"), static_cast<float>(Panned.Target.X), 0.0f, 1e-4f);

	FScenoViewportCamera OrthoPan = ScenoViewport::MakeDefault();
	OrthoPan.bOrtho = true;
	OrthoPan.OrthoWidth = 2000.0;
	ScenoViewport::Pan(OrthoPan, FVector2D(100.0, 0.0), FVector2D(1000.0, 500.0), 50.0);
	TestEqual(TEXT("pan ortho : 2 cm par pixel"), static_cast<float>(OrthoPan.Target.Y), -200.0f, 1e-3f);

	// --- vol libre ----------------------------------------------------------
	FScenoViewportCamera Flying = ScenoViewport::MakeDefault();
	ScenoViewport::MoveFree(Flying, FVector(1.0, 0.0, 0.0), 0.5, 1000.0);
	TestEqual(TEXT("vol libre : 500 cm en 0,5 s"), static_cast<float>(Flying.Target.X), 500.0f, 1e-3f);
	ScenoViewport::MoveFree(Flying, FVector(1.0, 0.0, 0.0), 0.0, 1000.0);
	TestEqual(TEXT("un pas de temps nul ne bouge pas"), static_cast<float>(Flying.Target.X), 500.0f, 1e-3f);

	// --- presets ------------------------------------------------------------
	FScenoViewportCamera Top = ScenoViewport::MakeDefault();
	ScenoViewport::SetPreset(Top, EScenoViewPreset::Top);
	TestTrue(TEXT("dessus orthographique"), Top.bOrtho);
	TestEqual(TEXT("dessus : elevation -89,9"), static_cast<float>(Top.Pitch), -89.9f, 1e-4f);
	TestTrue(TEXT("dessus regarde vers le bas"), ScenoViewport::CameraDirection(Top).Z < 0.0);
	TestTrue(TEXT("dessus : camera au-dessus"), ScenoViewport::CameraLocation(Top).Z > 0.0);

	FScenoViewportCamera Side = ScenoViewport::MakeDefault();
	ScenoViewport::SetPreset(Side, EScenoViewPreset::Side);
	TestEqual(TEXT("cote : lacet 90"), static_cast<float>(Side.Yaw), 90.0f, 1e-4f);

	FScenoViewportCamera Front = ScenoViewport::MakeDefault();
	ScenoViewport::SetPreset(Front, EScenoViewPreset::Front);
	TestEqual(TEXT("face : elevation 0"), static_cast<float>(Front.Pitch), 0.0f, 1e-4f);

	ScenoViewport::SetPreset(Front, EScenoViewPreset::Perspective);
	TestFalse(TEXT("retour en perspective"), Front.bOrtho);

	FScenoViewportCamera Switch = ScenoViewport::MakeDefault();
	ScenoViewport::SetViewMode(Switch, EScenoViewMode::Wireframe);
	TestEqual(TEXT("mode filaire"), static_cast<int32>(Switch.ViewMode),
		static_cast<int32>(EScenoViewMode::Wireframe));

	ScenoViewport::SetPostProcess(Switch, false, 20.0);
	TestFalse(TEXT("bloom coupe"), Switch.bBloom);
	TestEqual(TEXT("exposition bornee"), static_cast<float>(Switch.Exposure), 8.0f, 1e-4f);

	// --- grille adaptative --------------------------------------------------
	TestEqual(TEXT("loin : 1 m"), static_cast<float>(ScenoViewport::GridStepCm(3000.0)), 100.0f, 1e-4f);
	TestEqual(TEXT("au milieu : 10 cm"), static_cast<float>(ScenoViewport::GridStepCm(1000.0)), 10.0f, 1e-4f);
	TestEqual(TEXT("de pres : 1 cm"), static_cast<float>(ScenoViewport::GridStepCm(100.0)), 1.0f, 1e-4f);
	TestEqual(TEXT("seuil 2000"), static_cast<float>(ScenoViewport::GridStepCm(2000.0)), 100.0f, 1e-4f);
	TestEqual(TEXT("seuil 200"), static_cast<float>(ScenoViewport::GridStepCm(200.0)), 10.0f, 1e-4f);

	// Un pas impose garde la grille et le snap sur la meme valeur.
	const FScenoGrid FixedGrid = ScenoViewport::BuildGrid(Default, FVector2D(1280.0, 720.0),
		ScenoViewport::DefaultFov, 4, 50.0);
	TestEqual(TEXT("pas impose 50 cm"), static_cast<float>(FixedGrid.StepCm), 50.0f, 1e-4f);
	TestEqual(TEXT("lignes imposees"), FixedGrid.LineCount, 18);

	// --- assainissement -----------------------------------------------------
	FScenoViewportCamera Broken;
	Broken.Yaw = -720.0;
	Broken.Pitch = 300.0;
	Broken.Distance = 0.0;
	Broken.Exposure = 100.0;
	Broken.Target = FVector(NAN, 0.0, 0.0);
	ScenoViewport::Sanitize(Broken);
	TestEqual(TEXT("lacet assaini"), static_cast<float>(Broken.Yaw), 0.0f, 1e-4f);
	TestEqual(TEXT("elevation assainie"), static_cast<float>(Broken.Pitch), 89.9f, 1e-4f);
	TestEqual(TEXT("distance assainie"), static_cast<float>(Broken.Distance), 10.0f, 1e-4f);
	TestEqual(TEXT("exposition assainie"), static_cast<float>(Broken.Exposure), 8.0f, 1e-4f);
	TestEqual(TEXT("cible assainie"), static_cast<float>(Broken.Target.X), 0.0f, 1e-6f);

	// --- modes texte <-> enum ----------------------------------------------
	EScenoViewMode Mode = EScenoViewMode::Shaded;
	TestTrue(TEXT("rendered relu"), ScenoViewModes::FromString(TEXT("rendered"), Mode));
	TestEqual(TEXT("mode rendu"), static_cast<int32>(Mode), static_cast<int32>(EScenoViewMode::Rendered));
	TestFalse(TEXT("mode inconnu refuse"), ScenoViewModes::FromString(TEXT("xray"), Mode));

	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Viewport.Camera — la camera survit au rechargement, et reste par projet.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoViewportCameraTest, "Sceno.Viewport.Camera",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoViewportCameraTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeViewportTestDirectory();
	const FString DatabasePath = Directory / TEXT("viewport.db");

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(DatabasePath, Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoProjectRepo Projects(Database);
	FScenoViewportCameraRepo Cameras(Database);

	FScenoProject ProjectA;
	ProjectA.Name = TEXT("Projet A");
	FScenoProject ProjectB;
	ProjectB.Name = TEXT("Projet B");
	if (!TestTrue(TEXT("projet A"), Projects.Create(ProjectA))
		|| !TestTrue(TEXT("projet B"), Projects.Create(ProjectB)))
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	// --- aucune camera enregistree -----------------------------------------
	FScenoViewportCamera Loaded;
	TestFalse(TEXT("pas de camera pour un projet neuf"), Cameras.Load(ProjectA.Id, Loaded));

	const FScenoViewportCamera DefaultCamera = Cameras.LoadOrDefault(ProjectA.Id);
	TestEqual(TEXT("defaut : distance"), static_cast<float>(DefaultCamera.Distance), 1200.0f, 1e-4f);
	TestFalse(TEXT("defaut : perspective"), DefaultCamera.bOrtho);

	// --- sauvegarde ---------------------------------------------------------
	FScenoViewportCamera Saved = ScenoViewport::MakeDefault();
	Saved.Target = FVector(100.0, 200.0, 300.0);
	Saved.Yaw = 45.0;
	Saved.Pitch = -20.0;
	Saved.Distance = 800.0;
	Saved.bOrtho = true;
	Saved.OrthoWidth = 600.0;
	Saved.ViewMode = EScenoViewMode::Wireframe;
	Saved.bBloom = false;
	Saved.Exposure = 1.8;

	TestTrue(TEXT("camera enregistree"), Cameras.Save(ProjectA.Id, Saved));
	FScenoViewportCamera Reloaded;
	if (TestTrue(TEXT("camera relue"), Cameras.Load(ProjectA.Id, Reloaded)))
	{
		TestEqual(TEXT("cible X"), static_cast<float>(Reloaded.Target.X), 100.0f, 1e-4f);
		TestEqual(TEXT("cible Y"), static_cast<float>(Reloaded.Target.Y), 200.0f, 1e-4f);
		TestEqual(TEXT("cible Z"), static_cast<float>(Reloaded.Target.Z), 300.0f, 1e-4f);
		TestEqual(TEXT("lacet"), static_cast<float>(Reloaded.Yaw), 45.0f, 1e-4f);
		TestEqual(TEXT("elevation"), static_cast<float>(Reloaded.Pitch), -20.0f, 1e-4f);
		TestEqual(TEXT("distance"), static_cast<float>(Reloaded.Distance), 800.0f, 1e-4f);
		TestTrue(TEXT("orthographique"), Reloaded.bOrtho);
		TestEqual(TEXT("largeur ortho"), static_cast<float>(Reloaded.OrthoWidth), 600.0f, 1e-4f);
		TestEqual(TEXT("mode filaire"), static_cast<int32>(Reloaded.ViewMode),
			static_cast<int32>(EScenoViewMode::Wireframe));
		TestFalse(TEXT("bloom coupe"), Reloaded.bBloom);
		TestEqual(TEXT("exposition"), static_cast<float>(Reloaded.Exposure), 1.8f, 1e-4f);
		TestEqual(TEXT("premiere ecriture"), Reloaded.Revision, 1);
	}

	// --- une camera par projet ---------------------------------------------
	TestFalse(TEXT("le projet B n'herite pas de la camera de A"), Cameras.Load(ProjectB.Id, Loaded));

	FScenoViewportCamera SavedB = ScenoViewport::MakeDefault();
	SavedB.Yaw = 180.0;
	SavedB.Distance = 3000.0;
	TestTrue(TEXT("camera B enregistree"), Cameras.Save(ProjectB.Id, SavedB));

	FScenoViewportCamera ReloadedB;
	TestTrue(TEXT("camera B relue"), Cameras.Load(ProjectB.Id, ReloadedB));
	TestEqual(TEXT("B garde son lacet"), static_cast<float>(ReloadedB.Yaw), 180.0f, 1e-4f);
	TestTrue(TEXT("A inchangee"), Cameras.Load(ProjectA.Id, Reloaded));
	TestEqual(TEXT("A garde sa distance"), static_cast<float>(Reloaded.Distance), 800.0f, 1e-4f);

	// --- revision incrementee a chaque ecriture ----------------------------
	const int32 RevisionBefore = Reloaded.Revision;
	Saved.Distance = 900.0;
	TestTrue(TEXT("camera A reecrite"), Cameras.Save(ProjectA.Id, Saved));
	TestTrue(TEXT("camera A relue"), Cameras.Load(ProjectA.Id, Reloaded));
	TestEqual(TEXT("nouvelle distance"), static_cast<float>(Reloaded.Distance), 900.0f, 1e-4f);
	TestEqual(TEXT("revision + 1"), Reloaded.Revision, RevisionBefore + 1);

	// --- une valeur hors bornes est ramenee a la lecture -------------------
	FScenoViewportCamera OutOfRange = ScenoViewport::MakeDefault();
	OutOfRange.Yaw = -90.0;
	OutOfRange.Pitch = 120.0;
	OutOfRange.Distance = 1.0;
	TestTrue(TEXT("camera hors bornes enregistree"), Cameras.Save(ProjectB.Id, OutOfRange));
	FScenoViewportCamera Sanitized;
	TestTrue(TEXT("camera relue"), Cameras.Load(ProjectB.Id, Sanitized));
	TestEqual(TEXT("lacet normalise a la lecture"), static_cast<float>(Sanitized.Yaw), 270.0f, 1e-4f);
	TestEqual(TEXT("elevation bornee a la lecture"), static_cast<float>(Sanitized.Pitch), 89.9f, 1e-4f);
	TestEqual(TEXT("distance bornee a la lecture"), static_cast<float>(Sanitized.Distance), 10.0f, 1e-4f);

	// --- survie au rechargement de la base ---------------------------------
	Database.Close();
	if (!TestTrue(TEXT("base rouverte"), Database.Open(DatabasePath, Error)))
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
		return false;
	}

	FScenoViewportCameraRepo Reopened(Database);
	FScenoViewportCamera Persisted;
	if (TestTrue(TEXT("camera A apres rechargement"), Reopened.Load(ProjectA.Id, Persisted)))
	{
		TestEqual(TEXT("distance persistee"), static_cast<float>(Persisted.Distance), 900.0f, 1e-4f);
		TestEqual(TEXT("lacet persiste"), static_cast<float>(Persisted.Yaw), 45.0f, 1e-4f);
		TestTrue(TEXT("ortho persistee"), Persisted.bOrtho);
		TestEqual(TEXT("mode persiste"), static_cast<int32>(Persisted.ViewMode),
			static_cast<int32>(EScenoViewMode::Wireframe));
	}

	FScenoViewportCamera PersistedB;
	TestTrue(TEXT("camera B apres rechargement"), Reopened.Load(ProjectB.Id, PersistedB));
	TestEqual(TEXT("B garde son lacet apres rechargement"), static_cast<float>(PersistedB.Yaw), 270.0f, 1e-4f);

	Database.Close();
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

#endif
