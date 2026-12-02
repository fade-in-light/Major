// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Compteur d'images d'un viewport (E17, critere « 60 fps »).
 *
 * Le client de viewport appelle `AddFrame` a chaque `Draw` avec l'horloge moteur : le compteur
 * mesure donc ce qui compte, le rythme reel de dessin, et non une boucle vide. Il est pur
 * (aucune dependance au moteur au-dela de `FPlatformTime` cote appelant) : les tests lui donnent
 * des instants arbitraires et verifient la moyenne et la pire image.
 *
 * La premiere image ne compte pas (elle n'a pas de duree) ; le temps ecoule va de la premiere a
 * la derniere image, ce qui rend `AverageFps` exact pour une cadence stable.
 */
class SCENODATA_API FScenoFrameStats
{
public:
	void Reset();

	/** @param AbsoluteSeconds instant de l'image, dans n'importe quelle base monotone. */
	void AddFrame(double AbsoluteSeconds);

	/** false tant que la deuxieme image n'est pas arrivee : pas de fps a annoncer. */
	bool IsReady() const { return FrameCount >= 2; }

	int32 GetFrameCount() const { return FrameCount; }

	/** Duree couverte (derniere image - premiere image), en secondes. */
	double GetElapsedSeconds() const { return FMath::Max(0.0, LastSeconds - FirstSeconds); }

	double AverageFps() const { return Fps; }

	/** Duree de l'image la plus longue depuis la remise a zero (detecte les a-coups). */
	double GetWorstFrameSeconds() const { return WorstFrameSeconds; }

	/** « 59,8 fps sur 120 images (2,01 s, pire 24,1 ms) ». */
	FString Describe() const;

private:
	bool bStarted = false;
	double FirstSeconds = 0.0;
	double LastSeconds = 0.0;
	double WorstFrameSeconds = 0.0;
	double Fps = 0.0;
	int32 FrameCount = 0;
};
