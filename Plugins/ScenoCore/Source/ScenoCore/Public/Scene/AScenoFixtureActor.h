// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Scene/ScenoFixtureActorState.h"
#include "AScenoFixtureActor.generated.h"

class USceneComponent;
class UStaticMeshComponent;
class UScenoBeamComponent;
class UScenoFixtureComponent;

/**
 * Projecteur de scene (E09).
 *
 * Remplace l'`AActor` nu : racine de scene, corps (mesh optionnel), faisceau et composant
 * d'entite. Les proprietes de patch sont editables dans Details et refletees dans
 * `FScenoFixtureActorState`, testable sans monde.
 *
 * Frontieres (cf. `Docs/Conventions.md` 9.2) : ce module est Runtime, donc **aucun appel a
 * `GEditor`, `UnrealEd` ou `SetActorLabel`** hors `#if WITH_EDITOR`. L'ecriture en base
 * n'est pas faite ici : `PostEditChangeProperty` diffuse `OnPatchEdited` et la couche
 * application decide (validation metier, transaction undo).
 *
 * Le mesh du corps est optionnel : un type sans `ModelMeshPath` (E10) laisse le composant
 * vide, le projecteur reste selectionnable et patchable.
 */
UCLASS(ClassGroup = (Sceno))
class SCENOCORE_API AScenoFixtureActor : public AActor
{
	GENERATED_BODY()

public:
	AScenoFixtureActor();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sceno")
	TObjectPtr<USceneComponent> SceneRoot;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sceno")
	TObjectPtr<UStaticMeshComponent> BodyMesh;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sceno")
	TObjectPtr<UScenoBeamComponent> Beam;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sceno")
	TObjectPtr<UScenoFixtureComponent> FixtureComponent;

	/** Identifiant de la ligne en base ; chaine vide pour un projecteur non enregistre. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Sceno|Patch")
	FString FixtureId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Patch")
	FString TypeId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Patch")
	FString DmxMode;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Patch", meta = (ClampMin = "1", ClampMax = "32"))
	int32 Universe = FScenoFixtureActorState::MinUniverse;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Patch", meta = (ClampMin = "1", ClampMax = "512"))
	int32 Address = FScenoFixtureActorState::MinAddress;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Patch")
	bool bLocked = false;

	/** Point vise par l'optique, en centimetres monde. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Optique")
	FVector AimTarget = FVector(1000.0, 0.0, 400.0);

	/**
	 * Etat courant, lisible sans editeur. Pas de `UFUNCTION` : le struct d'etat n'est pas un
	 * `USTRUCT` (ses bornes `constexpr` sont ce qui le rend testable sans reflection).
	 */
	FScenoFixtureActorState GetState() const;

	/** Applique un etat apres validation ; en cas d'echec rien n'est modifie. */
	bool ApplyState(const FScenoFixtureActorState& InState, FString& OutError);

	/** Applique un etat deja valide (lecture de base de confiance). */
	void ApplyStateUnchecked(const FScenoFixtureActorState& InState);

	/** Renomme l'acteur dans l'editeur ; sans effet dans un build de jeu. */
	void SetFixtureLabel(const FString& Label);

#if WITH_EDITOR
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnPatchEdited, AScenoFixtureActor*);

	/** Emis apres une modification dans Details : la couche application ecrit en base. */
	FOnPatchEdited& OnPatchEdited() { return PatchEdited; }

	virtual void PostEditChangeProperty(FPropertyChangedEvent& PropertyChangedEvent) override;

private:
	FOnPatchEdited PatchEdited;
#endif
};
