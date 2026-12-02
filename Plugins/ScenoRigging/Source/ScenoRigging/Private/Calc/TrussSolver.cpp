// Copyright Epic Games, Inc. All Rights Reserved.

#include "Calc/TrussSolver.h"

namespace
{
	/** Pesanteur normale (m/s2) : convertit les masses en kgf. */
	constexpr double Gravity = 9.80665;

	/** Echantillonnage de la fleche avant raffinement (401 points). */
	constexpr int32 DeflectionSamples = 400;

	/** Iterations de la recherche ternaire autour du maximum echantillonne. */
	constexpr int32 RefineIterations = 80;

	constexpr double PositionTolerance = 1e-6;

	double ToNewton(double Kg)
	{
		return Kg * Gravity;
	}

	double UniformToNewtonPerMm(double KgPerM)
	{
		return KgPerM * Gravity / 1000.0;
	}

	/** Alerte de critere : rien sous le seuil orange. */
	void AddCriterionAlert(FScenoStructureResult& OutResult, const FScenoSpanResult& SpanResult,
		double Ratio, const TCHAR* Code, const FString& Detail, EScenoRiggingCategory Category)
	{
		if (Ratio <= 0.0)
		{
			return;
		}

		FScenoRiggingAlert Alert;
		Alert.Code = Code;
		Alert.TargetId = SpanResult.SpanId;
		Alert.SafetyFactor = 1.0 / Ratio;
		Alert.RequiredFactor = ScenoSafetyFactors::MinimumFor(Category);
		Alert.Severity = ScenoSafetyFactors::Classify(Alert.SafetyFactor, Category);
		if (Alert.Severity == EScenoRiggingStatus::Ok)
		{
			return;
		}

		Alert.Message = FString::Printf(TEXT("Pont %s : %s (taux %.0f %%, coef %.2f:1, mini %.0f:1)"),
			*SpanResult.SpanId, *Detail, Ratio * 100.0, Alert.SafetyFactor, Alert.RequiredFactor);
		OutResult.Alerts.Add(Alert);
	}

	/** Plus grosse charge ponctuelle de la travee (kg). */
	double MaxPointLoadKg(const FScenoTrussSpan& Span)
	{
		double Maximal = 0.0;
		for (const FScenoLoad& Load : Span.Loads)
		{
			Maximal = FMath::Max(Maximal, Load.MassKg);
		}
		return Maximal;
	}
}

double ScenoTrussSolver::MomentAtKgM(const FScenoTrussSpan& Span, double ReactionAKg, double Xm)
{
	const double L = Span.LengthM;
	const double X = FMath::Clamp(Xm, 0.0, L);

	// Effort tranchant nul a l'appui A : moment = RA.x - q.x2/2 - charges franchies.
	double Moment = ReactionAKg * X - Span.SelfWeightKgPerM * X * X * 0.5;
	for (const FScenoLoad& Load : Span.Loads)
	{
		if (Load.PositionM <= X)
		{
			Moment -= Load.MassKg * (X - Load.PositionM);
		}
	}
	return Moment;
}

double ScenoTrussSolver::StressMPa(double MomentKgM, double SectionModulusCm3)
{
	if (SectionModulusCm3 <= 0.0)
	{
		return 0.0;
	}
	// kgf.m -> N.mm (x 9,80665 x 1000), cm3 -> mm3 (x 1000) : sigma = M / W en MPa.
	return MomentKgM * (Gravity * 1000.0) / (SectionModulusCm3 * 1000.0);
}

double ScenoTrussSolver::DeflectionAtMm(const FScenoTrussSpan& Span, const FScenoTrussSection& Section,
	double Xm)
{
	const double Lmm = Span.LengthM * 1000.0;
	if (Lmm <= 0.0)
	{
		return 0.0;
	}

	// EI en N.mm2 : E [N/mm2] x I [cm4 -> mm4].
	const double EI = Section.YoungModulusMPa * Section.InertiaCm4 * 1e4;
	if (EI <= 0.0)
	{
		return 0.0;
	}

	const double X = FMath::Clamp(Xm * 1000.0, 0.0, Lmm);
	double Deflection = 0.0;

	// Poids propre reparti : f(x) = q.x.(L3 - 2Lx2 + x3) / (24 EI).
	const double Q = UniformToNewtonPerMm(Span.SelfWeightKgPerM);
	if (Q > 0.0)
	{
		Deflection += Q * X * (Lmm * Lmm * Lmm - 2.0 * Lmm * X * X + X * X * X) / (24.0 * EI);
	}

	// Charges ponctuelles : formule fermee de part et d'autre du point d'application.
	for (const FScenoLoad& Load : Span.Loads)
	{
		const double A = FMath::Clamp(Load.PositionM * 1000.0, 0.0, Lmm);
		const double B = Lmm - A;
		const double P = ToNewton(Load.MassKg);
		if (P <= 0.0 || A <= 0.0 || A >= Lmm)
		{
			continue;
		}

		if (X <= A)
		{
			Deflection += P * B * X * (Lmm * Lmm - B * B - X * X) / (6.0 * Lmm * EI);
		}
		else
		{
			const double C = Lmm - X;
			Deflection += P * A * C * (Lmm * Lmm - A * A - C * C) / (6.0 * Lmm * EI);
		}
	}

	return Deflection;
}

bool ScenoTrussSolver::SolveSpan(const FScenoTrussSpan& Span, const FScenoTrussSection& Section,
	FScenoSpanResult& OutResult, FString& OutError)
{
	OutResult = FScenoSpanResult();
	OutResult.SpanId = Span.Id;
	OutResult.LengthM = Span.LengthM;

	if (Span.LengthM <= 0.0)
	{
		OutError = FString::Printf(TEXT("travee '%s' : portee nulle ou negative"), *Span.Id);
		return false;
	}
	if (!Section.IsComplete())
	{
		OutError = FString::Printf(
			TEXT("section '%s' incomplete : E, I, W, contrainte admissible et poids propre doivent etre saisis (fiche constructeur)"),
			*Section.Id);
		return false;
	}
	if (Span.SelfWeightKgPerM < 0.0)
	{
		OutError = FString::Printf(TEXT("travee '%s' : poids propre negatif"), *Span.Id);
		return false;
	}

	const double L = Span.LengthM;
	for (const FScenoLoad& Load : Span.Loads)
	{
		if (Load.MassKg < 0.0)
		{
			OutError = FString::Printf(TEXT("charge '%s' : masse negative"), *Load.Id);
			return false;
		}
		if (Load.PositionM < -PositionTolerance || Load.PositionM > L + PositionTolerance)
		{
			OutError = FString::Printf(TEXT("charge '%s' hors travee (%.3f m pour %.3f m)"),
				*Load.Id, Load.PositionM, L);
			return false;
		}
	}

	const double Q = Span.SelfWeightKgPerM;
	const double SelfWeightKg = Q * L;
	const double PointLoadKg = Span.TotalPointLoadKg();

	// Reactions : RA = somme(Fi.(L - xi))/L + qL/2, RB = somme(Fi.xi)/L + qL/2.
	double ReactionA = Q * L * 0.5;
	double ReactionB = Q * L * 0.5;
	for (const FScenoLoad& Load : Span.Loads)
	{
		const double X = FMath::Clamp(Load.PositionM, 0.0, L);
		ReactionA += Load.MassKg * (L - X) / L;
		ReactionB += Load.MassKg * X / L;
	}

	OutResult.PointLoadKg = PointLoadKg;
	OutResult.SelfWeightKg = SelfWeightKg;
	OutResult.TotalLoadKg = PointLoadKg + SelfWeightKg;
	OutResult.ReactionAKg = ReactionA;
	OutResult.ReactionBKg = ReactionB;

	// Moment maximal : appuis, points d'application, et annulation de l'effort tranchant.
	double BestMoment = TNumericLimits<double>::Lowest();
	double BestMomentX = 0.0;
	auto ConsiderMoment = [&](double X)
	{
		const double Moment = MomentAtKgM(Span, ReactionA, X);
		if (Moment > BestMoment)
		{
			BestMoment = Moment;
			BestMomentX = X;
		}
	};

	ConsiderMoment(0.0);
	ConsiderMoment(L);
	TArray<double> Cuts;
	Cuts.Add(0.0);
	for (const FScenoLoad& Load : Span.Loads)
	{
		const double X = FMath::Clamp(Load.PositionM, 0.0, L);
		ConsiderMoment(X);
		Cuts.Add(X);
	}
	Cuts.Add(L);
	Cuts.Sort();

	if (Q > 0.0)
	{
		for (int32 Index = 0; Index + 1 < Cuts.Num(); ++Index)
		{
			const double A = Cuts[Index];
			const double B = Cuts[Index + 1];
			if (B - A <= PositionTolerance)
			{
				continue;
			}

			// Charges deja passees a l'entree de l'intervalle (une charge en B n'est pas comptee).
			double Cumulated = 0.0;
			for (const FScenoLoad& Load : Span.Loads)
			{
				if (Load.PositionM <= A + PositionTolerance)
				{
					Cumulated += Load.MassKg;
				}
			}

			const double ShearA = ReactionA - Q * A - Cumulated;
			const double ShearB = ReactionA - Q * B - Cumulated;
			if (ShearA > 0.0 && ShearB < 0.0)
			{
				const double Root = (ReactionA - Cumulated) / Q;
				if (Root > A && Root < B)
				{
					ConsiderMoment(Root);
				}
			}
		}
	}

	OutResult.MaxMomentKgM = FMath::Max(0.0, BestMoment);
	OutResult.MaxMomentPositionM = BestMomentX;
	OutResult.MaxStressMPa = StressMPa(OutResult.MaxMomentKgM, Section.SectionModulusCm3);

	// Fleche : echantillonnage puis recherche ternaire autour du maximum.
	double BestDeflection = 0.0;
	double BestDeflectionX = 0.0;
	const double Lmm = L * 1000.0;
	for (int32 Index = 0; Index <= DeflectionSamples; ++Index)
	{
		const double X = Lmm * static_cast<double>(Index) / static_cast<double>(DeflectionSamples);
		const double Value = DeflectionAtMm(Span, Section, X / 1000.0);
		if (Value > BestDeflection)
		{
			BestDeflection = Value;
			BestDeflectionX = X;
		}
	}

	if (BestDeflection > 0.0)
	{
		const double Step = Lmm / static_cast<double>(DeflectionSamples);
		double Low = FMath::Max(0.0, BestDeflectionX - Step);
		double High = FMath::Min(Lmm, BestDeflectionX + Step);
		for (int32 Iteration = 0; Iteration < RefineIterations; ++Iteration)
		{
			const double Third = (High - Low) / 3.0;
			const double Left = Low + Third;
			const double Right = High - Third;
			if (DeflectionAtMm(Span, Section, Left / 1000.0)
				< DeflectionAtMm(Span, Section, Right / 1000.0))
			{
				Low = Left;
			}
			else
			{
				High = Right;
			}
		}
		BestDeflectionX = (Low + High) * 0.5;
		BestDeflection = DeflectionAtMm(Span, Section, BestDeflectionX / 1000.0);
	}

	OutResult.MaxDeflectionMm = FMath::Max(0.0, BestDeflection);
	OutResult.MaxDeflectionPositionM = BestDeflectionX / 1000.0;

	// Ratios : contrainte, fleche de service, charges admissibles constructeur.
	if (Section.AllowableStressMPa > 0.0)
	{
		OutResult.StressRatio = OutResult.MaxStressMPa / Section.AllowableStressMPa;
	}
	if (Section.DeflectionLimitRatio > 0.0 && Lmm > 0.0)
	{
		const double AllowableMm = Lmm / Section.DeflectionLimitRatio;
		OutResult.DeflectionRatio = AllowableMm > 0.0 ? OutResult.MaxDeflectionMm / AllowableMm : 0.0;
	}
	if (Span.MaxUniformLoadKgPerM > 0.0)
	{
		OutResult.UniformLoadRatio = (OutResult.TotalLoadKg / L) / Span.MaxUniformLoadKgPerM;
	}
	if (Span.MaxPointLoadKg > 0.0)
	{
		OutResult.PointLoadRatio = MaxPointLoadKg(Span) / Span.MaxPointLoadKg;
	}

	// Le taux d'utilisation et le coefficient ne portent que sur la capacite (contrainte et
	// charges admissibles) ; la fleche est un critere de service traite a part.
	OutResult.Utilization = FMath::Max(FMath::Max(OutResult.StressRatio, OutResult.UniformLoadRatio),
		OutResult.PointLoadRatio);
	OutResult.SafetyFactor = OutResult.Utilization > 0.0 ? 1.0 / OutResult.Utilization : 0.0;

	OutResult.Status = ScenoSafetyFactors::Classify(OutResult.SafetyFactor, Span.Category);
	if (OutResult.DeflectionRatio > 1.25)
	{
		OutResult.Status = EScenoRiggingStatus::Critical;
	}
	else if (OutResult.DeflectionRatio > 1.0 && OutResult.Status == EScenoRiggingStatus::Ok)
	{
		OutResult.Status = EScenoRiggingStatus::Warning;
	}

	return true;
}

bool ScenoTrussSolver::Solve(const FScenoStructure& Structure, FScenoStructureResult& OutResult,
	FString& OutError)
{
	OutResult = FScenoStructureResult();
	OutResult.StructureName = Structure.Name;

	if (Structure.Spans.Num() == 0 && Structure.Hoists.Num() == 0)
	{
		OutError = TEXT("structure vide : aucun pont ni point de levage");
		return false;
	}

	// Charges portees par chaque point : charge propre + reactions des travees accrochees.
	TMap<FString, double> HoistLoads;
	for (const FScenoHoistPoint& Hoist : Structure.Hoists)
	{
		if (Hoist.Id.IsEmpty())
		{
			OutError = TEXT("point de levage sans identifiant");
			return false;
		}
		if (HoistLoads.Contains(Hoist.Id))
		{
			OutError = FString::Printf(TEXT("point de levage '%s' en double"), *Hoist.Id);
			return false;
		}
		HoistLoads.Add(Hoist.Id, Hoist.ExtraLoadKg);
	}

	TSet<FString> KnownSpans;
	for (const FScenoTrussSpan& Span : Structure.Spans)
	{
		if (Span.Id.IsEmpty())
		{
			OutError = TEXT("travee sans identifiant");
			return false;
		}
		if (KnownSpans.Contains(Span.Id))
		{
			OutError = FString::Printf(TEXT("travee '%s' en double"), *Span.Id);
			return false;
		}
		KnownSpans.Add(Span.Id);

		const FScenoTrussSection* Section = Structure.FindSection(Span.SectionId);
		if (Section == nullptr)
		{
			OutError = FString::Printf(TEXT("travee '%s' : section '%s' introuvable"),
				*Span.Id, *Span.SectionId);
			return false;
		}

		FScenoSpanResult SpanResult;
		if (!SolveSpan(Span, *Section, SpanResult, OutError))
		{
			return false;
		}

		// Un seul passage : verifier le point puis lui reporter la reaction de son appui.
		const FString* HoistIds[2] = { &Span.HoistAId, &Span.HoistBId };
		const double HoistReactions[2] = { SpanResult.ReactionAKg, SpanResult.ReactionBKg };
		for (int32 End = 0; End < 2; ++End)
		{
			if (HoistIds[End]->IsEmpty())
			{
				continue;
			}
			if (!HoistLoads.Contains(*HoistIds[End]))
			{
				OutError = FString::Printf(TEXT("travee '%s' : point de levage '%s' introuvable"),
					*Span.Id, **HoistIds[End]);
				return false;
			}
			HoistLoads[*HoistIds[End]] += HoistReactions[End];
		}

		// Alertes de la travee, une par critere depasse.
		AddCriterionAlert(OutResult, SpanResult, SpanResult.StressRatio, TEXT("TRUSS_STRESS"),
			FString::Printf(TEXT("contrainte %.1f MPa pour %.1f MPa admissibles"),
				SpanResult.MaxStressMPa, Section->AllowableStressMPa), Span.Category);
		// Fleche : critere de service, hors coefficient de securite (qui ne juge que la capacite).
		// Orange des que la limite L/n est depassee, rouge au-dela de 1,25 x cette limite.
		if (SpanResult.DeflectionRatio > 1.0)
		{
			FScenoRiggingAlert Alert;
			Alert.Code = TEXT("TRUSS_DEFLECTION");
			Alert.TargetId = Span.Id;
			Alert.SafetyFactor = 1.0 / SpanResult.DeflectionRatio;
			Alert.RequiredFactor = 1.0;
			Alert.Severity = SpanResult.DeflectionRatio > 1.25
				? EScenoRiggingStatus::Critical
				: EScenoRiggingStatus::Warning;
			Alert.Message = FString::Printf(TEXT("Pont %s : fleche %.1f mm pour %.1f mm admissibles (L/%.0f)"),
				*Span.Id, SpanResult.MaxDeflectionMm,
				(Span.LengthM * 1000.0) / Section->DeflectionLimitRatio,
				Section->DeflectionLimitRatio);
			OutResult.Alerts.Add(Alert);
		}
		AddCriterionAlert(OutResult, SpanResult, SpanResult.UniformLoadRatio, TEXT("TRUSS_UNIFORM"),
			FString::Printf(TEXT("charge repartie equivalente %.1f kg/m pour %.1f kg/m admissibles"),
				SpanResult.TotalLoadKg / Span.LengthM, Span.MaxUniformLoadKgPerM), Span.Category);
		AddCriterionAlert(OutResult, SpanResult, SpanResult.PointLoadRatio, TEXT("TRUSS_POINT"),
			FString::Printf(TEXT("charge ponctuelle %.1f kg pour %.1f kg admissibles"),
				MaxPointLoadKg(Span), Span.MaxPointLoadKg), Span.Category);

		OutResult.TotalLoadKg += SpanResult.TotalLoadKg;
		OutResult.Spans.Add(SpanResult);
	}

	for (const FScenoHoistPoint& Hoist : Structure.Hoists)
	{
		const double LoadKg = HoistLoads.FindRef(Hoist.Id);
		if (LoadKg > 0.0 && Hoist.CapacityKg <= 0.0)
		{
			OutError = FString::Printf(
				TEXT("point de levage '%s' : capacite non renseignee pour %.1f kg portes (saisie obligatoire)"),
				*Hoist.Id, LoadKg);
			return false;
		}

		FScenoHoistResult Result;
		Result.HoistId = Hoist.Id;
		Result.Name = Hoist.Name;
		Result.LoadKg = LoadKg;
		Result.CapacityKg = Hoist.CapacityKg;
		Result.MarginKg = Hoist.CapacityKg - LoadKg;
		Result.Category = Hoist.Category;
		Result.SafetyFactor = LoadKg > 0.0 ? Hoist.CapacityKg / LoadKg : 0.0;
		Result.Status = ScenoSafetyFactors::Classify(Result.SafetyFactor, Hoist.Category);

		if (Result.Status != EScenoRiggingStatus::Ok)
		{
			FScenoRiggingAlert Alert;
			Alert.TargetId = Hoist.Id;
			Alert.SafetyFactor = Result.SafetyFactor;
			Alert.RequiredFactor = ScenoSafetyFactors::MinimumFor(Hoist.Category);
			Alert.Severity = Result.Status;
			Alert.Code = Result.MarginKg < 0.0 ? TEXT("HOIST_OVERLOAD") : TEXT("HOIST_MARGIN");
			Alert.Message = FString::Printf(TEXT("Point %s : %.1f kg pour %.1f kg de capacite (marge %.1f kg, coef %.2f:1, mini %.0f:1)"),
				*Hoist.Id, LoadKg, Hoist.CapacityKg, Result.MarginKg, Result.SafetyFactor, Alert.RequiredFactor);
			OutResult.Alerts.Add(Alert);
		}

		OutResult.Hoists.Add(Result);
	}

	for (const FScenoSpanResult& SpanResult : OutResult.Spans)
	{
		OutResult.MaxUtilization = FMath::Max(OutResult.MaxUtilization, SpanResult.Utilization);
	}
	for (const FScenoRiggingAlert& Alert : OutResult.Alerts)
	{
		if (Alert.Severity == EScenoRiggingStatus::Critical)
		{
			++OutResult.NumCritical;
		}
		else if (Alert.Severity == EScenoRiggingStatus::Warning)
		{
			++OutResult.NumWarnings;
		}
	}

	return true;
}
