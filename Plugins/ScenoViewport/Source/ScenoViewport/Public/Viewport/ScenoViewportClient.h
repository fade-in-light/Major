// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Scene/ScenoViewportGrid.h"
#include "Scene/ScenoViewportInput.h"
#include "Scene/ScenoFrameStats.h"
#include "Scene/ScenoViewportModel.h"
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
	FVector Position = FVector::ZeroVector;
	FLinearColor Color = FLinearColor::White;
	float SizeCm = 20.0f;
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

	/** Depot facultatif : sans lui la camera ne vit qu'en memoire. */
	FScenoViewportCameraRepo* CameraRepoRaw = nullptr;

	/** Base du projet branchee (E19). */
	FScenoDatabase* Database = nullptr;
	FScenoChangeBus* ChangeBus = nullptr;
	FDelegateHandle ChangeBusHandle;

	FString ProjectId;
};