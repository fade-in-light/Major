// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Algorithmes du graphe de dependances des extensions Sceno.
 *
 * Tri topologique par l'algorithme de Kahn, ordre deterministe (les noeuds prets sont
 * consommes par ordre alphabetique) : l'ordre d'activation ne depend jamais de l'ordre
 * de decouverte des plugins, uniquement du graphe declare.
 */
struct SCENOCORE_API FScenoDependencyGraphUtils
{
	/**
	 * Calcule un ordre d'activation valide (dependances avant dependantes).
	 *
	 * @param InDependencies Graphe : id -> ids dont il depend.
	 * @param OutOrder       Ordre d'activation (vide en cas d'echec).
	 * @param OutError       Message explicite en cas de dependance manquante ou de cycle.
	 * @return true si un ordre valide a ete trouve.
	 */
	static bool ComputeActivationOrder(const TMap<FName, TArray<FName>>& InDependencies, TArray<FName>& OutOrder, FString& OutError);

	/**
	 * Localise un cycle (chemin ferme A -> B -> ... -> A), pour un message lisible.
	 * @return true si un cycle a ete trouve.
	 */
	static bool FindCycle(const TMap<FName, TArray<FName>>& InDependencies, TArray<FName>& OutCycle);

	/** "A -> B -> C" (ou "(aucun)" si vide). */
	static FString DescribeOrder(const TArray<FName>& Order);
};
