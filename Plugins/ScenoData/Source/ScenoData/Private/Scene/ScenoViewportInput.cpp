// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoViewportInput.h"

EScenoViewportDrag ScenoViewportInput::DragForButton(int32 Button)
{
	switch (Button)
	{
	case 0: return EScenoViewportDrag::Orbit;
	case 2: return EScenoViewportDrag::Pan;
	default: return EScenoViewportDrag::None;
	}
}

void ScenoViewportInput::ApplyDrag(FScenoViewportCamera& Camera, EScenoViewportDrag Drag,
	const FVector2D& DeltaPx, const FVector2D& ViewportSize, double Fov)
{
	switch (Drag)
	{
	case EScenoViewportDrag::Orbit:
		// Glisser vers la droite fait tourner la scene vers la droite ; vers le haut incline
		// la camera vers le bas, comme on tire un objet.
		ScenoViewport::Orbit(Camera, DeltaPx.X * OrbitDegreesPerPixel,
			-DeltaPx.Y * OrbitDegreesPerPixel);
		break;
	case EScenoViewportDrag::Pan:
		ScenoViewport::Pan(Camera, DeltaPx, ViewportSize, Fov);
		break;
	case EScenoViewportDrag::None:
		break;
	}
}

void ScenoViewportInput::ApplyWheel(FScenoViewportCamera& Camera, double WheelDelta)
{
	// Les plateformes envoient 120 unites par cran (Windows) ; une valeur intermediaire reste
	// proportionnelle plutot que de sauter un cran entier.
	if (!FMath::IsFinite(WheelDelta) || FMath::IsNearlyZero(WheelDelta))
	{
		return;
	}
	ScenoViewport::Dolly(Camera, WheelDelta / 120.0);
}

bool ScenoViewportInput::PresetForKeyName(const FString& KeyName, EScenoViewPreset& OutPreset)
{
	const FString Key = KeyName.ToLower();

	if (Key == TEXT("numpadone") || Key == TEXT("one") || Key == TEXT("1"))
	{
		OutPreset = EScenoViewPreset::Front;
		return true;
	}
	if (Key == TEXT("numpadthree") || Key == TEXT("three") || Key == TEXT("3"))
	{
		OutPreset = EScenoViewPreset::Side;
		return true;
	}
	if (Key == TEXT("numpadseven") || Key == TEXT("seven") || Key == TEXT("7"))
	{
		OutPreset = EScenoViewPreset::Top;
		return true;
	}
	if (Key == TEXT("numpadfive") || Key == TEXT("five") || Key == TEXT("5"))
	{
		OutPreset = EScenoViewPreset::Perspective;
		return true;
	}
	return false;
}

FVector ScenoViewportInput::MovementForKeys(bool bForward, bool bBack, bool bLeft, bool bRight,
	bool bUp, bool bDown)
{
	FVector Move(
		(bForward ? 1.0 : 0.0) - (bBack ? 1.0 : 0.0),
		(bRight ? 1.0 : 0.0) - (bLeft ? 1.0 : 0.0),
		(bUp ? 1.0 : 0.0) - (bDown ? 1.0 : 0.0));

	// Deux directions opposees simultanees s'annulent : pas de course infinie sur une diagonale.
	return Move.GetClampedToMaxSize(1.0);
}

void ScenoViewportInput::ApplyKeyMovement(FScenoViewportCamera& Camera, bool bForward, bool bBack,
	bool bLeft, bool bRight, bool bUp, bool bDown, double DeltaSeconds, double Speed)
{
	ScenoViewport::MoveFree(Camera,
		MovementForKeys(bForward, bBack, bLeft, bRight, bUp, bDown), DeltaSeconds, Speed);
}
