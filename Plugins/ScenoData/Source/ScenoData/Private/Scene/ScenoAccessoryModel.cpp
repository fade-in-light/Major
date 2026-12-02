// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoAccessoryModel.h"

namespace ScenoAccessoryKinds
{
	const TCHAR* ToString(EScenoAccessoryKind Kind)
	{
		switch (Kind)
		{
		case EScenoAccessoryKind::Gobo: return TEXT("gobo");
		case EScenoAccessoryKind::Gel: return TEXT("gel");
		case EScenoAccessoryKind::Diffuser: return TEXT("diffuser");
		case EScenoAccessoryKind::Iris: return TEXT("iris");
		}
		return TEXT("gobo");
	}

	bool FromString(const FString& Text, EScenoAccessoryKind& OutKind)
	{
		if (Text.Equals(TEXT("gobo"), ESearchCase::IgnoreCase)) { OutKind = EScenoAccessoryKind::Gobo; return true; }
		if (Text.Equals(TEXT("gel"), ESearchCase::IgnoreCase)) { OutKind = EScenoAccessoryKind::Gel; return true; }
		if (Text.Equals(TEXT("diffuser"), ESearchCase::IgnoreCase)) { OutKind = EScenoAccessoryKind::Diffuser; return true; }
		if (Text.Equals(TEXT("iris"), ESearchCase::IgnoreCase)) { OutKind = EScenoAccessoryKind::Iris; return true; }
		return false;
	}
}

namespace ScenoAccessories
{
	double MiredFromKelvin(double Kelvin)
	{
		return Kelvin > 0.0 ? 1000000.0 / Kelvin : 0.0;
	}

	double KelvinFromMired(double Mired)
	{
		if (Mired <= 0.0)
		{
			return MaxKelvin;
		}
		return FMath::Clamp(1000000.0 / Mired, MinKelvin, MaxKelvin);
	}

	FScenoAccessoryEffect Evaluate(const TArray<FScenoAccessory>& Accessories,
		double BaseKelvin, double BaseBeamAngleDegrees)
	{
		FScenoAccessoryEffect Effect;
		Effect.BeamAngleDegrees = BaseBeamAngleDegrees;

		const double StartKelvin = BaseKelvin > 0.0 ? BaseKelvin : ReferenceKelvin;
		double Mired = MiredFromKelvin(StartKelvin);
		Effect.Kelvin = FMath::Clamp(StartKelvin, MinKelvin, MaxKelvin);

		for (const FScenoAccessory& Accessory : Accessories)
		{
			const double Transmission = FMath::Clamp(Accessory.Transmission, 0.0, 1.0);
			Effect.Transmission *= Transmission;

			switch (Accessory.Kind)
			{
			case EScenoAccessoryKind::Gel:
				Mired += Accessory.MiredShift;
				break;
			case EScenoAccessoryKind::Diffuser:
				// Le plus large gagne : un diffuseur remplace l'optique, il ne s'y ajoute pas.
				Effect.BeamAngleDegrees = FMath::Max(Effect.BeamAngleDegrees, Accessory.AngleDegrees);
				break;
			case EScenoAccessoryKind::Gobo:
				++Effect.GoboCount;
				break;
			case EScenoAccessoryKind::Iris:
				Effect.bHasIris = true;
				break;
			}
		}

		Effect.MiredShift = Mired - MiredFromKelvin(StartKelvin);
		Effect.Kelvin = KelvinFromMired(Mired);

		// La transmission se multiplie mais ne descend jamais a zero : un faisceau eteint
		// n'est pas un accessoire, c'est un shutter.
		Effect.Transmission = FMath::Clamp(Effect.Transmission, 0.0, 1.0);
		return Effect;
	}

	FScenoAccessoryEffect EvaluateOne(const FScenoAccessory& Accessory,
		double BaseKelvin, double BaseBeamAngleDegrees)
	{
		TArray<FScenoAccessory> One;
		One.Add(Accessory);
		return Evaluate(One, BaseKelvin, BaseBeamAngleDegrees);
	}
}
