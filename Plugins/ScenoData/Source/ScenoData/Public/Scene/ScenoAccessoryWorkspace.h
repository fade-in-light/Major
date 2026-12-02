// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Repo/ScenoDataTypes.h"

class FScenoAccessoryCommands;
class FScenoChangeBus;
class FScenoDatabase;
class FScenoUndoStack;

/** Une ligne de la bibliotheque d'accessoires (E15). */
struct SCENODATA_API FScenoAccessoryPanelRow
{
	FString Id;
	FString Name;
	/** « gobo », « gélatine », « diffuseur », « iris ». */
	FString Kind;
	FString Reference;
	/** « 70 % · 6500 K · 26° ». */
	FString Details;
	/** Nombre de fixtures portant cette fiche. */
	int32 Uses = 0;
};

/** Fixture proposee a l'affectation, avec l'etat de ses emplacements. */
struct SCENODATA_API FScenoAccessoryFixtureChoice
{
	FString Id;
	FString Label;
	int32 UsedSlots = 0;
};

/** Instantane affiche par le panneau. */
struct SCENODATA_API FScenoAccessoryPanelData
{
	TArray<FScenoAccessoryPanelRow> Rows;
	TArray<FScenoAccessoryFixtureChoice> Fixtures;
	/** Accessoires de la bibliotheque. */
	int32 AccessoryCount = 0;
	/** Emplacements occupes, toutes fixtures confondues. */
	int32 AssignedSlots = 0;
	/** Fixtures qui portent au moins un accessoire. */
	int32 FixturesWithAccessory = 0;
};

/**
 * Etat et operations du panneau « Accessoires » (E15).
 *
 * Toute la logique du panneau vit ici, sans Slate : le widget ne fait qu'appeler ces methodes et
 * afficher le resultat. C'est ce qui permet de verifier le panneau sans ouvrir de fenetre, et de
 * le brancher plus tard sur un vrai projet ouvert plutot que sur la base de demonstration.
 *
 * `Open` cree la base si elle manque, un projet « Démo accessoires » et, pour que le panneau
 * montre quelque chose, un jeu de trois accessoires et de trois fixtures la premiere fois.
 */
class SCENODATA_API FScenoAccessoryWorkspace
{
public:
	FScenoAccessoryWorkspace();
	~FScenoAccessoryWorkspace();

	/** Ouvre (ou cree) la base de demonstration. @param bSeedDemo cree le contenu si la base est vide. */
	bool Open(const FString& DatabasePath, const FString& ProjectName, bool bSeedDemo, FString& OutError);
	void Close();
	bool IsOpen() const { return Database.IsValid(); }

	const FScenoAccessoryPanelData& GetData() const { return Data; }
	/** Recalcule l'instantane affiche (apres chaque operation). */
	const FScenoAccessoryPanelData& Refresh();

	FString GetProjectId() const { return ProjectId; }
	FScenoDatabase* GetDatabase() const { return Database.Get(); }
	FScenoChangeBus* GetChangeBus() const { return Bus.Get(); }
	FScenoUndoStack* GetUndoStack() const { return UndoStack.Get(); }

	/** Cree une fiche dans la bibliotheque du projet. */
	bool CreateAccessory(EScenoAccessoryKind Kind, const FString& Name, const FString& Reference,
		double Transmission, double MiredShift, double AngleDegrees, FString& OutError);

	/** Pose un accessoire sur un emplacement (1..4) d'une fixture. */
	bool Assign(const FString& AccessoryId, int32 Slot, const FString& FixtureId, FString& OutError);
	bool ClearSlot(int32 Slot, const FString& FixtureId, FString& OutError);
	bool DeleteAccessory(const FString& AccessoryId, FString& OutError);

	/** Dernier message d'erreur ou de confirmation, pour la ligne d'etat du panneau. */
	const FString& GetStatus() const { return Status; }

	/** Description courte d'une fiche : « gobo · R311 · 70 % · 6500 K ». */
	static FString Describe(const FScenoAccessory& Accessory);
	static FString KindLabel(EScenoAccessoryKind Kind);
	/** Temperature percue apres un virage en mired, pour une source a 6500 K. */
	static double KelvinAt6500(double MiredShift);

private:
	bool SeedDemo(FString& OutError);
	bool EnsureFixtureType(FString& OutError);

	TUniquePtr<FScenoDatabase> Database;
	TUniquePtr<FScenoChangeBus> Bus;
	TUniquePtr<FScenoUndoStack> UndoStack;
	TUniquePtr<FScenoAccessoryCommands> Commands;
	FString ProjectId;
	FScenoAccessoryPanelData Data;
	FString Status;
};
