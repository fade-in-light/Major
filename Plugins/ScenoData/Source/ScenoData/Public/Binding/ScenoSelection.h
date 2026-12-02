// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Binding/ScenoChangeSet.h"

/**
 * Selection partagee et focus (E07).
 *
 * Un seul objet par session : toutes les vues (viewport, listing, plan, inspecteur)
 * lisent la meme selection et sont notifiees du delta. Le **focus** est la derniere
 * entite selectionnee : c'est ce que montre l'inspecteur.
 *
 * Regles :
 *  - la selection est ordonnee : l'ordre de selection est conserve (dernier = focus) ;
 *  - une action sans effet ne notifie pas (re-selectionner l'unique entite courante) ;
 *  - retirer le focus reporte le focus sur la derniere entite restante ;
 *  - `Clear` coupe aussi le focus.
 *
 * Le modele ne connait ni Slate ni base : il est testable sans monde et sans fenetre.
 */
class SCENODATA_API FScenoSelection
{
public:
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnChanged, const FScenoSelection&);

	/** Type des entites selectionnees : une selection ne melange pas les types. */
	EScenoEntityKind GetKind() const { return Kind; }

	void Select(const FString& EntityId);
	void Add(const FString& EntityId);
	void Remove(const FString& EntityId);
	void Toggle(const FString& EntityId);
	void Set(const TArray<FString>& EntityIds);
	void Clear();

	bool IsSelected(const FString& EntityId) const { return Selected.Contains(EntityId); }
	int32 Num() const { return Selected.Num(); }
	bool IsEmpty() const { return Selected.Num() == 0; }
	const TArray<FString>& GetSelected() const { return Selected; }

	/** Derniere entite selectionnee, ou chaine vide si la selection est vide. */
	FString GetFocused() const { return Selected.Num() > 0 ? Selected.Last() : FString(); }
	bool HasFocus() const { return Selected.Num() > 0; }

	/** Compteur de notifications : sert aux tests et au diagnostic. */
	int32 GetChangeCount() const { return ChangeCount; }

	FOnChanged& OnChanged() { return Changed; }

	/** "3 entites, focus=abc" : etat lisible pour la barre de statut. */
	FString Describe() const;

private:
	void Notify();

	TArray<FString> Selected;
	EScenoEntityKind Kind = EScenoEntityKind::Fixture;
	int32 ChangeCount = 0;
	FOnChanged Changed;
};
