// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Repo/ScenoDataTypes.h"

/** Vues de travail du plan : dessus, face, cote, et la vue libre. */
enum class EScenoViewPreset : uint8
{
	Perspective,
	Top,
	Front,
	Side
};

/**
 * Camera orbitale du viewport (E17), sans moteur de rendu.
 *
 * Toute la navigation est ici, et testable sans fenetre : orbite, panoramique, zoom, vol libre,
 * presets orthographiques, grille adaptative. Un hote `FSceneViewport` consommera ces fonctions
 * (voir Docs/Viewport.md pour ce qui reste a brancher).
 *
 * Conventions : lacet autour de Z, elevation positive vers le haut, camera placee **derriere**
 * la cible a `Distance` le long de l'axe de visee. Unites : centimetres, sauf les angles.
 */
namespace ScenoViewport
{
	/** Un pincement exact a 90 degres rendrait le lacet indetermine. */
	constexpr double PitchLimit = 89.9;
	constexpr double MinDistance = 10.0;
	constexpr double MaxDistance = 100000.0;
	constexpr double DefaultDistance = 1200.0;
	/** Champ de vision vertical, en degres (reference du rendu). */
	constexpr double DefaultFov = 50.0;
	/** Vitesse de vol libre, en centimetres par seconde. */
	constexpr double DefaultFlySpeed = 1000.0;
	/** Un cran de molette change la distance de 10 %. */
	constexpr double DollyStepFactor = 1.1;
	constexpr double MinExposure = -8.0;
	constexpr double MaxExposure = 8.0;

	SCENODATA_API FScenoViewportCamera MakeDefault();

	/** Ramene une camera quelconque dans ses bornes (lacet, elevation, distance, exposition). */
	SCENODATA_API void Sanitize(FScenoViewportCamera& Camera);

	/** Normale de lacet dans [0, 360). */
	SCENODATA_API double NormalizeYaw(double Yaw);

	SCENODATA_API void Orbit(FScenoViewportCamera& Camera, double DeltaYaw, double DeltaPitch);
	/** Panoramique : la cible suit la souris, l'echelle suit la distance (ou la largeur ortho). */
	SCENODATA_API void Pan(FScenoViewportCamera& Camera, const FVector2D& ScreenDelta,
		const FVector2D& ViewportSize, double Fov = DefaultFov);
	/** Pas positifs = rapprochement (molette vers l'avant). */
	SCENODATA_API void Dolly(FScenoViewportCamera& Camera, double Steps);
	/** Vol libre : X avant, Y droite, Z haut, mis a l'echelle du temps. */
	SCENODATA_API void MoveFree(FScenoViewportCamera& Camera, const FVector& Move,
		double DeltaSeconds, double Speed = DefaultFlySpeed);

	SCENODATA_API void SetPreset(FScenoViewportCamera& Camera, EScenoViewPreset Preset);
	SCENODATA_API void SetOrtho(FScenoViewportCamera& Camera, bool bOrtho);
	SCENODATA_API void SetViewMode(FScenoViewportCamera& Camera, EScenoViewMode Mode);
	SCENODATA_API void SetPostProcess(FScenoViewportCamera& Camera, bool bBloom, double Exposure);

	/** Axe de visee normalise (de la camera vers la cible). */
	SCENODATA_API FVector CameraDirection(const FScenoViewportCamera& Camera);
	/** Position de la camera dans la scene. */
	SCENODATA_API FVector CameraLocation(const FScenoViewportCamera& Camera);
	/** Transformation de la camera : position + rotation qui regarde la cible. */
	SCENODATA_API FTransform CameraTransform(const FScenoViewportCamera& Camera);
	/** Matrice de vue (inverse de la transformation camera). */
	SCENODATA_API FMatrix ViewMatrix(const FScenoViewportCamera& Camera);
	/** Largeur orthographique qui garde le meme cadrage qu'une perspective a cette distance. */
	SCENODATA_API double OrthoWidthFor(double Distance, double Fov = DefaultFov);

	/**
	 * Pas de grille lisible a cette distance : 1 m loin, 10 cm au milieu, 1 cm pres.
	 * Une grille au pas fixe devient illisible des qu'on s'eloigne.
	 */
	SCENODATA_API double GridStepCm(double Distance);
}
