// Copyright Epic Games, Inc. All Rights Reserved.

#include "Photo/IesParser.h"

#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	bool SetError(FString& OutError, const FString& Message)
	{
		OutError = Message;
		return false;
	}

	/** Token numerique fini (accepte les notations 1.0e3). */
	bool ParseFloatToken(const FString& Token, float& OutValue)
	{
		if (Token.IsEmpty() || !Token.IsNumeric())
		{
			return false;
		}
		OutValue = FCString::Atof(*Token);
		return FMath::IsFinite(OutValue);
	}

	int32 InferSymmetry(const TArray<float>& HorizontalAngles)
	{
		if (HorizontalAngles.Num() <= 1)
		{
			return 1; // revolution
		}
		const float First = HorizontalAngles[0];
		const float Last = HorizontalAngles.Last();
		if (Last <= 90.001f)
		{
			return 4; // quadrant
		}
		if (First >= 89.999f && Last <= 270.001f)
		{
			return 3; // plan C90-C270
		}
		if (Last <= 180.001f)
		{
			return 2; // plan C0-C180
		}
		return 0; // plans complets
	}
}

bool FScenoIesParser::ParseFile(const FString& FilePath, FScenoPhotometricProfile& OutProfile, FString& OutError)
{
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *FilePath))
	{
		return SetError(OutError, FString::Printf(TEXT("IES : lecture impossible de '%s'"), *FilePath));
	}
	return ParseString(Text, FilePath, OutProfile, OutError);
}

bool FScenoIesParser::ParseString(const FString& Text, const FString& SourceName,
	FScenoPhotometricProfile& OutProfile, FString& OutError)
{
	OutProfile = FScenoPhotometricProfile();
	OutProfile.SourceFile = SourceName;

	FString Normalized = Text;
	Normalized.RemoveFromStart(TEXT("\xFEFF"));
	Normalized.ReplaceInline(TEXT("\r\n"), TEXT("\n"));
	Normalized.ReplaceInline(TEXT("\r"), TEXT("\n"));

	TArray<FString> Lines;
	Normalized.ParseIntoArrayLines(Lines, false);

	int32 HeaderIndex = INDEX_NONE;
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		if (!Lines[Index].TrimStartAndEnd().IsEmpty())
		{
			HeaderIndex = Index;
			break;
		}
	}
	if (HeaderIndex == INDEX_NONE)
	{
		return SetError(OutError, TEXT("IES : fichier vide"));
	}
	const FString HeaderLine = Lines[HeaderIndex].TrimStartAndEnd();
	if (!HeaderLine.StartsWith(TEXT("IESNA"), ESearchCase::IgnoreCase))
	{
		return SetError(OutError, FString::Printf(
			TEXT("IES : en-tete IESNA absent (premiere ligne : '%s')"), *HeaderLine.Left(60)));
	}

	TMap<FString, FString> Keywords;
	int32 TiltIndex = INDEX_NONE;
	FString TiltValue;
	for (int32 Index = HeaderIndex + 1; Index < Lines.Num(); ++Index)
	{
		const FString Line = Lines[Index].TrimStartAndEnd();
		if (Line.IsEmpty())
		{
			continue;
		}
		if (Line.StartsWith(TEXT("TILT="), ESearchCase::IgnoreCase))
		{
			TiltIndex = Index;
			TiltValue = Line.RightChop(5).TrimStartAndEnd();
			break;
		}
		if (Line.StartsWith(TEXT("[")))
		{
			const int32 Close = Line.Find(TEXT("]"));
			if (Close > 1)
			{
				const FString Key = Line.Mid(1, Close - 1).ToUpper();
				const FString Value = Line.Mid(Close + 1).TrimStartAndEnd();
				Keywords.Add(Key, Value);
			}
		}
	}
	if (TiltIndex == INDEX_NONE)
	{
		return SetError(OutError, TEXT("IES : ligne TILT absente"));
	}
	if (!TiltValue.Equals(TEXT("NONE"), ESearchCase::IgnoreCase)
		&& !TiltValue.Equals(TEXT("INCLUDE"), ESearchCase::IgnoreCase))
	{
		return SetError(OutError, FString::Printf(
			TEXT("IES : TILT externe '%s' non supporte (donnees hors fichier)"), *TiltValue));
	}

	TArray<FString> Tokens;
	for (int32 Index = TiltIndex + 1; Index < Lines.Num(); ++Index)
	{
		const FString Line = Lines[Index].TrimStartAndEnd();
		if (!Line.IsEmpty())
		{
			TArray<FString> LineTokens;
			Line.ParseIntoArrayWS(LineTokens);
			Tokens.Append(LineTokens);
		}
	}

	int32 Cursor = 0;
	auto NeedTokens = [&Tokens, &Cursor, &OutError](int32 Count, const TCHAR* What) -> bool
	{
		if (Tokens.Num() - Cursor < Count)
		{
			return SetError(OutError, FString::Printf(
				TEXT("IES : fichier tronque (%s : %d valeurs manquantes)"), What, Count - (Tokens.Num() - Cursor)));
		}
		return true;
	};

	if (TiltValue.Equals(TEXT("INCLUDE"), ESearchCase::IgnoreCase))
	{
		if (!NeedTokens(2, TEXT("en-tete TILT")))
		{
			return false;
		}
		float Geometry = 0.f;
		float NumPairs = 0.f;
		if (!ParseFloatToken(Tokens[Cursor], Geometry) || !ParseFloatToken(Tokens[Cursor + 1], NumPairs)
			|| NumPairs < 0.f || NumPairs > 10000.f)
		{
			return SetError(OutError, TEXT("IES : bloc TILT=INCLUDE invalide"));
		}
		Cursor += 2;
		const int32 PairCount = FMath::RoundToInt(NumPairs);
		if (!NeedTokens(2 * PairCount, TEXT("facteurs TILT")))
		{
			return false;
		}
		Cursor += 2 * PairCount;
	}

	if (!NeedTokens(10, TEXT("ligne de caracteristiques")))
	{
		return false;
	}

	float LampCountValue = 0.f;
	float LumensPerLamp = 0.f;
	float Multiplier = 0.f;
	float VerticalCountValue = 0.f;
	float HorizontalCountValue = 0.f;
	float PhotometricType = 0.f;
	float UnitsType = 0.f;
	float Width = 0.f;
	float Length = 0.f;
	float Height = 0.f;
	const FString* Fields[10] = {
		&Tokens[Cursor], &Tokens[Cursor + 1], &Tokens[Cursor + 2], &Tokens[Cursor + 3], &Tokens[Cursor + 4],
		&Tokens[Cursor + 5], &Tokens[Cursor + 6], &Tokens[Cursor + 7], &Tokens[Cursor + 8], &Tokens[Cursor + 9] };
	float* Targets[10] = {
		&LampCountValue, &LumensPerLamp, &Multiplier, &VerticalCountValue, &HorizontalCountValue,
		&PhotometricType, &UnitsType, &Width, &Length, &Height };
	for (int32 Field = 0; Field < 10; ++Field)
	{
		if (!ParseFloatToken(*Fields[Field], *Targets[Field]))
		{
			return SetError(OutError, FString::Printf(
				TEXT("IES : ligne de caracteristiques invalide (valeur '%s')"), **Fields[Field]));
		}
	}
	Cursor += 10;

	const int32 LampCount = FMath::RoundToInt(LampCountValue);
	const int32 NumVertical = FMath::RoundToInt(VerticalCountValue);
	const int32 NumHorizontal = FMath::RoundToInt(HorizontalCountValue);
	if (LampCount < 1)
	{
		return SetError(OutError, TEXT("IES : nombre de lampes invalide"));
	}
	if (Multiplier <= 0.f)
	{
		return SetError(OutError, TEXT("IES : multiplicateur invalide (doit etre > 0)"));
	}
	if (NumVertical < 2 || NumVertical > 20000 || NumHorizontal < 1 || NumHorizontal > 20000)
	{
		return SetError(OutError, FString::Printf(
			TEXT("IES : nombre d'angles invalide (%d verticaux, %d horizontaux)"), NumVertical, NumHorizontal));
	}
	if (FMath::RoundToInt(PhotometricType) < 1 || FMath::RoundToInt(PhotometricType) > 3)
	{
		return SetError(OutError, TEXT("IES : type photometrique inconnu (attendu 1, 2 ou 3)"));
	}
	if (FMath::RoundToInt(UnitsType) < 1 || FMath::RoundToInt(UnitsType) > 2)
	{
		return SetError(OutError, TEXT("IES : unites inconnues (attendu 1 = pieds, 2 = metres)"));
	}

	// Ligne ballast : facteur, usage futur, puissance (3 nombres).
	if (!NeedTokens(3, TEXT("ligne ballast")))
	{
		return false;
	}
	for (int32 Index = 0; Index < 3; ++Index)
	{
		float Ignored = 0.f;
		if (!ParseFloatToken(Tokens[Cursor + Index], Ignored))
		{
			return SetError(OutError, TEXT("IES : ligne ballast invalide"));
		}
	}
	Cursor += 3;

	const int32 AngleCount = NumVertical + NumHorizontal;
	const int32 CandelaCount = NumVertical * NumHorizontal;
	if (!NeedTokens(AngleCount + CandelaCount, TEXT("angles et intensites")))
	{
		return false;
	}

	TArray<float> VerticalAngles;
	TArray<float> HorizontalAngles;
	TArray<float> Candela;
	VerticalAngles.Reserve(NumVertical);
	HorizontalAngles.Reserve(NumHorizontal);
	Candela.Reserve(CandelaCount);
	for (int32 Index = 0; Index < AngleCount; ++Index, ++Cursor)
	{
		float Value = 0.f;
		if (!ParseFloatToken(Tokens[Cursor], Value))
		{
			return SetError(OutError, FString::Printf(
				TEXT("IES : angle invalide a la position %d ('%s')"), Index + 1, *Tokens[Cursor]));
		}
		if (Index < NumVertical)
		{
			VerticalAngles.Add(Value);
		}
		else
		{
			HorizontalAngles.Add(Value);
		}
	}
	for (int32 Index = 0; Index < CandelaCount; ++Index, ++Cursor)
	{
		float Value = 0.f;
		if (!ParseFloatToken(Tokens[Cursor], Value))
		{
			return SetError(OutError, FString::Printf(
				TEXT("IES : intensite invalide a la position %d ('%s')"), Index + 1, *Tokens[Cursor]));
		}
		if (Value < 0.f)
		{
			return SetError(OutError, FString::Printf(
				TEXT("IES : intensite negative a la position %d"), Index + 1));
		}
		Candela.Add(Value * Multiplier);
	}

	for (int32 Index = 1; Index < VerticalAngles.Num(); ++Index)
	{
		if (!(VerticalAngles[Index] > VerticalAngles[Index - 1]))
		{
			return SetError(OutError, TEXT("IES : angles verticaux non croissants"));
		}
	}
	for (int32 Index = 1; Index < HorizontalAngles.Num(); ++Index)
	{
		if (!(HorizontalAngles[Index] > HorizontalAngles[Index - 1]))
		{
			return SetError(OutError, TEXT("IES : angles horizontaux non croissants"));
		}
	}
	if (VerticalAngles[0] < -0.001f || VerticalAngles.Last() > 180.001f)
	{
		return SetError(OutError, TEXT("IES : angles verticaux hors de [0, 180] degres"));
	}

	OutProfile.VerticalAnglesDeg = MoveTemp(VerticalAngles);
	OutProfile.HorizontalAnglesDeg = MoveTemp(HorizontalAngles);
	OutProfile.Candela = MoveTemp(Candela);
	OutProfile.AppliedMultiplier = Multiplier;
	OutProfile.Symmetry = static_cast<EScenoPhotoSymmetry>(InferSymmetry(OutProfile.HorizontalAnglesDeg));

	if (!OutProfile.IsValid(OutError))
	{
		return false;
	}

	OutProfile.LuminousFluxLm = LumensPerLamp < 0.f
		? OutProfile.EstimateFluxLm()
		: LumensPerLamp * static_cast<float>(LampCount);

	if (const FString* Cct = Keywords.Find(TEXT("CCT")))
	{
		float Parsed = 0.f;
		if (ParseFloatToken(Cct->TrimStartAndEnd(), Parsed) && Parsed > 0.f)
		{
			OutProfile.ColorTemperatureK = Parsed;
		}
	}

	if (const FString* Luminaire = Keywords.Find(TEXT("LUMINAIRE")))
	{
		OutProfile.Name = *Luminaire;
	}
	else if (const FString* Catalog = Keywords.Find(TEXT("LUMCAT")))
	{
		OutProfile.Name = *Catalog;
	}
	if (OutProfile.Name.IsEmpty())
	{
		OutProfile.Name = FPaths::GetBaseFilename(SourceName);
	}
	if (const FString* Manufacturer = Keywords.Find(TEXT("MANUFAC")))
	{
		OutProfile.Manufacturer = *Manufacturer;
	}

	OutProfile.ComputeBeamFieldAngles();
	OutError.Reset();
	return true;
}
