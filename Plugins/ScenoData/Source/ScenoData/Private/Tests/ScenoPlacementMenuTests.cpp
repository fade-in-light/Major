// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Scene/ScenoPlacementMenu.h"

namespace
{
	FScenoFixtureTypeRow MakeMenuType(const FString& Id, const FString& Manufacturer,
		const FString& Name, const FString& Category, const FString& Connectors)
	{
		FScenoFixtureTypeRow Type;
		Type.Id = Id;
		Type.Manufacturer = Manufacturer;
		Type.Name = Name;
		Type.Category = Category;
		Type.Connectors = Connectors;
		Type.Footprint = 8;
		Type.WidthCm = 30.0;
		Type.HeightCm = 45.0;
		Type.DepthCm = 20.0;
		Type.WeightKg = 3.2;
		Type.PowerWatts = 120.0;
		return Type;
	}

	FString MakeMenuTestDirectory()
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests") /
			FString::Printf(TEXT("Placement-%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return Directory;
	}
}

// ---------------------------------------------------------------------------
// Sceno.Placement.Menu — recherche, filtres, ordre et favoris persistants (T13).
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoPlacementMenuTest, "Sceno.Placement.Menu",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoPlacementMenuTest::RunTest(const FString& Parameters)
{
	TArray<FScenoFixtureTypeRow> Types;
	Types.Add(MakeMenuType(TEXT("type.par"), TEXT("Sceno"), TEXT("PAR 64 LED"), TEXT("PAR"),
		TEXT("PowerCON")));
	Types.Add(MakeMenuType(TEXT("type.mover"), TEXT("Sceno"), TEXT("Moving Head 300"),
		TEXT("Moving head"), TEXT("XLR 5")));
	Types.Add(MakeMenuType(TEXT("type.s4"), TEXT("ETC"), TEXT("Source Four 36"), TEXT("Profile"),
		TEXT("GX16")));
	Types.Add(MakeMenuType(TEXT("type.cs"), TEXT("ETC"), TEXT("ColorSource PAR"), TEXT("PAR"),
		TEXT("PowerCON")));
	Types.Add(MakeMenuType(TEXT("type.luciole"), TEXT("Robert Juliat"), TEXT("Luciole"),
		TEXT("Follow spot"), TEXT("")));
	Types.Add(MakeMenuType(TEXT("type.strobe"), TEXT(""), TEXT("Strobe 1500"), TEXT(""), TEXT("")));

	FScenoPlacementFilter Filter;
	TArray<int32> Indices;

	// --- Recherche --------------------------------------------------------
	TestEqual(TEXT("sans filtre, toute la bibliotheque"),
		ScenoPlacementMenu::CollectMatches(Types, Filter, Indices), 6);

	Filter.Query = TEXT("par");
	TestEqual(TEXT("recherche « par » : deux modeles"), ScenoPlacementMenu::CollectMatches(
		Types, Filter, Indices), 2);
	TestEqual(TEXT("premier resultat"), Types[Indices[0]].Id, FString(TEXT("type.cs")));
	TestEqual(TEXT("second resultat"), Types[Indices[1]].Id, FString(TEXT("type.par")));

	Filter.Query = TEXT("ETC PAR");
	TestEqual(TEXT("deux mots, tous deux exiges"), ScenoPlacementMenu::CollectMatches(
		Types, Filter, Indices), 1);
	TestEqual(TEXT("le bon modele"), Types[Indices[0]].Id, FString(TEXT("type.cs")));

	Filter.Query = TEXT("  MOVING  ");
	TestEqual(TEXT("espaces ignores et casse indifferente"),
		ScenoPlacementMenu::CollectMatches(Types, Filter, Indices), 1);
	TestEqual(TEXT("le modele attendu"), Types[Indices[0]].Id, FString(TEXT("type.mover")));

	Filter.Query = TEXT("powercon");
	TestEqual(TEXT("recherche dans les connecteurs"), ScenoPlacementMenu::CollectMatches(
		Types, Filter, Indices), 2);

	Filter.Query = TEXT("introuvable");
	TestEqual(TEXT("aucun resultat"), ScenoPlacementMenu::CollectMatches(Types, Filter, Indices), 0);

	// --- Filtres fabricant et classe --------------------------------------
	Filter = FScenoPlacementFilter();
	Filter.Manufacturer = TEXT("etc");
	TestEqual(TEXT("fabricant sans tenir compte de la casse"),
		ScenoPlacementMenu::CollectMatches(Types, Filter, Indices), 2);

	Filter.Category = TEXT("PAR");
	TestEqual(TEXT("fabricant et classe cumules"),
		ScenoPlacementMenu::CollectMatches(Types, Filter, Indices), 1);
	TestEqual(TEXT("modele retenu"), Types[Indices[0]].Id, FString(TEXT("type.cs")));

	Filter = FScenoPlacementFilter();
	Filter.Category = TEXT("Follow spot");
	TestEqual(TEXT("classe seule"), ScenoPlacementMenu::CollectMatches(Types, Filter, Indices), 1);

	Filter.Manufacturer = TEXT("Nope");
	TestEqual(TEXT("fabricant inconnu"), ScenoPlacementMenu::CollectMatches(Types, Filter, Indices), 0);

	// --- Favoris ----------------------------------------------------------
	Filter = FScenoPlacementFilter();
	Filter.Favorites.Add(TEXT("type.par"));
	Filter.Favorites.Add(TEXT("type.luciole"));
	TestEqual(TEXT("les favoris restent visibles"),
		ScenoPlacementMenu::CollectMatches(Types, Filter, Indices), 6);
	// Les favoris passent devant, et sont eux-memes tries par nom (Luciole avant PAR 64).
	TestTrue(TEXT("premier resultat favori"),
		Filter.Favorites.Contains(Types[Indices[0]].Id));
	TestTrue(TEXT("second resultat favori"),
		Filter.Favorites.Contains(Types[Indices[1]].Id));
	TestEqual(TEXT("favoris tries par nom"), Types[Indices[0]].Id, FString(TEXT("type.luciole")));
	TestEqual(TEXT("second favori"), Types[Indices[1]].Id, FString(TEXT("type.par")));
	TestEqual(TEXT("puis ordre alphabetique"), Types[Indices[2]].Id, FString(TEXT("type.cs")));
	TestFalse(TEXT("le troisieme n'est pas favori"),
		Filter.Favorites.Contains(Types[Indices[2]].Id));

	Filter.bFavoritesOnly = true;
	TestEqual(TEXT("filtre favoris seuls"),
		ScenoPlacementMenu::CollectMatches(Types, Filter, Indices), 2);

	// --- Facettes ---------------------------------------------------------
	TArray<FString> Values;
	ScenoPlacementMenu::CollectManufacturers(Types, Values);
	TestEqual(TEXT("trois fabricants renseignes"), Values.Num(), 3);
	TestEqual(TEXT("fabricants tries"), Values[0], FString(TEXT("ETC")));
	TestEqual(TEXT("dernier fabricant"), Values[2], FString(TEXT("Sceno")));

	ScenoPlacementMenu::CollectCategories(Types, Values);
	TestEqual(TEXT("quatre classes renseignees"), Values.Num(), 4);
	TestEqual(TEXT("premiere classe"), Values[0], FString(TEXT("Follow spot")));

	TestEqual(TEXT("cycle depuis « tous »"),
		ScenoPlacementMenu::CycleFacet(Values, FString()), FString(TEXT("Follow spot")));
	TestEqual(TEXT("cycle suivant"), ScenoPlacementMenu::CycleFacet(Values, TEXT("Follow spot")),
		FString(TEXT("Moving head")));
	TestEqual(TEXT("cycle apres le dernier revient a « tous »"),
		ScenoPlacementMenu::CycleFacet(Values, TEXT("Profile")), FString());
	TestEqual(TEXT("valeur inconnue repart du debut"),
		ScenoPlacementMenu::CycleFacet(Values, TEXT("Supprimee")), FString(TEXT("Follow spot")));
	TestEqual(TEXT("liste vide reste vide"), ScenoPlacementMenu::CycleFacet(TArray<FString>(), TEXT("X")),
		FString());

	// --- Textes -----------------------------------------------------------
	TestEqual(TEXT("compteur"), ScenoPlacementMenu::DescribeCount(2, 6), FString(TEXT("2 / 6 modeles")));
	TestTrue(TEXT("bibliotheque vide signalee"),
		ScenoPlacementMenu::DescribeCount(0, 0).Contains(TEXT("aucun")));
	TestEqual(TEXT("facette vide"), ScenoPlacementMenu::DescribeFacet(TEXT("Fabricant"), FString()),
		FString(TEXT("Fabricant : tous")));
	TestEqual(TEXT("facette remplie"),
		ScenoPlacementMenu::DescribeFacet(TEXT("Classe"), TEXT("PAR")),
		FString(TEXT("Classe : PAR")));

	TArray<FString> Lines;
	ScenoPlacementMenu::DescribeType(Types[0], Lines);
	TestEqual(TEXT("quatre lignes de fiche"), Lines.Num(), 4);
	TestTrue(TEXT("classe et fabricant"), Lines[0].Contains(TEXT("PAR")) && Lines[0].Contains(TEXT("Sceno")));
	TestTrue(TEXT("dimensions et poids"), Lines[1].Contains(TEXT("3.2")) && Lines[1].Contains(TEXT("kg")));
	TestTrue(TEXT("puissance et canaux"), Lines[2].Contains(TEXT("120")) && Lines[2].Contains(TEXT("8")));
	TestTrue(TEXT("connecteurs"), Lines[3].Contains(TEXT("PowerCON")));

	FScenoFixtureTypeRow Empty;
	ScenoPlacementMenu::DescribeType(Empty, Lines);
	TestTrue(TEXT("champs absents signales"), Lines[0].Contains(TEXT("non renseignee"))
		&& Lines[1].Contains(TEXT("?")) && Lines[3].Contains(TEXT("non renseignes")));

	// --- Saisie -----------------------------------------------------------
	TestTrue(TEXT("lettre acceptee"), ScenoPlacementMenu::IsSearchableCharacter(TEXT('a')));
	TestTrue(TEXT("chiffre accepte"), ScenoPlacementMenu::IsSearchableCharacter(TEXT('7')));
	TestTrue(TEXT("espace acceptee"), ScenoPlacementMenu::IsSearchableCharacter(TEXT(' ')));
	TestTrue(TEXT("tiret accepte"), ScenoPlacementMenu::IsSearchableCharacter(TEXT('-')));
	TestFalse(TEXT("tabulation refusee"), ScenoPlacementMenu::IsSearchableCharacter(TEXT('\t')));
	TestFalse(TEXT("retour ligne refuse"), ScenoPlacementMenu::IsSearchableCharacter(TEXT('\n')));
	TestFalse(TEXT("barre verticale refusee"), ScenoPlacementMenu::IsSearchableCharacter(TEXT('|')));

	// --- Favoris persistants ---------------------------------------------
	const FString Directory = MakeMenuTestDirectory();
	const FString Path = Directory / TEXT("favorites.json");
	TSet<FString> Favorites;
	FString Error;

	TestTrue(TEXT("fichier absent n'est pas une erreur"),
		ScenoPlacementMenu::LoadFavorites(Path, Favorites, Error));
	TestEqual(TEXT("aucun favori au depart"), Favorites.Num(), 0);

	TestTrue(TEXT("ajout en favori"), ScenoPlacementMenu::ToggleFavorite(Favorites, TEXT("type.par")));
	TestFalse(TEXT("retrait du favori"), ScenoPlacementMenu::ToggleFavorite(Favorites, TEXT("type.par")));
	TestEqual(TEXT("ensemble vide apres retrait"), Favorites.Num(), 0);

	TestTrue(TEXT("premier favori"), ScenoPlacementMenu::ToggleFavorite(Favorites, TEXT("type.par")));
	TestTrue(TEXT("second favori"), ScenoPlacementMenu::ToggleFavorite(Favorites, TEXT("type.s4")));
	TestFalse(TEXT("identifiant vide refuse"), ScenoPlacementMenu::ToggleFavorite(Favorites, FString()));

	TestTrue(TEXT("favoris ecrits"), ScenoPlacementMenu::SaveFavorites(Path, Favorites, Error));
	TestTrue(TEXT("fichier present"), IFileManager::Get().FileExists(*Path));

	TSet<FString> Reloaded;
	TestTrue(TEXT("favoris relus"), ScenoPlacementMenu::LoadFavorites(Path, Reloaded, Error));
	TestEqual(TEXT("deux favoris relus"), Reloaded.Num(), 2);
	TestTrue(TEXT("favori retrouve"), Reloaded.Contains(TEXT("type.par")));
	TestTrue(TEXT("second favori retrouve"), Reloaded.Contains(TEXT("type.s4")));

	// Un fichier corrompu est signale et ne laisse aucun favori fantome.
	const FString CorruptPath = Directory / TEXT("corrupt.json");
	FFileHelper::SaveStringToFile(TEXT("{ pas du json"), *CorruptPath);
	Favorites.Add(TEXT("type.strobe"));
	TestFalse(TEXT("fichier corrompu refuse"),
		ScenoPlacementMenu::LoadFavorites(CorruptPath, Favorites, Error));
	TestEqual(TEXT("aucun favori issu d'un fichier corrompu"), Favorites.Num(), 0);

	const FString WrongFormatPath = Directory / TEXT("wrong.json");
	FFileHelper::SaveStringToFile(TEXT("{\"format\":\"autre\",\"version\":1,\"favorites\":[]}"),
		*WrongFormatPath);
	TestFalse(TEXT("format inconnu refuse"),
		ScenoPlacementMenu::LoadFavorites(WrongFormatPath, Favorites, Error));

	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Placement.Layout — geometrie partagee par le dessin et les clics (T14).
//
// Si ces valeurs derivent, un clic ne tombe plus sur la ligne qu'il vise : c'est
// exactement ce que la preuve a l'ecran montrait avant correction.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoPlacementLayoutTest, "Sceno.Placement.Layout",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoPlacementLayoutTest::RunTest(const FString& Parameters)
{
	const FScenoPlacementLayout Layout = ScenoPlacementMenu::BuildLayout(6, 4, 4);
	TestEqual(TEXT("six lignes"), Layout.RowPositions.Num(), 6);
	TestEqual(TEXT("six etoiles"), Layout.StarPositions.Num(), 6);
	TestEqual(TEXT("deux puces de filtre"), Layout.FacetPositions.Num(), 2);
	TestEqual(TEXT("premiere ligne en haut de liste"), static_cast<double>(Layout.RowPositions[0].Y),
		static_cast<double>(Layout.RowsTop), 1e-4);
	TestEqual(TEXT("pas constant entre lignes"),
		static_cast<double>(Layout.RowPositions[1].Y - Layout.RowPositions[0].Y),
		static_cast<double>(Layout.RowHeight), 1e-4);
	TestEqual(TEXT("etoile au debut de la ligne"), static_cast<double>(Layout.StarPositions[0].X),
		static_cast<double>(Layout.RowPositions[0].X + 5.0f), 1e-4);
	TestEqual(TEXT("fiche sous la liste"), Layout.DetailsTop,
		Layout.RowsTop + 6 * Layout.RowHeight + 4.0f, 1e-4f);
	TestEqual(TEXT("raccourcis sous la fiche"), Layout.HintsTop,
		Layout.DetailsTop + 4 * Layout.DetailHeight + 6.0f, 1e-4f);
	TestEqual(TEXT("panneau assez haut"), Layout.PanelHeight,
		Layout.HintsTop + 4 * Layout.HintHeight + 12.0f, 1e-4f);

	// --- clic sur une ligne -------------------------------------------------
	TestEqual(TEXT("clic dans la premiere ligne"),
		ScenoPlacementMenu::HitTestRow(Layout, Layout.RowPositions[0] + FVector2D(60.0f, 5.0f)), 0);
	TestEqual(TEXT("clic dans la troisieme ligne"),
		ScenoPlacementMenu::HitTestRow(Layout, Layout.RowPositions[2] + FVector2D(60.0f, 5.0f)), 2);
	TestEqual(TEXT("clic sous la derniere ligne"),
		ScenoPlacementMenu::HitTestRow(Layout,
			Layout.RowPositions[5] + FVector2D(60.0f, Layout.RowHitHeight + 3.0f)), INDEX_NONE);
	TestEqual(TEXT("clic a droite de la ligne"),
		ScenoPlacementMenu::HitTestRow(Layout,
			Layout.RowPositions[0] + FVector2D(Layout.RowWidth + 5.0f, 5.0f)), INDEX_NONE);
	TestEqual(TEXT("clic au-dessus de la liste"),
		ScenoPlacementMenu::HitTestRow(Layout, FVector2D(60.0f, 5.0f)), INDEX_NONE);

	// --- clic sur les puces -------------------------------------------------
	TestEqual(TEXT("puce fabricant"),
		ScenoPlacementMenu::HitTestFacet(Layout, Layout.FacetPositions[0] + FVector2D(30.0f, 4.0f)), 0);
	TestEqual(TEXT("puce classe"),
		ScenoPlacementMenu::HitTestFacet(Layout, Layout.FacetPositions[1] + FVector2D(30.0f, 4.0f)), 1);
	TestEqual(TEXT("au-dessus des puces"),
		ScenoPlacementMenu::HitTestFacet(Layout, FVector2D(30.0f, Layout.ManufacturerY - 5.0f)), INDEX_NONE);
	TestEqual(TEXT("a droite des puces"),
		ScenoPlacementMenu::HitTestFacet(Layout,
			Layout.FacetPositions[0] + FVector2D(Layout.FacetWidth + 5.0f, 4.0f)), INDEX_NONE);

	// --- etoile : seulement le debut de sa propre ligne ---------------------
	TestTrue(TEXT("bord droit de l'etoile"),
		ScenoPlacementMenu::HitTestStar(Layout, 0,
			Layout.StarPositions[0] + FVector2D(Layout.StarWidth, 4.0f)));
	TestFalse(TEXT("juste apres l'etoile"),
		ScenoPlacementMenu::HitTestStar(Layout, 0,
			Layout.StarPositions[0] + FVector2D(Layout.StarWidth + 4.0f, 4.0f)));
	TestTrue(TEXT("etoile de la ligne 3"),
		ScenoPlacementMenu::HitTestStar(Layout, 2, Layout.StarPositions[2] + FVector2D(3.0f, 4.0f)));
	TestFalse(TEXT("etoile d'une autre ligne"),
		ScenoPlacementMenu::HitTestStar(Layout, 2, Layout.StarPositions[0] + FVector2D(3.0f, 4.0f)));
	TestFalse(TEXT("ligne hors liste"),
		ScenoPlacementMenu::HitTestStar(Layout, 9, Layout.StarPositions[0] + FVector2D(3.0f, 4.0f)));

	// --- liste vide : le message occupe une ligne, mais rien n'est cliquable --
	const FScenoPlacementLayout Empty = ScenoPlacementMenu::BuildLayout(0, 0, 4);
	TestEqual(TEXT("liste vide : aucune ligne"), Empty.RowPositions.Num(), 0);
	TestEqual(TEXT("liste vide : clic sans effet"),
		ScenoPlacementMenu::HitTestRow(Empty, FVector2D(60.0f, Empty.RowsTop + 4.0f)), INDEX_NONE);
	TestEqual(TEXT("liste vide : une ligne reservee au message"), Empty.DetailsTop,
		Empty.RowsTop + Empty.RowHeight + 4.0f, 1e-4f);
	TestTrue(TEXT("liste vide : panneau non nul"), Empty.PanelHeight > Empty.HintsTop);

	return true;
}

#endif
