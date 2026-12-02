// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoViewportModel.h"

const TCHAR* ScenoViewModes::ToString(EScenoViewMode Mode)
{
	switch (Mode)
	{
	case EScenoViewMode::Wireframe: return TEXT("wireframe");
	case EScenoViewMode::Shaded: return TEXT("shaded");
	case EScenoViewMode::Rendered: return TEXT("rendered");
	}
	return TEXT("shaded");
}

bool ScenoViewModes::FromString(const FString& Text, EScenoViewMode& OutMode)
{
	const FString Key = Text.ToLower();
	if (Key == TEXT("wireframe"))
	{
		OutMode = EScenoViewMode::Wireframe;
		return true;
	}
	if (Key == TEXT("shaded"))
	{
		OutMode = EScenoViewMode::Shaded;
		return true;
	}
	if (Key == TEXT("rendered"))
	{
		OutMode = EScenoViewMode::Rendered;
		return true;
	}
	return false;
}

namespace ScenoViewport
{
	FScenoViewportCamera MakeDefault()
	{
		FScenoViewportCamera Camera;
		Camera.Distance = DefaultDistance;
		Camera.OrthoWidth = OrthoWidthFor(DefaultDistance);
		return Camera;
	}

	double NormalizeYaw(double Yaw)
	{
		double Normalized = FMath::Fmod(Yaw, 360.0);
		if (Normalized < 0.0)
		{
			Normalized += 360.0;
		}
		return Normalized;
	}

	double OrthoWidthFor(double Distance, double Fov)
	{
		// Meme cadrage vertical qu'une perspective a cette distance : tan(fov/2) * distance * 2.
		return 2.0 * Distance * FMath::Tan(FMath::DegreesToRadians(Fov * 0.5));
	}

	void Sanitize(FScenoViewportCamera& Camera)
	{
		Camera.Yaw = NormalizeYaw(Camera.Yaw);
		Camera.Pitch = FMath::Clamp(Camera.Pitch, -PitchLimit, PitchLimit);
		if (!FMath::IsFinite(Camera.Distance))
		{
			Camera.Distance = DefaultDistance;
		}
		Camera.Distance = FMath::Clamp(Camera.Distance, MinDistance, MaxDistance);
		if (!FMath::IsFinite(Camera.OrthoWidth) || Camera.OrthoWidth <= 0.0)
		{
			Camera.OrthoWidth = OrthoWidthFor(Camera.Distance);
		}
		Camera.OrthoWidth = FMath::Clamp(Camera.OrthoWidth, 10.0, 200000.0);
		if (!FMath::IsFinite(Camera.Exposure))
		{
			Camera.Exposure = 1.0;
		}
		Camera.Exposure = FMath::Clamp(Camera.Exposure, MinExposure, MaxExposure);
		if (!FMath::IsFinite(Camera.Target.X) || !FMath::IsFinite(Camera.Target.Y)
			|| !FMath::IsFinite(Camera.Target.Z))
		{
			Camera.Target = FVector::ZeroVector;
		}
	}

	void Orbit(FScenoViewportCamera& Camera, double DeltaYaw, double DeltaPitch)
	{
		Camera.Yaw = NormalizeYaw(Camera.Yaw + DeltaYaw);
		Camera.Pitch = FMath::Clamp(Camera.Pitch + DeltaPitch, -PitchLimit, PitchLimit);
	}

	void Pan(FScenoViewportCamera& Camera, const FVector2D& ScreenDelta,
		const FVector2D& ViewportSize, double Fov)
	{
		if (ViewportSize.Y <= 0.0 || ViewportSize.X <= 0.0)
		{
			return;
		}

		// Combien de centimetres vaut un pixel : en perspective cela depend de la distance,
		// en orthographique de la largeur couverte. D'ou la grille qui change d'echelle avec
		// le zoom plutot qu'un pas fixe.
		const double WorldPerPixel = Camera.bOrtho
			? Camera.OrthoWidth / ViewportSize.X
			: 2.0 * Camera.Distance * FMath::Tan(FMath::DegreesToRadians(Fov * 0.5)) / ViewportSize.Y;

		const FVector Forward = CameraDirection(Camera);
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal();
		const FVector Up = FVector::CrossProduct(Forward, Right).GetSafeNormal();

		// La cible suit la souris : glisser vers la droite fait glisser la scene vers la droite.
		Camera.Target += Right * (-ScreenDelta.X * WorldPerPixel);
		Camera.Target += Up * (ScreenDelta.Y * WorldPerPixel);
	}

	void Dolly(FScenoViewportCamera& Camera, double Steps)
	{
		const double Factor = FMath::Pow(DollyStepFactor, Steps);
		if (!FMath::IsFinite(Factor) || Factor <= 0.0)
		{
			return;
		}

		Camera.Distance = FMath::Clamp(Camera.Distance / Factor, MinDistance, MaxDistance);
		if (Camera.bOrtho)
		{
			// En orthographique, le zoom est la largeur couverte : la garder coherente avec la
			// distance evite une camera dont la position ne correspond plus a ce qu'on voit.
			Camera.OrthoWidth = FMath::Clamp(Camera.OrthoWidth / Factor, 10.0, 200000.0);
		}
	}

	void MoveFree(FScenoViewportCamera& Camera, const FVector& Move, double DeltaSeconds,
		double Speed)
	{
		if (DeltaSeconds <= 0.0 || !FMath::IsFinite(DeltaSeconds))
		{
			return;
		}

		const FVector Forward = CameraDirection(Camera);
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Forward).GetSafeNormal();
		const FVector Up = FVector::CrossProduct(Forward, Right).GetSafeNormal();

		const FVector Offset = (Forward * Move.X + Right * Move.Y + Up * Move.Z)
			* Speed * DeltaSeconds;
		Camera.Target += Offset;
	}

	void SetPreset(FScenoViewportCamera& Camera, EScenoViewPreset Preset)
	{
		switch (Preset)
		{
		case EScenoViewPreset::Top:
			Camera.bOrtho = true;
			Camera.Yaw = 0.0;
			Camera.Pitch = -PitchLimit;
			break;
		case EScenoViewPreset::Front:
			Camera.bOrtho = true;
			Camera.Yaw = 0.0;
			Camera.Pitch = 0.0;
			break;
		case EScenoViewPreset::Side:
			Camera.bOrtho = true;
			Camera.Yaw = 90.0;
			Camera.Pitch = 0.0;
			break;
		case EScenoViewPreset::Perspective:
			Camera.bOrtho = false;
			break;
		}

		if (Camera.bOrtho)
		{
			Camera.OrthoWidth = OrthoWidthFor(Camera.Distance);
		}
	}

	void SetOrtho(FScenoViewportCamera& Camera, bool bOrtho)
	{
		if (Camera.bOrtho != bOrtho && bOrtho)
		{
			Camera.OrthoWidth = OrthoWidthFor(Camera.Distance);
		}
		Camera.bOrtho = bOrtho;
	}

	void SetViewMode(FScenoViewportCamera& Camera, EScenoViewMode Mode)
	{
		Camera.ViewMode = Mode;
	}

	void SetPostProcess(FScenoViewportCamera& Camera, bool bBloom, double Exposure)
	{
		Camera.bBloom = bBloom;
		if (FMath::IsFinite(Exposure))
		{
			Camera.Exposure = FMath::Clamp(Exposure, MinExposure, MaxExposure);
		}
	}

	FVector CameraDirection(const FScenoViewportCamera& Camera)
	{
		// Lacet autour de Z, elevation positive vers le haut, convention des rotations du moteur.
		return FRotator(Camera.Pitch, Camera.Yaw, 0.0).Vector();
	}

	FVector CameraLocation(const FScenoViewportCamera& Camera)
	{
		return Camera.Target - CameraDirection(Camera) * Camera.Distance;
	}

	FTransform CameraTransform(const FScenoViewportCamera& Camera)
	{
		return FTransform(FRotator(Camera.Pitch, Camera.Yaw, 0.0), CameraLocation(Camera));
	}

	FMatrix ViewMatrix(const FScenoViewportCamera& Camera)
	{
		return CameraTransform(Camera).Inverse().ToMatrixNoScale();
	}

	double GridStepCm(double Distance)
	{
		if (Distance >= 2000.0)
		{
			return 100.0;
		}
		if (Distance >= 200.0)
		{
			return 10.0;
		}
		return 1.0;
	}
}
