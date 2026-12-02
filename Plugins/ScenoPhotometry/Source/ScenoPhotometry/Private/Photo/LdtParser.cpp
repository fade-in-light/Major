// Copyright Epic Games, Inc. All Rights Reserved.

#include "Photo/LdtParser.h"

#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	bool SetLdtError(FString& OutError, const FString& Message)
	{
		OutError = Message;
		return false;
	}

	class FLdtLines
	{
	public:
		explicit FLdtLines(const FString& InText)
		{
			Text = InText;
			Text.RemoveFromStart(TEXT("\xFEFF"));
			Text.ReplaceInline(TEXT("\r\n"), TEXT("\n"));
			Text.ReplaceInline(TEXT("\r"), TEXT("\n"));
			Text.ParseIntoArrayLines(Lines, false);
		}

		/** Ligne physique suivante (les lignes vides comptent : format EULUMDAT positionnel). */
		bool NextLine(FString& OutLine)
		{
			if (Index >= Lines.Num())
			{
				return false;
			}
			OutLine = Lines[Index++].TrimStartAndEnd();
			return true;
		}

		/** Ligne non vide suivante (sections numeriques). */
		bool NextRaw(FString& OutLine)
		{
			while (Index < Lines.Num())
			{
				const FString Line = Lines[Index++].TrimStartAndEnd();
				if (!Line.IsEmpty())
				{
					OutLine = Line;
					return true;
				}
			}
			return false;
		}

		bool NextFloat(float& OutValue, const FString& What, FString& OutError)
		{
			FString Line;
			if (!NextRaw(Line))
			{
				return SetLdtError(OutError, FString::Printf(TEXT("LDT : champ '%s' manquant"), *What));
			}
			if (!Line.IsNumeric())
			{
				return SetLdtError(OutError, FString::Printf(
					TEXT("LDT : champ '%s' invalide ('%s')"), *What, *Line));
			}
			OutValue = FCString::Atof(*Line);
			return FMath::IsFinite(OutValue);
		}

		bool NextNumbers(int32 Count, TArray<float>& OutValues, const FString& What, FString& OutError)
		{
			OutValues.Reset();
			OutValues.Reserve(Count);
			while (OutValues.Num() < Count)
			{
				FString Line;
				if (!NextRaw(Line))
				{
					return SetLdtError(OutError, FString::Printf(
						TEXT("LDT : %s tronque (%d valeurs manquantes)"), *What, Count - OutValues.Num()));
				}
				TArray<FString> Tokens;
				Line.ParseIntoArrayWS(Tokens);
				for (const FString& Token : Tokens)
				{
					if (OutValues.Num() >= Count)
					{
						break;
					}
					if (!Token.IsNumeric())
					{
						return SetLdtError(OutError, FString::Printf(
							TEXT("LDT : %s invalide ('%s')"), *What, *Token));
					}
					const float Value = FCString::Atof(*Token);
					if (!FMath::IsFinite(Value))
					{
						return SetLdtError(OutError, FString::Printf(TEXT("LDT : %s non fini"), *What));
					}
					OutValues.Add(Value);
				}
			}
			return true;
		}

	private:
		FString Text;
		TArray<FString> Lines;
		int32 Index = 0;
	};

	bool ParseLineFloat(const FString& Line, const FString& What, float& OutValue, FString& OutError)
	{
		if (Line.IsEmpty() || !Line.IsNumeric())
		{
			return SetLdtError(OutError, FString::Printf(
				TEXT("LDT : champ '%s' invalide ('%s')"), *What, *Line));
		}
		OutValue = FCString::Atof(*Line);
		if (!FMath::IsFinite(OutValue))
		{
			return SetLdtError(OutError, FString::Printf(TEXT("LDT : champ '%s' non fini"), *What));
		}
		return true;
	}

	bool ParseLineInt(const FString& Line, const FString& What, int32& OutValue, FString& OutError)
	{
		float Value = 0.f;
		if (!ParseLineFloat(Line, What, Value, OutError))
		{
			return false;
		}
		OutValue = FMath::RoundToInt(Value);
		return true;
	}

	/** Repli d'un azimut dans le domaine stocke (0..90 pour les symetries compressees). */
	float FoldAngle(int32 Symmetry, float Angle)
	{
		float Value = FMath::Fmod(Angle, 360.f);
		if (Value < 0.f)
		{
			Value += 360.f;
		}
		switch (Symmetry)
		{
		case 2:
			return Value <= 180.f ? Value : 360.f - Value;
		case 3:
		{
			float Delta = FMath::Fmod(Value - 90.f + 180.f, 360.f);
			if (Delta < 0.f)
			{
				Delta += 360.f;
			}
			Delta -= 180.f;
			return FMath::Abs(Delta);
		}
		case 4:
			return Value <= 90.f ? Value : (Value <= 180.f ? 180.f - Value
				: (Value <= 270.f ? Value - 180.f : 360.f - Value));
		default:
			return Value;
		}
	}
}

bool FScenoLdtParser::ParseFile(const FString& FilePath, FScenoPhotometricProfile& OutProfile, FString& OutError)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *FilePath))
	{
		return SetLdtError(OutError, FString::Printf(TEXT("LDT : lecture impossible de '%s'"), *FilePath));
	}
	return ParseString(Text, FilePath, OutProfile, OutError);
}

bool FScenoLdtParser::ParseString(const FString& Text, const FString& SourceName,
	FScenoPhotometricProfile& OutProfile, FString& OutError)
{
	OutProfile = FScenoPhotometricProfile();
	OutProfile.SourceFile = SourceName;
	FLdtLines Reader(Text);

	// 12 lignes d'identification (format positionnel : une ligne vide reste une ligne).
	FString Company;
	FString Line;
	int32 TypeIndicator = 0;
	int32 Symmetry = 0;
	int32 CPlaneCount = 0;
	int32 DistanceCm = 0;
	int32 GammaCount = 0;
	float GammaStep = 0.f;
	FString ReportIndicator;
	FString LuminaireName;
	FString LuminaireNumber;
	FString FileNameField;
	FString DateField;
	if (!Reader.NextLine(Company))
	{
		return SetLdtError(OutError, TEXT("LDT : fichier vide"));
	}
	if (!Reader.NextLine(Line) || !ParseLineInt(Line, TEXT("indicateur de type"), TypeIndicator, OutError)
		|| !Reader.NextLine(Line) || !ParseLineInt(Line, TEXT("indicateur de symetrie"), Symmetry, OutError)
		|| !Reader.NextLine(Line) || !ParseLineInt(Line, TEXT("nombre de plans C"), CPlaneCount, OutError)
		|| !Reader.NextLine(Line) || !ParseLineInt(Line, TEXT("distance de mesure"), DistanceCm, OutError)
		|| !Reader.NextLine(Line) || !ParseLineInt(Line, TEXT("nombre de gammas"), GammaCount, OutError)
		|| !Reader.NextLine(Line) || !ParseLineFloat(Line, TEXT("pas gamma"), GammaStep, OutError)
		|| !Reader.NextLine(ReportIndicator)
		|| !Reader.NextLine(LuminaireName)
		|| !Reader.NextLine(LuminaireNumber)
		|| !Reader.NextLine(FileNameField)
		|| !Reader.NextLine(DateField))
	{
		if (OutError.IsEmpty())
		{
			OutError = TEXT("LDT : en-tete incomplet");
		}
		return false;
	}
	if (Symmetry < 0 || Symmetry > 4)
	{
		return SetLdtError(OutError, FString::Printf(TEXT("LDT : symetrie inconnue (%d)"), Symmetry));
	}
	if (CPlaneCount < 1 || CPlaneCount > 20000 || GammaCount < 2 || GammaCount > 20000)
	{
		return SetLdtError(OutError, FString::Printf(
			TEXT("LDT : nombre d'angles invalide (%d plans C, %d gammas)"), CPlaneCount, GammaCount));
	}
	if (TypeIndicator < 1 || TypeIndicator > 3)
	{
		return SetLdtError(OutError, TEXT("LDT : indicateur de type inconnu"));
	}

	// 9 lignes de geometrie, puis 4 lignes de facteurs photometriques.
	for (int32 Index = 0; Index < 9 + 4; ++Index)
	{
		if (!Reader.NextLine(Line))
		{
			return SetLdtError(OutError, TEXT("LDT : geometrie ou facteurs manquants"));
		}
	}

	int32 LampSetCount = 0;
	if (!Reader.NextLine(Line) || !ParseLineInt(Line, TEXT("nombre de jeux de lampes"), LampSetCount, OutError))
	{
		return false;
	}
	if (LampSetCount < 1 || LampSetCount > 20)
	{
		return SetLdtError(OutError, FString::Printf(TEXT("LDT : %d jeux de lampes invalides"), LampSetCount));
	}

	float TotalFluxLm = 0.f;
	float ColorTemperatureK = 6500.f;
	for (int32 Set = 0; Set < LampSetCount; ++Set)
	{
		FString LampCountLine;
		FString LampType;
		FString FluxLine;
		FString CctLine;
		FString CriLine;
		FString WattLine;
		if (!Reader.NextLine(LampCountLine) || !Reader.NextLine(LampType)
			|| !Reader.NextLine(FluxLine) || !Reader.NextLine(CctLine)
			|| !Reader.NextLine(CriLine) || !Reader.NextLine(WattLine))
		{
			return SetLdtError(OutError, TEXT("LDT : jeu de lampes incomplet"));
		}
		int32 LampCount = 0;
		float LampFlux = 0.f;
		int32 Cct = 0;
		if (!ParseLineInt(LampCountLine, TEXT("nombre de lampes"), LampCount, OutError)
			|| !ParseLineFloat(FluxLine, TEXT("flux par lampe"), LampFlux, OutError)
			|| !ParseLineInt(CctLine, TEXT("temperature de couleur"), Cct, OutError))
		{
			return false;
		}
		TotalFluxLm += LampFlux * static_cast<float>(FMath::Max(1, LampCount));
		if (Set == 0 && Cct > 0)
		{
			ColorTemperatureK = static_cast<float>(Cct);
		}
	}
	if (TotalFluxLm <= 0.f)
	{
		return SetLdtError(OutError, TEXT("LDT : flux total nul ou invalide"));
	}

	// 10 rapports de rendu : non utilises en v1.
	for (int32 Index = 0; Index < 10; ++Index)
	{
		if (!Reader.NextLine(Line))
		{
			return SetLdtError(OutError, TEXT("LDT : rapports de rendu manquants"));
		}
	}

	TArray<float> CAngles;
	TArray<float> GammaAngles;
	if (!Reader.NextNumbers(CPlaneCount, CAngles, TEXT("angles C"), OutError)
		|| !Reader.NextNumbers(GammaCount, GammaAngles, TEXT("angles gamma"), OutError))
	{
		return false;
	}

	int32 StoredRows = CPlaneCount;
	switch (Symmetry)
	{
	case 1: StoredRows = 1; break;
	case 2:
	case 3: StoredRows = CPlaneCount / 2 + 1; break;
	case 4: StoredRows = CPlaneCount / 4 + 1; break;
	default: break;
	}

	TArray<float> RawIntensities;
	if (!Reader.NextNumbers(StoredRows * GammaCount, RawIntensities,
		TEXT("matrice d'intensites"), OutError))
	{
		return false;
	}
	for (const float Value : RawIntensities)
	{
		if (Value < 0.f)
		{
			return SetLdtError(OutError, TEXT("LDT : intensite negative dans la matrice"));
		}
	}

	for (int32 Index = 1; Index < CAngles.Num(); ++Index)
	{
		if (!(CAngles[Index] > CAngles[Index - 1]))
		{
			return SetLdtError(OutError, TEXT("LDT : angles C non croissants"));
		}
	}
	for (int32 Index = 1; Index < GammaAngles.Num(); ++Index)
	{
		if (!(GammaAngles[Index] > GammaAngles[Index - 1]))
		{
			return SetLdtError(OutError, TEXT("LDT : angles gamma non croissants"));
		}
	}
	if (GammaAngles[0] < -0.001f || GammaAngles.Last() > 180.001f)
	{
		return SetLdtError(OutError, TEXT("LDT : angles gamma hors de [0, 180] degres"));
	}

	const float CandelaScale = TotalFluxLm / 1000.f;
	TArray<float> Candela;
	Candela.SetNumZeroed(CPlaneCount * GammaCount);
	for (int32 Plane = 0; Plane < CPlaneCount; ++Plane)
	{
		const float Folded = FoldAngle(Symmetry, CAngles[Plane]);
		// Le domaine stocke est porte par les premiers plans C du fichier.
		int32 BestRow = 0;
		float BestDelta = TNumericLimits<float>::Max();
		for (int32 Row = 0; Row < StoredRows; ++Row)
		{
			const float Candidate = CAngles[FMath::Min(Row, CAngles.Num() - 1)];
			const float Delta = FMath::Abs(Candidate - Folded);
			if (Delta < BestDelta)
			{
				BestDelta = Delta;
				BestRow = Row;
			}
		}
		for (int32 Gamma = 0; Gamma < GammaCount; ++Gamma)
		{
			Candela[Plane * GammaCount + Gamma] =
				RawIntensities[BestRow * GammaCount + Gamma] * CandelaScale;
		}
	}

	OutProfile.VerticalAnglesDeg = MoveTemp(GammaAngles);
	OutProfile.HorizontalAnglesDeg = MoveTemp(CAngles);
	OutProfile.Candela = MoveTemp(Candela);
	OutProfile.LuminousFluxLm = TotalFluxLm;
	OutProfile.ColorTemperatureK = ColorTemperatureK;
	OutProfile.AppliedMultiplier = CandelaScale;
	OutProfile.Name = LuminaireName.IsEmpty() ? FPaths::GetBaseFilename(SourceName) : LuminaireName;
	OutProfile.Manufacturer = Company;
	switch (Symmetry)
	{
	case 1: OutProfile.Symmetry = EScenoPhotoSymmetry::Rotational; break;
	case 2: OutProfile.Symmetry = EScenoPhotoSymmetry::PlaneC0C180; break;
	case 3: OutProfile.Symmetry = EScenoPhotoSymmetry::PlaneC90C270; break;
	case 4: OutProfile.Symmetry = EScenoPhotoSymmetry::Quadrant; break;
	default: OutProfile.Symmetry = EScenoPhotoSymmetry::None; break;
	}

	if (!OutProfile.IsValid(OutError))
	{
		return false;
	}
	OutProfile.ComputeBeamFieldAngles();
	OutError.Reset();
	return true;
}
