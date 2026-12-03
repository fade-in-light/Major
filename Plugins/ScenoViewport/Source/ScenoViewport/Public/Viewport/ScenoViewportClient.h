// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Scene/ScenoRoom.h"
#include "Scene/ScenoViewportGrid.h"
#include "Scene/ScenoViewportInput.h"
#include "Scene/ScenoFrameStats.h"
#include "Scene/ScenoPlacementMenu.h"
#include "Scene/ScenoGearMesh.h"
#include "Scene/ScenoGearRender.h"
#include "Scene/ScenoPreview3D.h"
#include "Scene/ScenoViewportModel.h"
#include "Repo/ScenoDataTypes.h"
#include "ViewportClient.h"

class FCanvas;
class FScenoDatabase;
class FScenoViewportCameraRepo;
class FScenoChangeBus;
class FScenoUndoStack;
struct FScenoChangeSet;
class FViewport;

/** Donnees de rendu d'une fixture (position monde, couleur, taille en cm). */
struct SCENOVIEWPORT_API FScenoViewportFixture
{
	FString Id; // Id de la fixture en base (pour selection/edition)
	FVector Position = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	FLinearColor Color = FLinearColor::White;
	float SizeCm = 20.0f;
	/** Dimensions reelles du type, en cm ; 0 = repli sur SizeCm (T7). */
	float WidthCm = 0.0f;
	float DepthCm = 0.0f;
	float HeightCm = 0.0f;
	/** Nom lisible pour l'etiquette 3D (nom du type, ou identifiant court). */
	FString Label;
	FString TypeId;
	/** Categorie de la fiche technique (`Moving head`, `PAR`...) : choisit le modele 3D. */
	FString Category;
	/** Patch DMX de la fixture, pour la fiche detaillee de l'inspecteur (T3). */
	int32 Universe = 1;
	int32 Address = 1;
	FString DmxMode;
	/** Canaux occupes par le mode, pour la detection de conflit (T4). */
	int32 Footprint = 1;
};

/** Donnees de rendu et metadonnees d'un cable (T4). */
struct SCENOVIEWPORT_API FScenoViewportCable
{
	FString Id;
	FString FromFixture;
	FString ToFixture;
	FString Connector;
	double LengthM = 0.0;
	FString Notes;
	/** Etiquette terrain du cable (`COU-001`), vide pour les cables anterieurs (P1). */
	FString Label;
	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	FLinearColor Color = FLinearColor(0.8f, 0.8f, 0.8f, 0.9f);
};

/** Ligne d'alignement affichee pendant un snap (monde, sol Z=0). */
struct SCENOVIEWPORT_API FScenoSnapGuide
{
	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
};

/** Resultat du snap d'une position : position corrigee et guides a afficher. */
struct SCENOVIEWPORT_API FScenoSnapResult
{
	FVector Position = FVector::ZeroVector;
	bool bGridSnapped = false;
	bool bFixtureSnapped = false;
	TArray<FScenoSnapGuide> Guides;
};

/**
 * Client de viewport runtime (E17) : camera orbitale, grille metrique, volumes 3D (T7), entrees.
 *
 * Heritage de `FViewportClient` et non de `FEditorViewportClient` : ce dernier vit dans un
 * module editeur et n'existe pas dans un build de jeu. Tout ce que ce client dessine lui-meme
 * (la grille) passe par `FCanvas`, donc rien ne depend du mode editeur.
 *
 * Les entrees sont exposees en methodes simples (`OnMouseButtonDown`, `OnMouseMove`...) pour
 * que l'hote Slate les appelle, et pour que les tests puissent simuler souris et clavier sans
 * fenetre ni peripherique.
 */
class SCENOVIEWPORT_API FScenoViewportClient : public FViewportClient
{
public:
	FScenoViewportClient();
	~FScenoViewportClient();

	// --- camera -----------------------------------------------------------
	const FScenoViewportCamera& GetCamera() const { return Camera; }
	void SetCamera(const FScenoViewportCamera& InCamera);
	/** Ramene la camera dans ses bornes (appele apres chaque geste). */
	void NormalizeCamera();

	// --- persistance (facultative : sans depot, la camera vit en memoire) --
	void SetCameraRepo(FScenoViewportCameraRepo* InRepo, const FString& InProjectId);
	void SaveCamera();

	// --- donnees de scene (E19) : chargement depuis la base du projet --------
	/**
	 * Branche le viewport sur la base d'un projet ouvert.
	 * Charge immediatement fixtures et cables, et s'abonne au bus de modifications
	 * pour rafraichir automatiquement (« refresh on project change »).
	 * Un database nullptr deconnecte le viewport (retour au mode demo).
	 */
	void SetDatabase(FScenoDatabase* InDatabase, const FString& InProjectId,
		FScenoChangeBus* InBus = nullptr);
	/** Relit fixtures et cables depuis la base branchee. */
	void LoadScene();

	// --- salle (T9) -------------------------------------------------------
	/** Salle active dessinee autour des fixtures (limites, obstacles, zones techniques). */
	void SetRoom(const FScenoRoom& InRoom);
	void ClearRoom();
	bool HasRoom() const { return bHasRoom; }
	const FScenoRoom& GetRoom() const { return Room; }
	void SetRoomVisible(bool bVisible) { bRoomVisible = bVisible; }
	bool IsRoomVisible() const { return bRoomVisible; }
	/** Recharge la salle active du projet depuis sceno_state. */
	void LoadRoom();

	/** Callback du bus de modifications (rafraichissement automatique). */
	void OnChangeSetReceived(const FScenoChangeSet& ChangeSet);
	/** Alias de LoadScene : appele quand le projet change. */
	void RefreshScene() { LoadScene(); }
	/** Vide les donnees de scene (pas de projet ouvert). */
	void ClearScene();

	/** Vrai si le viewport est branche sur une base de projet. */
	bool IsConnectedToProject() const { return Database != nullptr && !ProjectId.IsEmpty(); }

	// --- E20 : parsing couleur/taille depuis MetaJson -----------------------
	/** Convertit un nom de couleur, un code hex ou un identifiant en FLinearColor. */
	static FLinearColor ColorFromString(const FString& Name);
	/** Parse MetaJson et extrait la couleur ("color") et la taille ("size"/"sizeCm"). */
	static void ParseMetaJson(const FString& MetaJson, FLinearColor& OutColor, float& OutSizeCm);
	/** Charge la camera du projet ; sans enregistrement, garde la camera courante. */
	bool LoadCamera();

	// --- taille -----------------------------------------------------------
	void SetViewportSize(const FVector2D& InSize) { ViewportSize = InSize; }
	FVector2D GetViewportSize() const { return ViewportSize; }

	// --- scene (E18) ------------------------------------------------------
	/** Remplace les fixtures a dessiner. */
	void SetFixtures(const TArray<FScenoViewportFixture>& InFixtures);
	/** Remplace les cables a dessiner. */
	void SetCables(const TArray<FScenoViewportCable>& InCables);
	/** Genere une scene de demonstration (N fixtures en grille + cables). */
	void GenerateDemoScene(int32 FixtureCount, double SpacingCm);
	/**
	 * Mesh du materiel, mis en cache par famille, dimensions et niveau de detail.
	 * Les fixtures partagent leurs types : la generation n'a lieu qu'une fois par type.
	 */
	const FScenoGearMesh& GetGearMesh(EScenoGearKind Kind, float WidthCm, float DepthCm,
		float HeightCm, int32 Lod);
	/** Triangles eclaires de la derniere image (0 = rien de visible). */
	int32 GetGearTriangleCount() const { return GearTriangles.Num(); }
	int32 GetFixtureCount() const { return Fixtures.Num(); }
	/** Acces en lecture aux fixtures chargees (tests et diagnostic). */
	const TArray<FScenoViewportFixture>& GetFixtures() const { return Fixtures; }
	int32 GetCableCount() const { return Cables.Num(); }
	const TArray<FScenoViewportCable>& GetCables() const { return Cables; }

	// --- Modeles 3D / placement (E21) -------------------------------------
	/** Types de fixtures disponibles dans la base (bibliotheque). */
	const TArray<FScenoFixtureTypeRow>& GetFixtureTypes() const { return FixtureTypes; }
	/** Recharge les types de fixtures depuis la base. */
	void LoadFixtureTypes();
	/** Retrouve la fiche technique d'un type (T3). */
	bool FindFixtureType(const FString& TypeId, FScenoFixtureTypeRow& OutType) const;
	/** Fiche technique de la fixture selectionnee (T3). */
	bool GetSelectedFixtureType(FScenoFixtureTypeRow& OutType) const;
	/** Bascule le menu de placement (touche M). */
	void TogglePlacementMenu();
	bool IsPlacementMenuOpen() const { return bPlacementMenuOpen; }
	/** Type selectionne pour placement (vide = aucun). */
	const FString& GetPlacementTypeId() const { return PlacementTypeId; }
	void SetPlacementTypeId(const FString& InTypeId) { PlacementTypeId = InTypeId; }

	// --- Menu de placement : recherche, filtres, favoris (T13) -------------
	/** Indices des types actuellement visibles dans le menu, dans l'ordre d'affichage. */
	const TArray<int32>& GetPlacementMatches() const { return PlacementFilteredIndices; }
	const FString& GetPlacementQuery() const { return PlacementQuery; }
	const FString& GetPlacementManufacturer() const { return PlacementManufacturer; }
	const FString& GetPlacementCategory() const { return PlacementCategory; }
	int32 GetPlacementSelectedIndex() const { return PlacementSelectedIndex; }
	/** Favoris charges depuis `Saved/ScenoPlacementFavorites.json`. */
	const TSet<FString>& GetPlacementFavorites() const { return PlacementFavorites; }
	/** Geometrie du menu, recalculee a chaque changement de filtre (T13/T14). */
	const FScenoPlacementLayout& GetPlacementLayout() const { return PlacementLayout; }
	/** Zones ecran des lignes, filtres et etoiles du menu (T13). */
	const TArray<FVector2D>& GetPlacementRowScreenPos() const { return MenuItemScreenPos; }
	const TArray<FVector2D>& GetPlacementFacetScreenPos() const { return PlacementFacetScreenPos; }
	const TArray<FVector2D>& GetPlacementStarScreenPos() const { return PlacementStarScreenPos; }
	/** Filtre courant, reconstruit a chaque changement. */
	FScenoPlacementFilter GetPlacementFilter() const;
	/** Recalcule la liste visible et recadre la selection. */
	void RefreshPlacementFilter();
	/** Deplace la selection dans la liste filtree (clic clavier ou fleches). */
	void MovePlacementSelection(int32 Delta);
	/** Bascule le favori du type selectionne et l'ecrit sur disque. */
	bool TogglePlacementFavorite();
	/** Cycle le filtre fabricant (ou classe) : tous -> valeurs -> tous. */
	void CyclePlacementManufacturer();
	void CyclePlacementCategory();
	void LoadPlacementFavorites();
	void SavePlacementFavorites();
	/** Place une fixture du type courant a la position monde. */
	bool PlaceFixture(const FVector& Position);
	/** Selectionne la fixture a l'index donne (ou -1 pour deselectionner). */
	void SelectFixture(int32 Index);
	int32 GetSelectedFixtureIndex() const { return SelectedFixtureIndex; }
	/** Selection d'un cable par clic (T4). */
	void SelectCable(int32 Index);
	int32 GetSelectedCableIndex() const { return SelectedCableIndex; }
	const FString& GetSelectedCableId() const { return SelectedCableId; }
	/** Passe en mode cable depuis la fixture selectionnee (K). */
	bool BeginCableFromSelected();
	void CancelCable();
	bool IsCableMode() const { return bCableMode; }
	const FString& GetPendingCableFromId() const { return PendingCableFromId; }
	const FString& GetLastActionMessage() const { return LastActionMessage; }
	/** Cree un cable entre deux fixtures ; longueur mesuree par ScenoData. */
	bool CreateCableBetween(int32 FromIndex, int32 ToIndex, const FString& Connector, FString& OutError);
	bool DeleteSelectedCable();
	/** Identifiants des fixtures dont les blocs DMX se chevauchent (T4). */
	TArray<FString> GetDmxConflicts() const;
	/** Renumerote le patch du projet (1..8 par defaut). */
	bool AutoPatchDmx(FString& OutError, int32 FirstUniverse = 1, int32 LastUniverse = 8);
	/** Change le patch de la fixture selectionnee. */
	bool SetSelectedDmx(int32 Universe, int32 Address, FString& OutError);
	/** Duplique la fixture selectionnee. */
	bool DuplicateSelected();
	/** Fait tourner la fixture selectionnee de DeltaDegres autour de Z. */
	bool RotateSelected(float DeltaDegres);
	/** Convertit une position ecran en position monde (intersection avec le sol Z=0). */
	bool ScreenToWorld(const FVector2D& ScreenPos, FVector& OutWorld) const;

	// --- grille, snap et alignement (T2) ----------------------------------
	void SetGridVisible(bool bVisible);
	bool IsGridVisible() const { return bGridVisible; }
	void SetSnapEnabled(bool bEnabled);
	bool IsSnapEnabled() const { return bSnapEnabled; }
	void SetSnapToGrid(bool bEnabled);
	bool IsSnapToGrid() const { return bSnapToGrid; }
	void SetSnapToFixtures(bool bEnabled);
	bool IsSnapToFixtures() const { return bSnapToFixtures; }
	void SetSnapToleranceCm(float InTolerance);
	float GetSnapToleranceCm() const { return SnapToleranceCm; }
	/** 0 = pas automatique (celui de la grille visible). */
	void SetGridSnapStepCm(float InStepCm);
	float GetGridSnapStepCm() const { return GridSnapStepCm; }
	/** Pas effectivement utilise par le snap (explicite ou pas de la grille). */
	float GetEffectiveGridStepCm() const;
	/** Calcule la position snappee ; IgnoreFixtureIndex exclut la fixture deplacee. */
	FScenoSnapResult SnapPosition(const FVector& InPosition, int32 IgnoreFixtureIndex = -1) const;
	const TArray<FScenoSnapGuide>& GetSnapGuides() const { return SnapGuides; }
	void ClearSnapGuides();

	// --- previsualisation 3D (T7) -----------------------------------------
	/** Volumes filaires des fixtures, actives par defaut. */
	void SetPreview3DEnabled(bool bEnabled) { bPreview3DEnabled = bEnabled; }
	bool IsPreview3DEnabled() const { return bPreview3DEnabled; }
	/** Marqueurs 2D au sol, actives par defaut. */
	void SetFixtureMarkersVisible(bool bVisible) { bFixtureMarkersVisible = bVisible; }
	bool AreFixtureMarkersVisible() const { return bFixtureMarkersVisible; }
	void SetCablesVisible(bool bVisible) { bCablesVisible = bVisible; }
	bool AreCablesVisible() const { return bCablesVisible; }
	void SetLabelsVisible(bool bVisible) { bLabelsVisible = bVisible; }
	bool AreLabelsVisible() const { return bLabelsVisible; }
	/** Cadre la fixture selectionnee : cible sur son volume, distance adaptee. */
	bool FocusSelection();

	// --- historique d'edition (T1) ----------------------------------------
	/** Annule la derniere action d'edition (placement, duplication, rotation, deplacement, suppression). */
	bool Undo();
	/** Retablit la derniere action annulee. */
	bool Redo();
	bool CanUndo() const;
	bool CanRedo() const;
	int32 GetUndoCount() const;
	int32 GetRedoCount() const;
	/** Efface l'historique (changement de projet ou rechargement externe). */
	void ClearHistory();

	/** Deplace la fixture selectionnee de Delta (cm). */
	bool MoveSelected(const FVector& Delta);
	/** Deplace la fixture selectionnee selon une touche (W/Z/S/A/Q/D), en pas de StepCm. */
	bool MoveSelectedByKey(const FString& KeyName, float StepCm = 10.0f);
	/** Supprime la fixture selectionnee. */
	bool DeleteSelected();

	// --- entrees ----------------------------------------------------------
	void OnMouseButtonDown(int32 Button, const FVector2D& Position);
	void OnMouseButtonUp(int32 Button);
	void OnMouseMove(const FVector2D& Position);
	void OnMouseWheel(double Delta);
	/** true si la touche a change la camera (preset, mode de vue) ou lance un mouvement. */
	bool OnKeyDown(const FString& KeyName);
	void OnKeyUp(const FString& KeyName);
	/** Avance le vol libre des touches maintenues. */
	void Tick(float DeltaSeconds);

	bool IsDragging() const { return Drag != EScenoViewportDrag::None; }
	EScenoViewportDrag GetDrag() const { return Drag; }

	// --- rendu ------------------------------------------------------------
	virtual void Draw(FViewport* InViewport, FCanvas* Canvas) override;

	/** Dernier nombre de segments de grille produits (diagnostic et tests). */
	int32 GetLastGridSegments() const { return LastGridSegments; }
	/** Dernier nombre de fixtures dessinees. */
	int32 GetLastFixtureCount() const { return LastFixtureCount; }
	/** Dernier nombre de cables dessines. */
	int32 GetLastCableCount() const { return LastCableCount; }
	/** Dernier nombre de volumes 3D dessines (T7). */
	int32 GetLastVolumeCount() const { return LastVolumeCount; }
	/** Dernier nombre d'obstacles de salle dessines (T9). */
	int32 GetLastRoomObstacleCount() const { return LastRoomObstacleCount; }
	/** Duree du dernier rendu des volumes, en millisecondes (T7). */
	double GetLastPreviewMs() const { return LastPreviewMs; }

	/** Cadence mesuree depuis la creation du client (critere « 60 fps » de E17). */
	const FScenoFrameStats& GetFrameStats() const { return FrameStats; }

private:
	/** Etat des touches de vol libre. */
	struct FKeyState
	{
		bool bForward = false;
		bool bBack = false;
		bool bLeft = false;
		bool bRight = false;
		bool bUp = false;
		bool bDown = false;

		bool Any() const
		{
			return bForward || bBack || bLeft || bRight || bUp || bDown;
		}
	};

	FScenoViewportCamera Camera;
	FVector2D ViewportSize = FVector2D(1280.0, 720.0);
	EScenoViewportDrag Drag = EScenoViewportDrag::None;
	FVector2D LastMousePosition = FVector2D::ZeroVector;
	FKeyState Keys;
	int32 LastGridSegments = 0;
	int32 LastFixtureCount = 0;
	int32 LastCableCount = 0;
	int32 LastVolumeCount = 0;
	int32 LastRoomObstacleCount = 0;
	double LastPreviewMs = 0.0;
	double LastGridStepCm = 0.0;
	FScenoFrameStats FrameStats;

	/** Reglages de grille/snap (T2). */
	bool bGridVisible = true;
	bool bPreview3DEnabled = true;
	bool bFixtureMarkersVisible = true;
	bool bCablesVisible = true;
	bool bLabelsVisible = false;
	bool bSnapEnabled = true;
	bool bSnapToGrid = true;
	bool bSnapToFixtures = true;
	float SnapToleranceCm = 25.0f;
	float GridSnapStepCm = 0.0f;
	TArray<FScenoSnapGuide> SnapGuides;

	/** Donnees de scene (E18). */
	TArray<FScenoViewportFixture> Fixtures;
	/** Lot de volumes projete, reutilise a chaque image (T12) : aucune allocation par fixture. */
	FScenoPreviewBatch VolumeBatch;
	/** Triangles eclaires accumules pour l'image, tries du plus loin au plus pres. */
	TArray<FScenoShadedTriangle> GearTriangles;
	/** Meshes proceduraux par famille/dimensions/niveau de detail (cache). */
	TMap<uint64, FScenoGearMesh> GearMeshCache;
	TArray<FScenoViewportCable> Cables;

	/** Salle active (T9). */
	FScenoRoom Room;
	bool bHasRoom = false;
	bool bRoomVisible = true;

	/** Types de fixtures disponibles (bibliotheque). */
	TArray<FScenoFixtureTypeRow> FixtureTypes;
	/** Menu de placement ouvert (touche M). */
	bool bPlacementMenuOpen = false;
	/** Type selectionne pour placement. */
	FString PlacementTypeId;
	/** Index de la fixture selectionnee (-1 = aucune). */
	int32 SelectedFixtureIndex = -1;
	/** Positions ecran des items du menu de placement (pour clic). */
	TArray<FVector2D> MenuItemScreenPos;

	/** Etat du menu de placement (T13). */
	FString PlacementQuery;
	FString PlacementManufacturer;
	FString PlacementCategory;
	TArray<int32> PlacementFilteredIndices;
	int32 PlacementSelectedIndex = 0;
	TSet<FString> PlacementFavorites;
	/** Zones cliquables des deux filtres et des etoiles de favori. */
	TArray<FVector2D> PlacementFacetScreenPos;
	TArray<FVector2D> PlacementStarScreenPos;
	/** Geometrie calculee avec les filtres : dessin et clics lisent la meme structure. */
	FScenoPlacementLayout PlacementLayout;

	/** Id de la fixture selectionnee (survit aux rechargements qui reordonnent la liste). */
	FString SelectedFixtureId;
	/** Cable selectionne (-1 = aucun). */
	int32 SelectedCableIndex = -1;
	FString SelectedCableId;
	/** Mode cable : premiere extremite posee, clic suivant = destination (T4). */
	bool bCableMode = false;
	FString PendingCableFromId;
	FString LastActionMessage;

	/** Historique unifie de ScenoData (T1) : le viewport ne maintient pas sa propre pile. */
	TUniquePtr<FScenoChangeBus> OwnedBus;
	TUniquePtr<FScenoUndoStack> UndoStack;
	FScenoChangeBus* ActiveBus = nullptr;
	bool bPublishingLocalChange = false;

	bool IsSceneEditable() const;
	/** Vrai sans salle active, sinon point dans l'emprise horizontale de la salle. */
	bool IsInsideActiveRoom(const FVector& Point) const;
	void SelectFixtureById(const FString& Id);
	void SelectCableById(const FString& Id);
	bool PublishLocalChangeSet(const FScenoChangeSet& ChangeSet);
	bool RecordCreatedFixture(const FScenoFixture& Fixture);
	bool RecordDeletedFixture(const FScenoFixture& Fixture);

	/** Depot facultatif : sans lui la camera ne vit qu'en memoire. */
	FScenoViewportCameraRepo* CameraRepoRaw = nullptr;

	/** Base du projet branchee (E19). */
	FScenoDatabase* Database = nullptr;
	FScenoChangeBus* ChangeBus = nullptr;
	FDelegateHandle ChangeBusHandle;

	FString ProjectId;
};