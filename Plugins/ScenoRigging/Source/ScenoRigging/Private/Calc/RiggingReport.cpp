// Copyright Epic Games, Inc. All Rights Reserved.

#include "Calc/ScenoRiggingReport.h"

#include "HAL/FileManager.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"

namespace
{
	constexpr double PageWidthPt = 595.276;  // A4 portrait
	constexpr double PageHeightPt = 841.89;
	constexpr double MarginPt = 40.0;
	constexpr double LineHeightPt = 11.0;
	constexpr double FontSizePt = 8.0;
	constexpr int32 MaxLineCharacters = 108;
	constexpr int32 LinesPerPage = 69;

	/** Nombre avec un point decimal, quel que soit le locale du poste. */
	FString Num(double Value, int32 Digits = 1)
	{
		FString Text = FString::Printf(TEXT("%.*f"), Digits, Value);
		Text.ReplaceInline(TEXT(","), TEXT("."));
		return Text;
	}

	FString EscapePdf(const FString& Text)
	{
		FString Escaped;
		for (const TCHAR Character : Text)
		{
			if (Character == TEXT('(') || Character == TEXT(')') || Character == TEXT('\\'))
			{
				Escaped.AppendChar(TEXT('\\'));
				Escaped.AppendChar(Character);
			}
			else if (Character >= 32 && Character < 127)
			{
				Escaped.AppendChar(Character);
			}
			else
			{
				Escaped.AppendChar(TEXT('?'));
			}
		}
		return Escaped;
	}

	/** Decoupe une ligne trop longue sur le dernier espace avant la limite. */
	void WrapLine(const FString& Line, TArray<FString>& OutLines)
	{
		if (Line.Len() <= MaxLineCharacters)
		{
			OutLines.Add(Line);
			return;
		}

		FString Remaining = Line;
		while (Remaining.Len() > MaxLineCharacters)
		{
			int32 Cut = INDEX_NONE;
			Remaining.FindLastChar(TEXT(' '), Cut);
			if (Cut <= 0 || Cut > MaxLineCharacters)
			{
				Cut = MaxLineCharacters;
			}
			OutLines.Add(Remaining.Left(Cut));
			Remaining = Remaining.Mid(Cut).TrimStartAndEnd();
		}
		OutLines.Add(Remaining);
	}

	void AppendUtf8(TArray<uint8>& Bytes, const FString& Text)
	{
		const FTCHARToUTF8 Converted(*Text);
		Bytes.Append(reinterpret_cast<const uint8*>(Converted.Get()), Converted.Length());
	}

	bool SaveUtf8Bom(const FString& Content, const FString& Path, FString& OutError)
	{
		TArray<uint8> Bytes;
		Bytes.Add(0xEF);
		Bytes.Add(0xBB);
		Bytes.Add(0xBF);
		AppendUtf8(Bytes, Content);
		if (!FFileHelper::SaveArrayToFile(Bytes, *Path))
		{
			OutError = FString::Printf(TEXT("ecriture impossible : %s"), *Path);
			return false;
		}
		return true;
	}

	FString CsvEscape(const FString& Value, TCHAR Separator)
	{
		const FString SeparatorText = FString::Chr(Separator);
		if (Value.Contains(SeparatorText) || Value.Contains(TEXT("\"")) || Value.Contains(TEXT("\n"))
			|| Value.Contains(TEXT("\r")))
		{
			FString Escaped = Value;
			Escaped.ReplaceInline(TEXT("\""), TEXT("\"\""));
			return TEXT("\"") + Escaped + TEXT("\"");
		}
		return Value;
	}

	FString RecommendationFor(const FString& Code)
	{
		if (Code == TEXT("TRUSS_STRESS"))
		{
			return TEXT("reduire la charge de la travee ou choisir une section de resistance superieure.");
		}
		if (Code == TEXT("TRUSS_DEFLECTION"))
		{
			return TEXT("ajouter un point d'appui intermediaire ou une section plus rigide (fleche de service).");
		}
		if (Code == TEXT("TRUSS_UNIFORM") || Code == TEXT("TRUSS_POINT"))
		{
			return TEXT("repartir les masses sur la longueur du pont, ou utiliser un pont de capacite superieure.");
		}
		if (Code == TEXT("HOIST_OVERLOAD") || Code == TEXT("HOIST_MARGIN"))
		{
			return TEXT("augmenter la capacite du point de levage ou repartir la charge sur un point voisin.");
		}
		return FString();
	}
}

const TCHAR* ScenoRiggingReport::Disclaimer()
{
	return TEXT("Outil d'aide a la decision - validation par un bureau d'etudes obligatoire.");
}

void ScenoRiggingReport::BuildLines(const FScenoStructure& Structure, const FScenoStructureResult& Result,
	const FString& ProjectName, TArray<FString>& OutLines)
{
	OutLines.Reset();

	OutLines.Add(TEXT("RAPPORT DE CALCUL STATIQUE - RIGGING"));
	OutLines.Add(FString::Printf(TEXT("Structure : %s"), *Structure.Name));
	if (!ProjectName.IsEmpty())
	{
		OutLines.Add(FString::Printf(TEXT("Projet    : %s"), *ProjectName));
	}
	OutLines.Add(FString::Printf(TEXT("Date      : %s"), *FDateTime::Now().ToString(TEXT("%Y-%m-%d %H:%M"))));
	OutLines.Add(TEXT(""));
	OutLines.Add(TEXT("AVERTISSEMENT"));
	OutLines.Add(Disclaimer());
	OutLines.Add(TEXT("Les caracteristiques constructeur (E, I, W, contraintes, capacites) sont saisies"));
	OutLines.Add(TEXT("manuellement : aucune valeur par defaut n'est inventee par le logiciel."));
	OutLines.Add(TEXT(""));
	OutLines.Add(TEXT("1. HYPOTHESES DE CALCUL"));
	OutLines.Add(TEXT("- Poutres isostatiques sur deux appuis simples, petites deformations (v1)."));
	OutLines.Add(TEXT("- Pesanteur 9,80665 m/s2 : les masses sont converties en kgf."));
	OutLines.Add(TEXT("- Contrainte : sigma = M / W, avec M en N.mm et W en mm3 (MPa)."));
	OutLines.Add(TEXT("- Fleche : superposition analytique des charges ponctuelles et du poids propre."));
	OutLines.Add(TEXT("- Poids propre compte dans les reactions, le moment et la fleche."));

	// Categories effectivement utilisees, avec leur coefficient minimal.
	TArray<EScenoRiggingCategory> Categories;
	for (const FScenoTrussSpan& Span : Structure.Spans)
	{
		if (!Categories.Contains(Span.Category))
		{
			Categories.Add(Span.Category);
		}
	}
	for (const FScenoHoistPoint& Hoist : Structure.Hoists)
	{
		if (!Categories.Contains(Hoist.Category))
		{
			Categories.Add(Hoist.Category);
		}
	}
	for (const EScenoRiggingCategory Category : Categories)
	{
		OutLines.Add(FString::Printf(TEXT("- %s : coefficient minimal %.0f:1, alerte orange sous %.2f:1"),
			*ScenoSafetyFactors::CategoryLabel(Category), ScenoSafetyFactors::MinimumFor(Category),
			ScenoSafetyFactors::WarningThresholdFor(Category)));
	}
	OutLines.Add(TEXT(""));

	OutLines.Add(TEXT("2. SECTIONS (saisie constructeur)"));
	OutLines.Add(FString::Printf(TEXT("%-14s %10s %10s %10s %12s %10s"),
		TEXT("Section"), TEXT("E MPa"), TEXT("I cm4"), TEXT("W cm3"), TEXT("sigma MPa"), TEXT("kg/m")));
	for (const FScenoTrussSection& Section : Structure.Sections)
	{
		OutLines.Add(FString::Printf(TEXT("%-14s %10s %10s %10s %12s %10s"),
			*Section.Id, *Num(Section.YoungModulusMPa, 0), *Num(Section.InertiaCm4, 0),
			*Num(Section.SectionModulusCm3, 1), *Num(Section.AllowableStressMPa, 1),
			*Num(Section.SelfWeightKgPerM, 2)));
	}
	OutLines.Add(TEXT(""));

	OutLines.Add(TEXT("3. TRAVEES"));
	OutLines.Add(FString::Printf(TEXT("%-8s %7s %8s %9s %9s %9s %7s %9s %7s %8s %7s %6s %9s"),
		TEXT("Pont"), TEXT("L m"), TEXT("RA kg"), TEXT("RB kg"), TEXT("M kgm"), TEXT("xM m"),
		TEXT("f mm"), TEXT("xf m"), TEXT("s MPa"), TEXT("taux %"), TEXT("coef"), TEXT(""), TEXT("etat")));
	for (const FScenoSpanResult& Span : Result.Spans)
	{
		OutLines.Add(FString::Printf(TEXT("%-8s %7s %8s %9s %9s %9s %7s %9s %7s %8s %7s %6s %9s"),
			*Span.SpanId, *Num(Span.LengthM, 2), *Num(Span.ReactionAKg, 1), *Num(Span.ReactionBKg, 1),
			*Num(Span.MaxMomentKgM, 1), *Num(Span.MaxMomentPositionM, 2), *Num(Span.MaxDeflectionMm, 1),
			*Num(Span.MaxDeflectionPositionM, 2), *Num(Span.MaxStressMPa, 1), *Num(Span.Utilization * 100.0, 0),
			*Num(Span.SafetyFactor, 2), TEXT(""), *ScenoSafetyFactors::StatusLabel(Span.Status)));
	}
	OutLines.Add(TEXT(""));

	OutLines.Add(TEXT("4. POINTS DE LEVAGE"));
	OutLines.Add(FString::Printf(TEXT("%-10s %10s %12s %10s %7s %10s"),
		TEXT("Point"), TEXT("charge kg"), TEXT("capacite kg"), TEXT("marge kg"), TEXT("coef"), TEXT("etat")));
	for (const FScenoHoistResult& Hoist : Result.Hoists)
	{
		OutLines.Add(FString::Printf(TEXT("%-10s %10s %12s %10s %7s %10s"),
			*(Hoist.Name.IsEmpty() ? Hoist.HoistId : Hoist.Name), *Num(Hoist.LoadKg, 1),
			*Num(Hoist.CapacityKg, 1), *Num(Hoist.MarginKg, 1), *Num(Hoist.SafetyFactor, 2),
			*ScenoSafetyFactors::StatusLabel(Hoist.Status)));
	}
	OutLines.Add(TEXT(""));

	OutLines.Add(TEXT("5. ALERTES"));
	if (Result.Alerts.Num() == 0)
	{
		OutLines.Add(TEXT("Aucune alerte : tous les criteres renseignes sont satisfaits."));
	}
	for (const FScenoRiggingAlert& Alert : Result.Alerts)
	{
		OutLines.Add(FString::Printf(TEXT("[%s] %s - %s : %s"), *ScenoSafetyFactors::StatusLabel(Alert.Severity),
			*Alert.Code, *Alert.TargetId, *Alert.Message));
	}
	OutLines.Add(TEXT(""));

	OutLines.Add(TEXT("6. RECOMMANDATIONS"));
	TArray<FString> RecommendationCodes;
	for (const FScenoRiggingAlert& Alert : Result.Alerts)
	{
		if (RecommendationCodes.Contains(Alert.Code))
		{
			continue;
		}
		const FString Recommendation = RecommendationFor(Alert.Code);
		if (!Recommendation.IsEmpty())
		{
			RecommendationCodes.Add(Alert.Code);
			OutLines.Add(FString::Printf(TEXT("- %s"), *Recommendation));
		}
	}
	if (RecommendationCodes.Num() == 0)
	{
		OutLines.Add(TEXT("- Aucune action requise dans les hypotheses de calcul ci-dessus."));
	}
	OutLines.Add(TEXT(""));

	OutLines.Add(TEXT("7. SYNTHESE"));
	OutLines.Add(FString::Printf(TEXT("%d travee(s), %d point(s) de levage, charge totale %.1f kg."),
		Result.Spans.Num(), Result.Hoists.Num(), Result.TotalLoadKg));
	OutLines.Add(FString::Printf(TEXT("Taux d'utilisation maximal : %.0f %% (coefficient %.2f:1)."),
		Result.MaxUtilization * 100.0,
		Result.MaxUtilization > 0.0 ? 1.0 / Result.MaxUtilization : 0.0));
	OutLines.Add(FString::Printf(TEXT("Alertes : %d rouge(s), %d orange(s)."),
		Result.NumCritical, Result.NumWarnings));
	OutLines.Add(TEXT("Fin du rapport."));
}

bool ScenoRiggingReport::WritePdf(const FScenoStructure& Structure, const FScenoStructureResult& Result,
	const FString& ProjectName, const FString& Path, FString& OutError)
{
	TArray<FString> Lines;
	BuildLines(Structure, Result, ProjectName, Lines);

	TArray<FString> Wrapped;
	for (const FString& Line : Lines)
	{
		WrapLine(Line, Wrapped);
	}

	const int32 PageCount = FMath::Max(1, FMath::DivideAndRoundUp(Wrapped.Num(), LinesPerPage));
	TArray<FString> PageContents;
	PageContents.Reserve(PageCount);
	for (int32 PageIndex = 0; PageIndex < PageCount; ++PageIndex)
	{
		FString Content;
		Content += FString::Printf(TEXT("BT /F1 %.2f Tf %.3f TL 1 0 0 1 %.3f %.3f Tm\n"),
			FontSizePt, LineHeightPt, MarginPt, PageHeightPt - MarginPt);
		const int32 First = PageIndex * LinesPerPage;
		const int32 Last = FMath::Min(First + LinesPerPage, Wrapped.Num());
		for (int32 Index = First; Index < Last; ++Index)
		{
			Content += FString::Printf(TEXT("(%s) Tj T*\n"), *EscapePdf(Wrapped[Index]));
		}
		Content += TEXT("ET\n");
		PageContents.Add(MoveTemp(Content));
	}

	// Objets : catalog, pages, (page + flux) par page, police, metadonnees.
	const int32 FontObjectIndex = 2 + PageCount * 2;
	const int32 InfoObjectIndex = FontObjectIndex + 1;
	TArray<FString> Objects;
	Objects.SetNum(InfoObjectIndex + 1);

	FString Kids;
	for (int32 PageIndex = 0; PageIndex < PageCount; ++PageIndex)
	{
		const int32 PageObject = 2 + PageIndex * 2;
		const int32 ContentObject = PageObject + 1;
		Kids += FString::Printf(TEXT("%d 0 R "), PageObject + 1);
		Objects[PageObject] = FString::Printf(
			TEXT("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %.3f %.3f] ")
			TEXT("/Resources << /Font << /F1 %d 0 R >> >> /Contents %d 0 R >>"),
			PageWidthPt, PageHeightPt, FontObjectIndex + 1, ContentObject + 1);

		const FTCHARToUTF8 Utf8(*PageContents[PageIndex]);
		Objects[ContentObject] = FString::Printf(TEXT("<< /Length %d >>\nstream\n%s\nendstream"),
			Utf8.Length(), *PageContents[PageIndex]);
	}

	Objects[0] = TEXT("<< /Type /Catalog /Pages 2 0 R >>");
	Objects[1] = FString::Printf(TEXT("<< /Type /Pages /Kids [%s] /Count %d >>"), *Kids, PageCount);
	Objects[FontObjectIndex] = TEXT("<< /Type /Font /Subtype /Type1 /BaseFont /Courier /Encoding /WinAnsiEncoding >>");
	Objects[InfoObjectIndex] = FString::Printf(
		TEXT("<< /Title (%s) /Author (%s) /Subject (Rapport de calcul rigging) >>"),
		*EscapePdf(FString::Printf(TEXT("ScenoSuite - Rapport de calcul %s"), *Structure.Name)),
		*EscapePdf(TEXT("ScenoSuite")));

	TArray<uint8> Bytes;
	AppendUtf8(Bytes, TEXT("%PDF-1.4\n"));

	TArray<int32> Offsets;
	for (int32 Index = 0; Index < Objects.Num(); ++Index)
	{
		Offsets.Add(Bytes.Num());
		AppendUtf8(Bytes, FString::Printf(TEXT("%d 0 obj\n%s\nendobj\n"), Index + 1, *Objects[Index]));
	}

	const int32 XrefOffset = Bytes.Num();
	AppendUtf8(Bytes, FString::Printf(TEXT("xref\n0 %d\n"), Objects.Num() + 1));
	AppendUtf8(Bytes, TEXT("0000000000 65535 f \n"));
	for (const int32 Offset : Offsets)
	{
		AppendUtf8(Bytes, FString::Printf(TEXT("%010d 00000 n \n"), Offset));
	}
	AppendUtf8(Bytes, FString::Printf(TEXT("trailer\n<< /Size %d /Root 1 0 R /Info %d 0 R >>\nstartxref\n%d\n%%%%EOF\n"),
		Objects.Num() + 1, InfoObjectIndex + 1, XrefOffset));

	if (!FFileHelper::SaveArrayToFile(Bytes, *Path))
	{
		OutError = FString::Printf(TEXT("ecriture impossible : %s"), *Path);
		return false;
	}
	return true;
}

bool ScenoRiggingReport::WriteCsv(const FScenoStructure& Structure, const FScenoStructureResult& Result,
	const FString& Path, TCHAR Separator, FString& OutError)
{
	const FString Sep = FString::Chr(Separator);
	auto Join = [Sep](std::initializer_list<FString> Values)
	{
		FString Line;
		bool bFirst = true;
		for (const FString& Value : Values)
		{
			if (!bFirst)
			{
				Line += Sep;
			}
			Line += Value;
			bFirst = false;
		}
		return Line;
	};

	FString Content;
	Content += Join({ TEXT("section"), TEXT("Id"), TEXT("Nom"), TEXT("E_MPa"), TEXT("I_cm4"),
		TEXT("W_cm3"), TEXT("sigma_adm_MPa"), TEXT("poids_kg_m") }) + TEXT("\n");
	for (const FScenoTrussSection& Section : Structure.Sections)
	{
		Content += Join({ TEXT("section"), CsvEscape(Section.Id, Separator), CsvEscape(Section.Name, Separator),
			Num(Section.YoungModulusMPa, 1), Num(Section.InertiaCm4, 1), Num(Section.SectionModulusCm3, 1),
			Num(Section.AllowableStressMPa, 1), Num(Section.SelfWeightKgPerM, 2) }) + TEXT("\n");
	}

	Content += Join({ TEXT("pont"), TEXT("Id"), TEXT("Portee_m"), TEXT("RA_kg"), TEXT("RB_kg"),
		TEXT("M_max_kgm"), TEXT("xM_m"), TEXT("fleche_mm"), TEXT("xf_m"), TEXT("sigma_MPa"),
		TEXT("taux"), TEXT("coef"), TEXT("etat") }) + TEXT("\n");
	for (const FScenoSpanResult& Span : Result.Spans)
	{
		Content += Join({ TEXT("pont"), CsvEscape(Span.SpanId, Separator), Num(Span.LengthM, 3),
			Num(Span.ReactionAKg, 2), Num(Span.ReactionBKg, 2), Num(Span.MaxMomentKgM, 2),
			Num(Span.MaxMomentPositionM, 3), Num(Span.MaxDeflectionMm, 2),
			Num(Span.MaxDeflectionPositionM, 3), Num(Span.MaxStressMPa, 2),
			Num(Span.Utilization, 4), Num(Span.SafetyFactor, 3),
			ScenoSafetyFactors::StatusLabel(Span.Status) }) + TEXT("\n");
	}

	Content += Join({ TEXT("levage"), TEXT("Id"), TEXT("Charge_kg"), TEXT("Capacite_kg"),
		TEXT("Marge_kg"), TEXT("Coef"), TEXT("Etat"), TEXT("Categorie") }) + TEXT("\n");
	for (const FScenoHoistResult& Hoist : Result.Hoists)
	{
		Content += Join({ TEXT("levage"), CsvEscape(Hoist.HoistId, Separator), Num(Hoist.LoadKg, 2),
			Num(Hoist.CapacityKg, 2), Num(Hoist.MarginKg, 2), Num(Hoist.SafetyFactor, 3),
			ScenoSafetyFactors::StatusLabel(Hoist.Status),
			ScenoSafetyFactors::CategoryLabel(Hoist.Category) }) + TEXT("\n");
	}

	Content += Join({ TEXT("alerte"), TEXT("Niveau"), TEXT("Code"), TEXT("Cible"),
		TEXT("Coef"), TEXT("Coef_mini"), TEXT("Message") }) + TEXT("\n");
	for (const FScenoRiggingAlert& Alert : Result.Alerts)
	{
		Content += Join({ TEXT("alerte"), ScenoSafetyFactors::StatusLabel(Alert.Severity),
			CsvEscape(Alert.Code, Separator), CsvEscape(Alert.TargetId, Separator),
			Num(Alert.SafetyFactor, 3), Num(Alert.RequiredFactor, 3),
			CsvEscape(Alert.Message, Separator) }) + TEXT("\n");
	}

	return SaveUtf8Bom(Content, Path, OutError);
}
