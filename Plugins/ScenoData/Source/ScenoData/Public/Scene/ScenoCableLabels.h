// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Repo/ScenoDataTypes.h"

/**
 * Etiquettes terrain des cables (P1 de Docs/FieldUsages.md).
 *
 * Hypothese de numerotation, volontairement simple et isolee ici pour pouvoir la changer sans
 * toucher au reste : `<PREFIX>-<NUMERO>`, ou le prefixe est un code de trois caracteres tire du
 * nom du calque de la fixture de depart (`Cour` -> `COU`) et le numero le premier libre pour ce
 * prefixe, sur trois chiffres (`COU-001`).
 *
 * Deux regles comptent plus que le format :
 * - un libelle est **attribue une fois** et n'est jamais recalcule : une etiquette collee sur un
 *   cable ne doit pas changer de valeur quand la scene evolue ;
 * - un numero n'est **jamais reutilise**, meme apres suppression : deux cables successifs portent
 *   deux reperes differents, sinon l'etiquette survivante designe le mauvais cable.
 */
namespace ScenoCableLabels
{
	/** Code utilise quand aucun calque ne fournit de nom exploitable. */
	SCENODATA_API const TCHAR* DefaultPrefix();

	/** Code de trois caracteres majuscules tire du nom de calque ; vide -> prefixe par defaut. */
	SCENODATA_API FString MakePrefix(const FString& LayerName);

	/** `PREFIX-001` ; au-dela de 999 le numero garde tous ses chiffres (`CAB-1000`). */
	SCENODATA_API FString FormatLabel(const FString& Prefix, int32 Number);

	/** Numero porte par ce libelle pour ce prefixe ; 0 si le libelle ne suit pas le format. */
	SCENODATA_API int32 ParseNumber(const FString& Label, const FString& Prefix);

	/** Plus grand numero utilise pour ce prefixe, plus un : aucun reemploi. */
	SCENODATA_API int32 NextNumber(const TArray<FString>& ExistingLabels, const FString& Prefix);

	/** Libelle suivant pour ce calque dans cette liste de libelles. */
	SCENODATA_API FString NextLabel(const TArray<FString>& ExistingLabels, const FString& LayerName);

	/**
	 * Remplit `Cable.Label` a partir des cables du projet et du calque de depart.
	 * @return false si le cable portait deja un libelle : un repere etabli n'est jamais ecrase.
	 */
	SCENODATA_API bool AssignLabel(FScenoCable& Cable, const TArray<FScenoCable>& ProjectCables,
		const FString& LayerName);
}
