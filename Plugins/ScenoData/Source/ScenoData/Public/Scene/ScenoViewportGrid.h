// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Repo/ScenoDataTypes.h"
#include "Scene/ScenoViewportModel.h"

/** Un segment de grille deja projete a l'ecran. */
struct SCENODATA_API FScenoGridSegment
{
	FVector2D Start = FVector2D::ZeroVector;
	FVector2D End = FVector2D::ZeroVector;
	/** Axe du monde porte par la ligne (pour la colorer), aucun pour une ligne ordinaire. */
	uint8 Axis = 0;
};

/**
 * Grille metrique projetee, prete a dessiner.
 *
 * Aucune dependance au rendu : l'hote du viewport recoit des segments en pixels et n'a plus
 * qu'a tracer des lignes. C'est ce qui rend la grille verifiable sans afficher une fenetre.
 */
struct SCENODATA_API FScenoGrid
{
	double StepCm = 0.0;
	double ExtentCm = 0.0;
	/** Nombre de lignes demandees, avant projection. */
	int32 LineCount = 0;
	/** Segments visibles (au moins une extremite devant la camera). */
	TArray<FScenoGridSegment> Segments;
	int32 AxisCount = 0;
};

namespace ScenoViewport
{
	/** En deca de cette profondeur un point est derriere la camera : on ne le projette pas. */
	constexpr double NearClipCm = 1.0;
	/** Bornes du dimensionnement automatique : au-dela, la grille coute plus qu'elle ne sert. */
	constexpr int32 MinAutoHalfLines = 10;
	constexpr int32 MaxAutoHalfLines = 120;

	/**
	 * Projecteur precalcule (T12) : matrice de vue, focale et pixels par centimetre calcules une
	 * seule fois pour une camera et une taille de viewport.
	 *
	 * `ProjectToScreen` reconstruit la matrice de vue a chaque point : sur 300 volumes (2400
	 * points par image) c'est le poste de cout principal du viewport. Le projecteur donne
	 * exactement le meme resultat, pour un cout constant par point.
	 */
	struct SCENODATA_API FScenoScreenProjector
	{
		FMatrix View = FMatrix::Identity;
		FVector2D ViewportSize = FVector2D(1280.0, 720.0);
		double FocalPixels = 0.0;
		double PixelsPerCm = 0.0;
		bool bOrtho = false;
		bool bValid = false;

		void Init(const FScenoViewportCamera& Camera, const FVector2D& InViewportSize, double Fov);

		/** Projection d'un point ; false si le point est derriere la camera ou la vue invalide. */
		bool Project(const FVector& World, FVector2D& OutScreen, double& OutDepth) const;
	};

	/**
	 * Projette un point du monde en pixels ecran (origine en haut a gauche).
	 * `OutDepth` est la profondeur camera en centimetres. Renvoie false si le point est derriere.
	 */
	SCENODATA_API bool ProjectToScreen(const FScenoViewportCamera& Camera, const FVector& World,
		const FVector2D& ViewportSize, double Fov, FVector2D& OutScreen, double& OutDepth);

	/**
	 * Grille sur le sol (Z = 0) centree sur la cible de la camera.
	 *
	 * Le pas suit la distance (1 m / 10 cm / 1 cm) et l'etendue couvre la hauteur de l'ecran :
	 * une grille au pas fixe devient illisible des qu'on s'eloigne, une grille de taille fixe
	 * se reduit a une tache quand on recule.
	 *
	 * `HalfLines` : 0 = dimensionnement automatique sur l'ecran, valeur positive = nombre de
	 * pas imposes de chaque cote, valeur negative = aucune ligne (utile aux tests).
	 * `StepOverrideCm` : 0 = pas automatique, valeur positive = pas impose (grille et snap
	 * doivent alors partager le meme pas).
	 * Les lignes passant par l'origine du monde sont marquees comme axes.
	 */
	SCENODATA_API FScenoGrid BuildGrid(const FScenoViewportCamera& Camera,
		const FVector2D& ViewportSize, double Fov = ScenoViewport::DefaultFov, int32 HalfLines = 0,
		double StepOverrideCm = 0.0);
}
