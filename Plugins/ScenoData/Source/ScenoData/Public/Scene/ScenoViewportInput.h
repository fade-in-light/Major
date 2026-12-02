// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Scene/ScenoViewportModel.h"

/** Geste de souris en cours : rien, orbite ou panoramique. */
enum class EScenoViewportDrag : uint8
{
	None,
	Orbit,
	Pan
};

/**
 * Correspondance entre gestes et camera (E17).
 *
 * Toute la table de navigation est ici, sous forme de fonctions pures : l'hote du viewport
 * (Slate, jeu, banc d'essai) ne fait que lui passer des evenements, et les tests peuvent
 * simuler une souris et un clavier sans fenetre ni peripherique.
 */
namespace ScenoViewportInput
{
	/** Un pixel de souris vaut 0,3 degre : 200 px font un demi-tour complet. */
	constexpr double OrbitDegreesPerPixel = 0.3;

	/** 0 = gauche (orbite), 2 = milieu (panoramique), 1 = droit (rien, reserve au menu). */
	SCENODATA_API EScenoViewportDrag DragForButton(int32 Button);

	/** Applique un glissement de souris, selon le geste en cours. */
	SCENODATA_API void ApplyDrag(FScenoViewportCamera& Camera, EScenoViewportDrag Drag,
		const FVector2D& DeltaPx, const FVector2D& ViewportSize, double Fov = ScenoViewport::DefaultFov);

	/** Molette : pas de 120 unites, un cran = un pour cent de distance en plus. */
	SCENODATA_API void ApplyWheel(FScenoViewportCamera& Camera, double WheelDelta);

	/**
	 * Presets d'apres le nom de touche du pave numerique (convention Blender) :
	 * 1 = face, 3 = cote, 7 = dessus, 5 = perspective.
	 */
	SCENODATA_API bool PresetForKeyName(const FString& KeyName, EScenoViewPreset& OutPreset);

	/** Mouvement voulu par les touches maintenues (ZQSD + montee/descente). */
	SCENODATA_API FVector MovementForKeys(bool bForward, bool bBack, bool bLeft, bool bRight,
		bool bUp, bool bDown);

	/** Applique le mouvement des touches sur `DeltaSeconds`. */
	SCENODATA_API void ApplyKeyMovement(FScenoViewportCamera& Camera, bool bForward, bool bBack,
		bool bLeft, bool bRight, bool bUp, bool bDown, double DeltaSeconds,
		double Speed = ScenoViewport::DefaultFlySpeed);
}
