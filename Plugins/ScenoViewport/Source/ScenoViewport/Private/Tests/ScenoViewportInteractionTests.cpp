// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Scene/ScenoPlacementMenu.h"
#include "Scene/ScenoViewportModel.h"
#include "Viewport/ScenoViewportClient.h"
#include "Db/ScenoDatabase.h"
#include "Misc/FileHelper.h"
#include "Repo/ScenoProjectRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoFixtureRepo.h"

// ---------------------------------------------------------------------------
// Interactions du viewport (T14) : selection au clic, raccourcis par nom de
// touche, et clics du menu de placement.
//
// Ces tests passent par les memes methodes que le widget (`OnMouseButtonDown`,
// `OnKeyDown`) et par la geometrie que le dessin utilise
// (`ScenoPlacementMenu::BuildLayout`), sans FViewport ni FCanvas : le rendu
// lui-meme reste couvert par la preuve `-ScenoProofMenu`.
// ---------------------------------------------------------------------------

namespace
{
	/** Base de test jetable : projet + calque, comme a l'ouverture d'un projet. */
	bool OpenInteractionDatabase(const TCHAR* Name, FScenoDatabase& Database, FString& OutDirectory,
		FString& OutProjectId, FAutomationTestBase& Test)
	{
		OutDirectory = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("Automation"),
			FString::Printf(TEXT("%s-%s"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Digits)));
		IFileManager::Get().MakeDirectory(*OutDirectory, true);

		FString Error;
		if (!Test.TestTrue(TEXT("base ouverte"), Database.Open(OutDirectory / TEXT("interaction.db"), Error)))
		{
			return false;
		}

		FScenoProjectRepo Projects(Database);
		FScenoProject Project;
		Project.Name = TEXT("Projet interaction");
		if (!Test.TestTrue(TEXT("projet cree"), Projects.Create(Project)))
		{
			return false;
		}
		OutProjectId = Project.Id;

		FScenoLayerRepo Layers(Database);
		FScenoLayer Layer;
		Layer.ProjectId = Project.Id;
		Layer.Name = TEXT("Calque");
		if (!Test.TestTrue(TEXT("calque cree"), Layers.Create(Layer)))
		{
			return false;
		}
		return true;
	}

	void CloseInteractionDatabase(FScenoDatabase& Database, const FString& Directory)
	{
		Database.Close();
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
	}

	bool AddInteractionType(FScenoDatabase& Database, FAutomationTestBase& Test, const TCHAR* Id,
		const TCHAR* Manufacturer, const TCHAR* Name, const TCHAR* Category)
	{
		FScenoFixtureTypeRow Type;
		Type.Id = Id;
		Type.Manufacturer = Manufacturer;
		Type.Name = Name;
		Type.Category = Category;
		Type.Footprint = 16;
		FScenoFixtureRepo Repo(Database);
		return Test.TestTrue(*FString::Printf(TEXT("type %s ecrit"), Id), Repo.UpsertType(Type));
	}

	/** Ecran du point monde, ou false si derriere la camera. */
	bool ProjectWorld(const FScenoViewportClient& Client, const FVector& World, FVector2D& OutScreen)
	{
		double Depth = 0.0;
		return ScenoViewport::ProjectToScreen(Client.GetCamera(), World, Client.GetViewportSize(),
			ScenoViewport::DefaultFov, OutScreen, Depth) && Depth > ScenoViewport::NearClipCm;
	}
}

// ---------------------------------------------------------------------------
// Sceno.Viewport.ClickSelection — cliquer une fixture la selectionne, cliquer
// a l'ecart retire la selection.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoViewportClickSelectionTest, "Sceno.Viewport.ClickSelection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoViewportClickSelectionTest::RunTest(const FString& Parameters)
{
	FScenoDatabase Database;
	FString Directory;
	FString ProjectId;
	if (!OpenInteractionDatabase(TEXT("ClickSelection"), Database, Directory, ProjectId, *this))
	{
		CloseInteractionDatabase(Database, Directory);
		return false;
	}

	FScenoViewportClient Client;
	Client.SetViewportSize(FVector2D(1280.0, 720.0));
	Client.SetCamera(ScenoViewport::MakeDefault());
	Client.SetDatabase(&Database, ProjectId, nullptr);

	TArray<FScenoViewportFixture> Scene;
	for (int32 Index = 0; Index < 3; ++Index)
	{
		FScenoViewportFixture Fixture;
		Fixture.Id = FString::Printf(TEXT("fixture-%d"), Index);
		Fixture.Position = FVector(Index * 250.0, (Index % 2) * 200.0, 0.0);
		Scene.Add(Fixture);
	}
	Client.SetFixtures(Scene);
	TestEqual(TEXT("trois fixtures"), Client.GetFixtureCount(), 3);

	// --- clic sur la deuxieme fixture --------------------------------------
	FVector2D SecondScreen;
	if (!TestTrue(TEXT("fixture 1 projetee"), ProjectWorld(Client, Scene[1].Position, SecondScreen)))
	{
		CloseInteractionDatabase(Database, Directory);
		return false;
	}
	Client.OnMouseButtonDown(0, SecondScreen + FVector2D(4.0, 3.0));
	Client.OnMouseButtonUp(0);
	TestEqual(TEXT("clic sur la fixture 1"), Client.GetSelectedFixtureIndex(), 1);

	// --- clic loin de toute fixture ----------------------------------------
	const FVector2D Corners[] = { FVector2D(6.0, 6.0), FVector2D(1274.0, 6.0),
		FVector2D(6.0, 714.0), FVector2D(1274.0, 714.0) };
	FVector2D Empty = Corners[0];
	bool bFoundEmpty = false;
	for (const FVector2D& Corner : Corners)
	{
		double Nearest = TNumericLimits<double>::Max();
		for (const FScenoViewportFixture& Fixture : Scene)
		{
			FVector2D Screen;
			if (ProjectWorld(Client, Fixture.Position, Screen))
			{
				Nearest = FMath::Min(Nearest, FVector2D::Distance(Screen, Corner));
			}
		}
		if (Nearest > 60.0)
		{
			Empty = Corner;
			bFoundEmpty = true;
			break;
		}
	}
	if (!TestTrue(TEXT("un coin de viewport est loin des fixtures"), bFoundEmpty))
	{
		CloseInteractionDatabase(Database, Directory);
		return false;
	}

	Client.OnMouseButtonDown(0, Empty);
	Client.OnMouseButtonUp(0);
	TestEqual(TEXT("clic dans le vide : plus de selection"), Client.GetSelectedFixtureIndex(), -1);

	// --- un clic proche mais au-dela du seuil ne selectionne pas ------------
	if (ProjectWorld(Client, Scene[2].Position, SecondScreen))
	{
		Client.OnMouseButtonDown(0, SecondScreen + FVector2D(25.0, 0.0));
		Client.OnMouseButtonUp(0);
		TestEqual(TEXT("au-dela du seuil de 20 px"), Client.GetSelectedFixtureIndex(), -1);
	}

	CloseInteractionDatabase(Database, Directory);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Viewport.Shortcuts — les raccourcis sont traites par leur nom de
// touche, et le menu de placement capture la saisie tant qu'il est ouvert.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoViewportShortcutsTest, "Sceno.Viewport.Shortcuts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoViewportShortcutsTest::RunTest(const FString& Parameters)
{
	FScenoDatabase Database;
	FString Directory;
	FString ProjectId;
	if (!OpenInteractionDatabase(TEXT("Shortcuts"), Database, Directory, ProjectId, *this))
	{
		CloseInteractionDatabase(Database, Directory);
		return false;
	}
	if (!AddInteractionType(Database, *this, TEXT("type.shortcut"), TEXT("Sceno"), TEXT("PAR raccourci"),
		TEXT("PAR")))
	{
		CloseInteractionDatabase(Database, Directory);
		return false;
	}

	FScenoViewportClient Client;
	Client.SetViewportSize(FVector2D(1280.0, 720.0));
	Client.SetCamera(ScenoViewport::MakeDefault());
	Client.SetDatabase(&Database, ProjectId, nullptr);
	Client.LoadFixtureTypes();
	TestEqual(TEXT("un type charge"), Client.GetFixtureTypes().Num(), 1);

	Client.SetPlacementTypeId(TEXT("type.shortcut"));
	if (!TestTrue(TEXT("fixture posee"), Client.PlaceFixture(FVector(0.0, 0.0, 0.0))))
	{
		CloseInteractionDatabase(Database, Directory);
		return false;
	}
	TestEqual(TEXT("une fixture en scene"), Client.GetFixtureCount(), 1);
	Client.SelectFixture(0);

	// --- rotation : R puis fleches -----------------------------------------
	TestTrue(TEXT("R traite"), Client.OnKeyDown(TEXT("R")));
	TestEqual(TEXT("R tourne de 15 degres"), Client.GetFixtures()[0].Rotation.Yaw, 15.0, 1e-3);
	TestTrue(TEXT("fleche gauche traitee"), Client.OnKeyDown(TEXT("Left")));
	TestEqual(TEXT("fleche gauche tourne de -5"), Client.GetFixtures()[0].Rotation.Yaw, 10.0, 1e-3);
	TestTrue(TEXT("fleche droite traitee"), Client.OnKeyDown(TEXT("Right")));
	TestEqual(TEXT("fleche droite tourne de +5"), Client.GetFixtures()[0].Rotation.Yaw, 15.0, 1e-3);

	// --- libelles : L bascule ----------------------------------------------
	const bool bLabels = Client.AreLabelsVisible();
	TestTrue(TEXT("L traite"), Client.OnKeyDown(TEXT("L")));
	TestTrue(TEXT("libelles bascules"), Client.AreLabelsVisible() != bLabels);

	// --- duplication : G, puis suppression : Suppr --------------------------
	TestTrue(TEXT("G traite"), Client.OnKeyDown(TEXT("g")));
	TestEqual(TEXT("duplication par G"), Client.GetFixtureCount(), 2);
	Client.SelectFixture(0);
	TestTrue(TEXT("Suppr traite"), Client.OnKeyDown(TEXT("Delete")));
	TestEqual(TEXT("suppression par Suppr"), Client.GetFixtureCount(), 1);

	// --- cable : K demande une fixture selectionnee -------------------------
	Client.SelectFixture(0);
	TestTrue(TEXT("K traite"), Client.OnKeyDown(TEXT("K")));
	TestTrue(TEXT("mode cable ouvert"), Client.IsCableMode());
	TestTrue(TEXT("Echap traite"), Client.OnKeyDown(TEXT("Escape")));
	TestFalse(TEXT("Echap annule le cable"), Client.IsCableMode());
	TestEqual(TEXT("Echap retire la selection"), Client.GetSelectedFixtureIndex(), -1);

	// --- menu de placement : la saisie prime sur les raccourcis -------------
	TestTrue(TEXT("M ouvre le menu"), Client.OnKeyDown(TEXT("m")));
	TestTrue(TEXT("menu ouvert"), Client.IsPlacementMenuOpen());

	TestTrue(TEXT("M tape dans la recherche"), Client.OnKeyDown(TEXT("m")));
	TestTrue(TEXT("le menu reste ouvert"), Client.IsPlacementMenuOpen());
	TestEqual(TEXT("requete = m"), Client.GetPlacementQuery(), FString(TEXT("m")));

	TestTrue(TEXT("7 tape dans la recherche"), Client.OnKeyDown(TEXT("7")));
	TestFalse(TEXT("le pave ne change pas la camera"), Client.GetCamera().bOrtho);
	TestEqual(TEXT("requete = m7"), Client.GetPlacementQuery(), FString(TEXT("m7")));

	TestTrue(TEXT("retour arriere traite"), Client.OnKeyDown(TEXT("BackSpace")));
	TestEqual(TEXT("requete = m"), Client.GetPlacementQuery(), FString(TEXT("m")));
	TestTrue(TEXT("retour arriere encore"), Client.OnKeyDown(TEXT("BackSpace")));
	TestEqual(TEXT("requete vide"), Client.GetPlacementQuery(), FString());

	TestTrue(TEXT("Tab traite"), Client.OnKeyDown(TEXT("Tab")));
	TestEqual(TEXT("fabricant filtre"), Client.GetPlacementManufacturer(), FString(TEXT("Sceno")));

	TestTrue(TEXT("Echap traite par le menu"), Client.OnKeyDown(TEXT("Escape")));
	TestFalse(TEXT("Echap ferme le menu"), Client.IsPlacementMenuOpen());

	CloseInteractionDatabase(Database, Directory);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Placement.Clicks — puces de filtre, lignes, etoile de favori et clic
// de placement, sur la geometrie que le dessin utilise.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoPlacementClicksTest, "Sceno.Placement.Clicks",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoPlacementClicksTest::RunTest(const FString& Parameters)
{
	FScenoDatabase Database;
	FString Directory;
	FString ProjectId;
	if (!OpenInteractionDatabase(TEXT("PlacementClicks"), Database, Directory, ProjectId, *this))
	{
		CloseInteractionDatabase(Database, Directory);
		return false;
	}
	if (!AddInteractionType(Database, *this, TEXT("type.par"), TEXT("ETC"), TEXT("ColorSource PAR"), TEXT("PAR"))
		|| !AddInteractionType(Database, *this, TEXT("type.mover"), TEXT("Clay Paky"), TEXT("Moving Head 300"),
			TEXT("Moving head"))
		|| !AddInteractionType(Database, *this, TEXT("type.sharpy"), TEXT("Clay Paky"), TEXT("Sharpy"),
			TEXT("Moving head")))
	{
		CloseInteractionDatabase(Database, Directory);
		return false;
	}

	// Le clic sur l'etoile ecrit dans le vrai fichier de favoris : on le restaure a la fin.
	const FString FavoritesPath = ScenoPlacementMenu::GetFavoritesPath();
	TArray<uint8> FavoritesBackup;
	const bool bHadFavorites = FFileHelper::LoadFileToArray(FavoritesBackup, *FavoritesPath);

	FScenoViewportClient Client;
	Client.SetViewportSize(FVector2D(1280.0, 720.0));
	Client.SetCamera(ScenoViewport::MakeDefault());
	Client.SetDatabase(&Database, ProjectId, nullptr);
	Client.LoadFixtureTypes();
	Client.TogglePlacementMenu();
	TestTrue(TEXT("menu ouvert"), Client.IsPlacementMenuOpen());

	const FScenoPlacementLayout& Layout = Client.GetPlacementLayout();
	TestEqual(TEXT("trois lignes"), Layout.RowPositions.Num(), 3);
	TestEqual(TEXT("deux puces"), Layout.FacetPositions.Num(), 2);
	TestEqual(TEXT("premiere ligne en haut"), static_cast<double>(Layout.RowPositions[0].Y),
		static_cast<double>(Layout.RowsTop), 1e-4);
	TestTrue(TEXT("panneau assez haut pour les raccourcis"), Layout.PanelHeight > Layout.HintsTop);

	auto ClickAt = [&Client](const FVector2D& Position)
	{
		Client.OnMouseButtonDown(0, Position);
		Client.OnMouseButtonUp(0);
	};

	// --- puce fabricant : cycle des fabricants ------------------------------
	ClickAt(Layout.FacetPositions[0] + FVector2D(40.0, 4.0));
	TestEqual(TEXT("fabricant cycle"), Client.GetPlacementManufacturer(), FString(TEXT("Clay Paky")));
	TestEqual(TEXT("deux modeles Clay Paky"), Client.GetPlacementMatches().Num(), 2);
	ClickAt(Layout.FacetPositions[0] + FVector2D(40.0, 4.0));
	TestEqual(TEXT("fabricant suivant"), Client.GetPlacementManufacturer(), FString(TEXT("ETC")));
	ClickAt(Layout.FacetPositions[0] + FVector2D(40.0, 4.0));
	TestEqual(TEXT("retour a tous"), Client.GetPlacementManufacturer(), FString());

	// --- puce classe --------------------------------------------------------
	ClickAt(Layout.FacetPositions[1] + FVector2D(40.0, 4.0));
	TestEqual(TEXT("classe cycle"), Client.GetPlacementCategory(), FString(TEXT("Moving head")));
	TestEqual(TEXT("deux moving heads"), Client.GetPlacementMatches().Num(), 2);
	ClickAt(Layout.FacetPositions[1] + FVector2D(40.0, 4.0));
	ClickAt(Layout.FacetPositions[1] + FVector2D(40.0, 4.0));
	TestEqual(TEXT("classe remise a tous"), Client.GetPlacementCategory(), FString());

	// --- clic sur une ligne : choisit le modele et ferme --------------------
	const int32 ExpectedIndex = Client.GetPlacementMatches()[1];
	const FString ExpectedId = Client.GetFixtureTypes()[ExpectedIndex].Id;
	ClickAt(Layout.RowPositions[1] + FVector2D(120.0, 4.0));
	TestEqual(TEXT("modele de la ligne cliquee"), Client.GetPlacementTypeId(), ExpectedId);
	TestFalse(TEXT("le menu se ferme"), Client.IsPlacementMenuOpen());

	// --- clic sur l'etoile : favori, menu ouvert ----------------------------
	Client.TogglePlacementMenu();
	TestTrue(TEXT("menu rouvert"), Client.IsPlacementMenuOpen());
	const FScenoPlacementLayout& StarLayout = Client.GetPlacementLayout();
	TestEqual(TEXT("etoiles alignees sur les lignes"), StarLayout.StarPositions.Num(),
		StarLayout.RowPositions.Num());
	TestTrue(TEXT("etoile dans la ligne"), StarLayout.StarPositions[0].Y == StarLayout.RowPositions[0].Y
		&& StarLayout.StarPositions[0].X > StarLayout.RowPositions[0].X);

	// Les favoris de l'utilisateur sont relus au demarrage : on prend une ligne qui n'en est
	// pas un, pour que le clic ajoute au lieu de retirer.
	const int32 FavoritesBefore = Client.GetPlacementFavorites().Num();
	int32 TargetRow = INDEX_NONE;
	for (int32 Row = 0; Row < Client.GetPlacementMatches().Num(); ++Row)
	{
		const int32 TypeIndex = Client.GetPlacementMatches()[Row];
		if (Client.GetFixtureTypes().IsValidIndex(TypeIndex)
			&& !Client.GetPlacementFavorites().Contains(Client.GetFixtureTypes()[TypeIndex].Id))
		{
			TargetRow = Row;
			break;
		}
	}
	if (!TestTrue(TEXT("une ligne non favorite existe"), TargetRow != INDEX_NONE))
	{
		CloseInteractionDatabase(Database, Directory);
		return false;
	}

	ClickAt(StarLayout.StarPositions[TargetRow] + FVector2D(3.0, 4.0));
	TestTrue(TEXT("menu toujours ouvert apres l'etoile"), Client.IsPlacementMenuOpen());
	TestEqual(TEXT("un favori de plus"), Client.GetPlacementFavorites().Num(), FavoritesBefore + 1);
	TestTrue(TEXT("le modele clique est favori"),
		Client.GetPlacementFavorites().Contains(Client.GetPlacementTypeId()));

	// --- clic dans le vide : place une fixture ------------------------------
	const int32 Before = Client.GetFixtureCount();
	ClickAt(FVector2D(900.0, 640.0));
	TestEqual(TEXT("fixture placee"), Client.GetFixtureCount(), Before + 1);
	TestTrue(TEXT("le menu reste ouvert pour enchainer"), Client.IsPlacementMenuOpen());

	// --- liste vide : un clic sur la zone des lignes ne choisit rien --------
	FScenoViewportClient Empty;
	Empty.SetViewportSize(FVector2D(1280.0, 720.0));
	Empty.SetDatabase(&Database, ProjectId, nullptr);
	Empty.LoadFixtureTypes();
	Empty.TogglePlacementMenu();
	for (const TCHAR* Ch : { TEXT("z"), TEXT("z"), TEXT("z") })
	{
		Empty.OnKeyDown(Ch);
	}
	TestEqual(TEXT("aucun resultat"), Empty.GetPlacementMatches().Num(), 0);
	const FScenoPlacementLayout& EmptyLayout = Empty.GetPlacementLayout();
	TestEqual(TEXT("aucune ligne"), EmptyLayout.RowPositions.Num(), 0);
	Empty.OnMouseButtonDown(0, FVector2D(EmptyLayout.PanelX + 40.0, EmptyLayout.RowsTop + 4.0));
	Empty.OnMouseButtonUp(0);
	TestTrue(TEXT("le menu reste ouvert"), Empty.IsPlacementMenuOpen());
	TestEqual(TEXT("aucun modele choisi"), Empty.GetPlacementTypeId(), FString());

	// Restauration des favoris de l'utilisateur.
	if (bHadFavorites)
	{
		FFileHelper::SaveArrayToFile(FavoritesBackup, *FavoritesPath);
	}
	else
	{
		IFileManager::Get().Delete(*FavoritesPath);
	}

	CloseInteractionDatabase(Database, Directory);
	return true;
}

#endif
