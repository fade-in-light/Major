// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"
#include "Scene/ScenoViewportGrid.h"
#include "Scene/ScenoViewportInput.h"
#include "Scene/ScenoFrameStats.h"
#include "Scene/ScenoViewportModel.h"
#include "Repo/ScenoDataTypes.h"
#include "ViewportClient.h"

class FCanvas;
class FScenoDatabase;
class FScenoViewportCameraRepo;
class FScenoChangeBus;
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
	FString TypeId;
};

/** Donnees de rendu d'un cable (extremites monde, couleur). */
struct SCENOVIEWPORT_API FScenoViewportCable
{
	FVector Start = FVector::ZeroVector;
	FVector End = FVector::ZeroVector;
	FLinearColor Color = FLinearColor(0.8f, 0.8f, 0.8f, 0.9f);
};

/**
 * Client de viewport runtime (E17) : camera orbitale, grille metrique, entrees.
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
	int32 GetFixtureCount() const { return Fixtures.Num(); }
	/** Acces en lecture aux fixtures chargees (tests et diagnostic). */
	const TArray<FScenoViewportFixture>& GetFixtures() const { return Fixtures; }
	int32 GetCableCount() const { return Cables.Num(); }

	// --- Modeles 3D / placement (E21) -------------------------------------
	/** Types de fixtures disponibles dans la base (bibliotheque). */
	const TArray<FScenoFixtureTypeRow>& GetFixtureTypes() const { return FixtureTypes; }
	/** Recharge les types de fixtures depuis la base. */
	void LoadFixtureTypes();
	/** Bascule le menu de placement (touche M). */
	void TogglePlacementMenu();
	bool IsPlacementMenuOpen() const { return bPlacementMenuOpen; }
	/** Type selectionne pour placement (vide = aucun). */
	const FString& GetPlacementTypeId() const { return PlacementTypeId; }
	void SetPlacementTypeId(const FString& InTypeId) { PlacementTypeId = InTypeId; }
	/** Place une fixture du type courant a la position monde. */
	bool PlaceFixture(const FVector& Position);
	/** Selectionne la fixture a l'index donne (ou -1 pour deselectionner). */
	void SelectFixture(int32 Index);
	int32 GetSelectedFixtureIndex() const { return SelectedFixtureIndex; }
	/** Duplique la fixture selectionnee. */
	bool DuplicateSelected();
	/** Fait tourner la fixture selectionnee de DeltaDegres autour de Z. */
	bool RotateSelected(float DeltaDegres);
	/** Convertit une position ecran en position monde (intersection avec le sol Z=0). */
	bool ScreenToWorld(const FVector2D& ScreenPos, FVector& OutWorld) const;

	// --- historique d'edition (T1) ----------------------------------------
	/** Annule la derniere action d'edition (placement, duplication, rotation, deplacement, suppression). */
	bool Undo();
	/** Retablit la derniere action annulee. */
	bool Redo();
	bool CanUndo() const { return UndoHistory.Num() > 0; }
	bool CanRedo() const { return RedoHistory.Num() > 0; }
	int32 GetUndoCount() const { return UndoHistory.Num(); }
	int32 GetRedoCount() const { return RedoHistory.Num(); }
	/** Efface l'historique (changement de projet ou rechargement externe). */
	void ClearHistory();
	void SetHistoryLimit(int32 InLimit);

	/** Deplace la fixture selectionnee de Delta (cm). */
	bool MoveSelected(const FVector& Delta);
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

	/** Cadence mesuree depuis la creation du client (critere « 60 fps » de E17). */
	const FScenoFrameStats& GetFrameStats() const { return FrameStats; }

private:
	/** Une action annulable : deux fonctions capables de rejouer l'etat precedent/suivant. */
	struct FHistoryAction
	{
		FString Description;
		TFunction<bool()> UndoFn;
		TFunction<bool()> RedoFn;
	};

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
	FScenoFrameStats FrameStats;

	/** Donnees de scene (E18). */
	TArray<FScenoViewportFixture> Fixtures;
	TArray<FScenoViewportCable> Cables;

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

	/** Historique d'edition (T1). */
	TArray<FHistoryAction> UndoHistory;
	TArray<FHistoryAction> RedoHistory;
	int32 HistoryLimit = 50;
	/** Id de la fixture selectionnee (survit aux rechargements qui reordonnent la liste). */
	FString SelectedFixtureId;

	bool IsSceneEditable() const;
	FString GetSelectedFixtureId() const { return SelectedFixtureId; }
	void SelectFixtureById(const FString& Id);
	bool SetFixtureRotation(const FString& Id, const FRotator& InRotation);
	bool SetFixtureLocation(const FString& Id, const FVector& InLocation);
	void PushHistory(const FString& Description, TFunction<bool()> UndoFn, TFunction<bool()> RedoFn);

	/** Depot facultatif : sans lui la camera ne vit qu'en memoire. */
	FScenoViewportCameraRepo* CameraRepoRaw = nullptr;

	/** Base du projet branchee (E19). */
	FScenoDatabase* Database = nullptr;
	FScenoChangeBus* ChangeBus = nullptr;
	FDelegateHandle ChangeBusHandle;

	FString ProjectId;
};