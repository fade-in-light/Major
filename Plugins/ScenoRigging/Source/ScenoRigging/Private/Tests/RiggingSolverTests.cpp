// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Calc/ScenoRiggingOverlay.h"
#include "Calc/ScenoRiggingReport.h"
#include "Calc/ScenoStructuralModel.h"
#include "Calc/SafetyFactors.h"
#include "Calc/TrussSolver.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	/** 9,80665 N par kgf : meme constante que le solveur, referencee dans le rapport. */
	constexpr double TestGravity = 9.80665;

	FString MakeRiggingTestDirectory(const TCHAR* Name)
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoRigging/Tests") /
			FString::Printf(TEXT("%s-%s"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return Directory;
	}

	/** Section de reference : E, I, W et contrainte admissible saisis comme une fiche constructeur. */
	FScenoTrussSection MakeReferenceSection()
	{
		FScenoTrussSection Section;
		Section.Id = TEXT("sx30");
		Section.Name = TEXT("Pont exemple 30");
		Section.YoungModulusMPa = 70000.0;
		Section.InertiaCm4 = 1150.0;
		Section.SectionModulusCm3 = 235.0;
		Section.AllowableStressMPa = 120.0;
		Section.SelfWeightKgPerM = 8.5;
		Section.DeflectionLimitRatio = 200.0;
		return Section;
	}

	/** Section raide : sert aux cas ou seule la capacite doit compter. */
	FScenoTrussSection MakeStiffSection()
	{
		FScenoTrussSection Section = MakeReferenceSection();
		Section.Id = TEXT("sx-rigide");
		Section.Name = TEXT("Pont rigide exemple");
		Section.InertiaCm4 = 8000.0;
		Section.SectionModulusCm3 = 1200.0;
		Section.AllowableStressMPa = 200.0;
		Section.SelfWeightKgPerM = 12.0;
		Section.DeflectionLimitRatio = 250.0;
		return Section;
	}

	FScenoTrussSpan MakeSpan(const FString& Id, const FString& SectionId, double LengthM,
		double SelfWeightKgPerM)
	{
		FScenoTrussSpan Span;
		Span.Id = Id;
		Span.SectionId = SectionId;
		Span.LengthM = LengthM;
		Span.SelfWeightKgPerM = SelfWeightKgPerM;
		return Span;
	}

	FScenoLoad MakeLoad(const FString& Id, double MassKg, double PositionM)
	{
		FScenoLoad Load;
		Load.Id = Id;
		Load.Name = Id;
		Load.MassKg = MassKg;
		Load.PositionM = PositionM;
		return Load;
	}

	FScenoHoistPoint MakeHoist(const FString& Id, const FVector& Position, double CapacityKg,
		EScenoRiggingCategory Category = EScenoRiggingCategory::AerialTechnical)
	{
		FScenoHoistPoint Hoist;
		Hoist.Id = Id;
		Hoist.Name = Id;
		Hoist.Position = Position;
		Hoist.CapacityKg = CapacityKg;
		Hoist.Category = Category;
		return Hoist;
	}

	/** Ecart relatif a la reference, en valeur absolue. */
	bool Near(double Actual, double Reference, double RelativeTolerance)
	{
		const double Scale = FMath::Max(1e-9, FMath::Abs(Reference));
		return FMath::Abs(Actual - Reference) <= RelativeTolerance * Scale;
	}

	FString Number(double Value, int32 Digits = 1)
	{
		FString Text = FString::Printf(TEXT("%.*f"), Digits, Value);
		Text.ReplaceInline(TEXT(","), TEXT("."));
		return Text;
	}
}

/** Charge centree : reactions, moment maximal et fleche contre le calcul manuel. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoRiggingCenteredLoadTest,
	"Sceno.Rigging.Solver.CenteredLoad",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoRiggingCenteredLoadTest::RunTest(const FString& Parameters)
{
	const FScenoTrussSection Section = MakeReferenceSection();
	FScenoTrussSpan Span = MakeSpan(TEXT("P1"), Section.Id, 10.0, 0.0);
	Span.Loads.Add(MakeLoad(TEXT("L1"), 100.0, 5.0));

	FScenoSpanResult Result;
	FString Error;
	if (!TestTrue(TEXT("travee calculee"), ScenoTrussSolver::SolveSpan(Span, Section, Result, Error)))
	{
		AddError(Error);
		return false;
	}

	// Reference manuelle : P = 100 kg au milieu de 10 m.
	TestTrue(TEXT("RA = 50 kg"), Near(Result.ReactionAKg, 50.0, 1e-6));
	TestTrue(TEXT("RB = 50 kg"), Near(Result.ReactionBKg, 50.0, 1e-6));
	TestTrue(TEXT("moment max 250 kgf.m"), Near(Result.MaxMomentKgM, 250.0, 1e-4));
	TestTrue(TEXT("moment a mi-portee"), Near(Result.MaxMomentPositionM, 5.0, 1e-3));

	// f = P L3 / (48 E I) = 980,665 x 1e12 / 3,864e13 = 25,3795 mm.
	TestTrue(TEXT("fleche 25,38 mm (ecart <= 1 %)"), Near(Result.MaxDeflectionMm, 25.3795, 0.01));
	TestTrue(TEXT("fleche sous L/200"), Result.DeflectionRatio < 1.0);

	// sigma = 9,80665 x 250 / 235 = 10,433 MPa.
	TestTrue(TEXT("contrainte 10,43 MPa"), Near(Result.MaxStressMPa, 10.4326, 0.001));
	TestTrue(TEXT("taux de contrainte 8,7 %"), Near(Result.StressRatio, 0.08694, 0.01));
	TestEqual(TEXT("etat"), static_cast<int32>(Result.Status), static_cast<int32>(EScenoRiggingStatus::Ok));

	AddInfo(FString::Printf(TEXT("Charge centree : RA %s kg, M %s kgf.m, f %s mm, sigma %s MPa, coef %s"),
		*Number(Result.ReactionAKg, 2), *Number(Result.MaxMomentKgM, 2),
		*Number(Result.MaxDeflectionMm, 3), *Number(Result.MaxStressMPa, 3),
		*Number(Result.SafetyFactor, 2)));

	return true;
}

/** Deux charges symetriques : reactions egales a 0,5 % pres, moment de 240 kgf.m. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoRiggingSymmetricLoadsTest,
	"Sceno.Rigging.Solver.SymmetricLoads",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoRiggingSymmetricLoadsTest::RunTest(const FString& Parameters)
{
	const FScenoTrussSection Section = MakeReferenceSection();
	FScenoTrussSpan Span = MakeSpan(TEXT("P1"), Section.Id, 10.0, 0.0);
	Span.Loads.Add(MakeLoad(TEXT("L1"), 80.0, 3.0));
	Span.Loads.Add(MakeLoad(TEXT("L2"), 80.0, 7.0));

	FScenoSpanResult Result;
	FString Error;
	if (!TestTrue(TEXT("travee calculee"), ScenoTrussSolver::SolveSpan(Span, Section, Result, Error)))
	{
		AddError(Error);
		return false;
	}

	// RA = 80 x 7/10 + 80 x 3/10 = 80 kg, RB idem.
	TestTrue(TEXT("reactions egales a 0,5 %"), FMath::Abs(Result.ReactionAKg - Result.ReactionBKg)
		<= 0.005 * Result.ReactionAKg);
	TestTrue(TEXT("RA = 80 kg"), Near(Result.ReactionAKg, 80.0, 1e-6));
	TestTrue(TEXT("somme des reactions"), Near(Result.ReactionAKg + Result.ReactionBKg, 160.0, 1e-6));
	// M(5) = 80 x 5 - 80 x 2 = 240 kgf.m.
	TestTrue(TEXT("moment max 240 kgf.m"), Near(Result.MaxMomentKgM, 240.0, 1e-3));
	// Moment constant entre les deux charges : le maximum est atteint sur tout [3 ; 7].
	TestTrue(TEXT("maximum entre les charges"), Result.MaxMomentPositionM >= 3.0 - 1e-6
		&& Result.MaxMomentPositionM <= 7.0 + 1e-6);
	TestTrue(TEXT("moment au maximum"), Near(ScenoTrussSolver::MomentAtKgM(Span, Result.ReactionAKg,
		Result.MaxMomentPositionM), 240.0, 1e-6));

	AddInfo(FString::Printf(TEXT("Charges symetriques : RA %s / RB %s kg, ecart %s %%, M %s kgf.m"),
		*Number(Result.ReactionAKg, 2), *Number(Result.ReactionBKg, 2),
		*Number(FMath::Abs(Result.ReactionAKg - Result.ReactionBKg) / Result.ReactionAKg * 100.0, 3),
		*Number(Result.MaxMomentKgM, 2)));

	return true;
}

/** Charge excentree : RA/RB dissymetriques et moment sous la charge. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoRiggingEccentricLoadTest,
	"Sceno.Rigging.Solver.EccentricLoad",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoRiggingEccentricLoadTest::RunTest(const FString& Parameters)
{
	const FScenoTrussSection Section = MakeReferenceSection();
	FScenoTrussSpan Span = MakeSpan(TEXT("P1"), Section.Id, 8.0, 0.0);
	Span.Loads.Add(MakeLoad(TEXT("L1"), 300.0, 2.0));

	FScenoSpanResult Result;
	FString Error;
	if (!TestTrue(TEXT("travee calculee"), ScenoTrussSolver::SolveSpan(Span, Section, Result, Error)))
	{
		AddError(Error);
		return false;
	}

	// RA = 300 x 6/8 = 225 kg, RB = 300 x 2/8 = 75 kg, M(2) = 225 x 2 = 450 kgf.m.
	TestTrue(TEXT("RA = 225 kg"), Near(Result.ReactionAKg, 225.0, 1e-6));
	TestTrue(TEXT("RB = 75 kg"), Near(Result.ReactionBKg, 75.0, 1e-6));
	TestTrue(TEXT("equilibre des reactions"), Near(Result.ReactionAKg + Result.ReactionBKg, 300.0, 1e-6));
	TestTrue(TEXT("moment max 450 kgf.m"), Near(Result.MaxMomentKgM, 450.0, 1e-6));
	TestTrue(TEXT("moment sous la charge"), Near(Result.MaxMomentPositionM, 2.0, 1e-3));
	TestTrue(TEXT("moment nul a l'appui B"), FMath::Abs(ScenoTrussSolver::MomentAtKgM(Span, Result.ReactionAKg, 8.0)) < 1e-6);

	AddInfo(FString::Printf(TEXT("Charge excentree : RA %s kg, RB %s kg, M %s kgf.m a %s m, f %s mm"),
		*Number(Result.ReactionAKg, 2), *Number(Result.ReactionBKg, 2),
		*Number(Result.MaxMomentKgM, 2), *Number(Result.MaxMomentPositionM, 2),
		*Number(Result.MaxDeflectionMm, 2)));

	return true;
}

/** Abaque constructeur : charge uniforme admissible deduite de sigma = M / W. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoRiggingUniformCapacityTest,
	"Sceno.Rigging.Solver.UniformCapacity",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoRiggingUniformCapacityTest::RunTest(const FString& Parameters)
{
	const FScenoTrussSection Section = MakeReferenceSection();

	// Calcul manuel : M admissible = sigma.W / 9,80665 = 2875,6 kgf.m,
	// q admissible = 8.M/L2 = 230,05 kg/m pour 10 m.
	const double MomentCapacityKgM = Section.AllowableStressMPa * Section.SectionModulusCm3 / TestGravity;
	const double UniformCapacityKgPerM = 8.0 * MomentCapacityKgM / (10.0 * 10.0);
	TestTrue(TEXT("abaque 230 kg/m"), Near(UniformCapacityKgPerM, 230.05, 0.005));

	FScenoTrussSpan Span = MakeSpan(TEXT("P1"), Section.Id, 10.0, UniformCapacityKgPerM);
	FScenoSpanResult Result;
	FString Error;
	if (!TestTrue(TEXT("travee calculee"), ScenoTrussSolver::SolveSpan(Span, Section, Result, Error)))
	{
		AddError(Error);
		return false;
	}

	// A la charge admissible, la contrainte atteint exactement la limite constructeur (<= 1 %).
	TestTrue(TEXT("contrainte a la limite (<= 1 %)"), Near(Result.MaxStressMPa, Section.AllowableStressMPa, 0.01));
	TestTrue(TEXT("taux unitaire"), Near(Result.Utilization, 1.0, 0.01));
	TestTrue(TEXT("moment qL2/8"), Near(Result.MaxMomentKgM, 2875.6, 0.01));
	TestTrue(TEXT("fleche 364,9 mm"), Near(Result.MaxDeflectionMm, 364.9, 0.01));
	TestTrue(TEXT("fleche hors service"), Result.DeflectionRatio > 1.25);
	TestEqual(TEXT("etat rouge"), static_cast<int32>(Result.Status), static_cast<int32>(EScenoRiggingStatus::Critical));

	AddInfo(FString::Printf(TEXT("Charge uniforme admissible : %s kg/m, sigma %s MPa, M %s kgf.m, f %s mm"),
		*Number(UniformCapacityKgPerM, 2), *Number(Result.MaxStressMPa, 2),
		*Number(Result.MaxMomentKgM, 1), *Number(Result.MaxDeflectionMm, 1)));

	return true;
}

/** Fleche analytique contre une double integration numerique de M/EI (ecart <= 2 %). */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoRiggingNumericalDeflectionTest,
	"Sceno.Rigging.Solver.NumericalDeflection",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoRiggingNumericalDeflectionTest::RunTest(const FString& Parameters)
{
	const FScenoTrussSection Section = MakeReferenceSection();
	FScenoTrussSpan Span = MakeSpan(TEXT("P1"), Section.Id, 8.0, 0.0);
	Span.Loads.Add(MakeLoad(TEXT("L1"), 300.0, 2.0));

	FScenoSpanResult Result;
	FString Error;
	if (!TestTrue(TEXT("travee calculee"), ScenoTrussSolver::SolveSpan(Span, Section, Result, Error)))
	{
		AddError(Error);
		return false;
	}

	// f(x) = integrale(0..x) (x - t) M(t)/EI dt - (x/L) integrale(0..L) (L - t) M(t)/EI dt.
	const double LengthMm = Span.LengthM * 1000.0;
	const double EI = Section.YoungModulusMPa * Section.InertiaCm4 * 1e4;
	const double Xmm = Result.MaxDeflectionPositionM * 1000.0;
	constexpr int32 Samples = 4000;
	const double Step = LengthMm / static_cast<double>(Samples);

	double Prefix = 0.0;
	double Total = 0.0;
	for (int32 Index = 0; Index <= Samples; ++Index)
	{
		const double T = Step * static_cast<double>(Index);
		const double MomentNmm = ScenoTrussSolver::MomentAtKgM(Span, Result.ReactionAKg, T / 1000.0)
			* (TestGravity * 1000.0);
		const double Curvature = MomentNmm / EI;
		const double Weight = (Index == 0 || Index == Samples) ? 0.5 : 1.0;
		if (T <= Xmm)
		{
			Prefix += Curvature * (Xmm - T) * Step * Weight;
		}
		Total += Curvature * (LengthMm - T) * Step * Weight;
	}
	// Convention fleche vers le bas positive : f = (x/L) integrale0L - integrale0x.
	const double Numeric = (Xmm / LengthMm) * Total - Prefix;
	const double Analytic = ScenoTrussSolver::DeflectionAtMm(Span, Section, Xmm / 1000.0);
	const double Deviation = FMath::Abs(Numeric - Analytic) / FMath::Max(1e-9, FMath::Abs(Analytic));

	TestTrue(TEXT("integration numerique proche (<= 2 %)"), Deviation <= 0.02);
	TestTrue(TEXT("fleche numerique positive"), Numeric > 0.0);

	AddInfo(FString::Printf(TEXT("Fleche : analytique %s mm, numerique %s mm, ecart %s %%"),
		*Number(Analytic, 6), *Number(Numeric, 6), *Number(Deviation * 100.0, 4)));

	return true;
}

/** Coefficients de securite : table par categorie, alertes orange et rouge des points de levage. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoRiggingSafetyFactorsTest,
	"Sceno.Rigging.Safety.Alerts",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoRiggingSafetyFactorsTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("public 8:1"), Near(ScenoSafetyFactors::MinimumFor(EScenoRiggingCategory::AerialPublic), 8.0, 1e-9));
	TestTrue(TEXT("technique 5:1"), Near(ScenoSafetyFactors::MinimumFor(EScenoRiggingCategory::AerialTechnical), 5.0, 1e-9));
	TestTrue(TEXT("sol 3:1"), Near(ScenoSafetyFactors::MinimumFor(EScenoRiggingCategory::Ground), 3.0, 1e-9));
	TestTrue(TEXT("elingues 7:1"), Near(ScenoSafetyFactors::MinimumFor(EScenoRiggingCategory::Sling), 7.0, 1e-9));
	TestTrue(TEXT("orange a 1,25 x 5"), Near(ScenoSafetyFactors::WarningThresholdFor(EScenoRiggingCategory::AerialTechnical), 6.25, 1e-9));

	TestEqual(TEXT("4,9:1 rouge"), static_cast<int32>(ScenoSafetyFactors::Classify(4.9, EScenoRiggingCategory::AerialTechnical)),
		static_cast<int32>(EScenoRiggingStatus::Critical));
	// Spec : rouge sous le minimum, orange sous 1,25 x le minimum : 5:1 pile est orange.
	TestEqual(TEXT("pile 5:1 orange"), static_cast<int32>(ScenoSafetyFactors::Classify(5.0, EScenoRiggingCategory::AerialTechnical)),
		static_cast<int32>(EScenoRiggingStatus::Warning));
	TestEqual(TEXT("pile 6,25:1 vert"), static_cast<int32>(ScenoSafetyFactors::Classify(6.25, EScenoRiggingCategory::AerialTechnical)),
		static_cast<int32>(EScenoRiggingStatus::Ok));
	TestEqual(TEXT("6,24:1 orange"), static_cast<int32>(ScenoSafetyFactors::Classify(6.24, EScenoRiggingCategory::AerialTechnical)),
		static_cast<int32>(EScenoRiggingStatus::Warning));
	TestEqual(TEXT("6,26:1 vert"), static_cast<int32>(ScenoSafetyFactors::Classify(6.26, EScenoRiggingCategory::AerialTechnical)),
		static_cast<int32>(EScenoRiggingStatus::Ok));

	FScenoStructure Structure;
	Structure.Name = TEXT("Levage");
	Structure.Hoists.Add(MakeHoist(TEXT("H1"), FVector(0.0, 0.0, 700.0), 200.0, EScenoRiggingCategory::AerialPublic));
	Structure.Hoists[0].ExtraLoadKg = 300.0;
	Structure.Hoists.Add(MakeHoist(TEXT("H2"), FVector(500.0, 0.0, 700.0), 550.0));
	Structure.Hoists[1].ExtraLoadKg = 100.0;
	Structure.Hoists.Add(MakeHoist(TEXT("H3"), FVector(1000.0, 0.0, 700.0), 1000.0));
	Structure.Hoists[2].ExtraLoadKg = 100.0;
	Structure.Hoists.Add(MakeHoist(TEXT("H4"), FVector(1500.0, 0.0, 700.0), 700.0, EScenoRiggingCategory::Sling));
	Structure.Hoists[3].ExtraLoadKg = 100.0;
	Structure.Hoists.Add(MakeHoist(TEXT("H5"), FVector(2000.0, 0.0, 700.0), 1000.0, EScenoRiggingCategory::Sling));
	Structure.Hoists[4].ExtraLoadKg = 100.0;

	FScenoStructureResult Result;
	FString Error;
	if (!TestTrue(TEXT("structure calculee"), ScenoTrussSolver::Solve(Structure, Result, Error)))
	{
		AddError(Error);
		return false;
	}

	TestEqual(TEXT("5 points"), Result.Hoists.Num(), 5);
	TestTrue(TEXT("H1 surcharge 300/200"), Near(Result.Hoists[0].SafetyFactor, 200.0 / 300.0, 1e-9));
	TestTrue(TEXT("H1 marge -100"), Near(Result.Hoists[0].MarginKg, -100.0, 1e-9));
	TestEqual(TEXT("H1 rouge"), static_cast<int32>(Result.Hoists[0].Status), static_cast<int32>(EScenoRiggingStatus::Critical));
	TestEqual(TEXT("alerte de surcharge"), Result.Alerts[0].Code, FString(TEXT("HOIST_OVERLOAD")));
	TestTrue(TEXT("H2 marge faible 5,5:1"), Result.Hoists[1].Status == EScenoRiggingStatus::Warning);
	TestEqual(TEXT("code marge"), Result.Alerts[1].Code, FString(TEXT("HOIST_MARGIN")));
	TestTrue(TEXT("H3 vert 10:1"), Result.Hoists[2].Status == EScenoRiggingStatus::Ok);
	// Elingue pile a 7:1 : au minimum, donc orange (pas encore de marge).
	TestTrue(TEXT("H4 elingue 7:1 orange"), Result.Hoists[3].Status == EScenoRiggingStatus::Warning);
	TestEqual(TEXT("code marge elingue"), Result.Alerts[2].Code, FString(TEXT("HOIST_MARGIN")));
	TestTrue(TEXT("H5 elingue 10:1 vert"), Result.Hoists[4].Status == EScenoRiggingStatus::Ok);
	TestEqual(TEXT("une alerte rouge"), Result.NumCritical, 1);
	TestEqual(TEXT("deux alertes orange"), Result.NumWarnings, 2);

	AddInfo(FString::Printf(TEXT("Coefficients : minimum %s - H1 %s:1 (%s), H2 %s:1 (%s), H3 %s:1 (%s), H4 %s:1 (%s), H5 %s:1 (%s)"),
		*Number(ScenoSafetyFactors::MinimumFor(EScenoRiggingCategory::AerialTechnical), 0),
		*Number(Result.Hoists[0].SafetyFactor, 2), *ScenoSafetyFactors::StatusLabel(Result.Hoists[0].Status),
		*Number(Result.Hoists[1].SafetyFactor, 2), *ScenoSafetyFactors::StatusLabel(Result.Hoists[1].Status),
		*Number(Result.Hoists[2].SafetyFactor, 2), *ScenoSafetyFactors::StatusLabel(Result.Hoists[2].Status),
		*Number(Result.Hoists[3].SafetyFactor, 2), *ScenoSafetyFactors::StatusLabel(Result.Hoists[3].Status),
		*Number(Result.Hoists[4].SafetyFactor, 2), *ScenoSafetyFactors::StatusLabel(Result.Hoists[4].Status)));

	return true;
}

/** Donnees constructeur absentes : refus explicite, jamais de valeur par defaut. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoRiggingMissingDataTest,
	"Sceno.Rigging.Solver.MissingData",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoRiggingMissingDataTest::RunTest(const FString& Parameters)
{
	const FScenoTrussSection Reference = MakeReferenceSection();

	// 1. Section sans module de flexion.
	FScenoTrussSection Incomplete = Reference;
	Incomplete.SectionModulusCm3 = 0.0;
	FScenoTrussSpan Span = MakeSpan(TEXT("P1"), Incomplete.Id, 10.0, 0.0);
	Span.Loads.Add(MakeLoad(TEXT("L1"), 100.0, 5.0));
	FScenoSpanResult SpanResult;
	FString Error;
	TestFalse(TEXT("section incomplete refusee"), ScenoTrussSolver::SolveSpan(Span, Incomplete, SpanResult, Error));
	TestTrue(TEXT("message de section incomplete"), Error.Contains(TEXT("incomplete")));

	// 2. Charge hors travee.
	FScenoTrussSpan OutOfSpan = MakeSpan(TEXT("P2"), Reference.Id, 10.0, 0.0);
	OutOfSpan.Loads.Add(MakeLoad(TEXT("L2"), 100.0, 12.0));
	TestFalse(TEXT("charge hors travee refusee"), ScenoTrussSolver::SolveSpan(OutOfSpan, Reference, SpanResult, Error));
	TestTrue(TEXT("message hors travee"), Error.Contains(TEXT("hors travee")));

	// 3. Section introuvable dans la structure.
	FScenoStructure UnknownSection;
	UnknownSection.Sections.Add(Reference);
	UnknownSection.Spans.Add(MakeSpan(TEXT("P3"), TEXT("section.absente"), 10.0, 0.0));
	FScenoStructureResult Result;
	TestFalse(TEXT("section introuvable refusee"), ScenoTrussSolver::Solve(UnknownSection, Result, Error));
	TestTrue(TEXT("message section introuvable"), Error.Contains(TEXT("introuvable")));

	// 4. Point de levage charge sans capacite.
	FScenoStructure NoCapacity;
	NoCapacity.Hoists.Add(MakeHoist(TEXT("H1"), FVector::ZeroVector, 0.0));
	NoCapacity.Hoists[0].ExtraLoadKg = 100.0;
	TestFalse(TEXT("capacite absente refusee"), ScenoTrussSolver::Solve(NoCapacity, Result, Error));
	TestTrue(TEXT("message de capacite"), Error.Contains(TEXT("capacite")));

	// 5. Structure vide.
	FScenoStructure Empty;
	TestFalse(TEXT("structure vide refusee"), ScenoTrussSolver::Solve(Empty, Result, Error));
	TestTrue(TEXT("message de structure vide"), Error.Contains(TEXT("vide")));

	return true;
}

/** Rapport PDF/CSV : valeurs coherentes avec le calcul, avertissement, alertes et recommandations. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoRiggingReportTest,
	"Sceno.Rigging.Report.Export",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoRiggingReportTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeRiggingTestDirectory(TEXT("rapport"));
	const FScenoTrussSection Section = MakeReferenceSection();

	FScenoStructure Structure;
	Structure.Name = TEXT("Pont principal");
	Structure.Sections.Add(Section);
	FScenoTrussSpan Span = MakeSpan(TEXT("P1"), Section.Id, 10.0, Section.SelfWeightKgPerM);
	Span.MaxUniformLoadKgPerM = 60.0;
	Span.HoistAId = TEXT("H1");
	Span.HoistBId = TEXT("H2");
	Span.Loads.Add(MakeLoad(TEXT("L1"), 120.0, 2.5));
	Span.Loads.Add(MakeLoad(TEXT("L2"), 120.0, 7.5));
	Structure.Spans.Add(Span);
	Structure.Hoists.Add(MakeHoist(TEXT("H1"), FVector(0.0, 0.0, 700.0), 250.0));
	Structure.Hoists.Add(MakeHoist(TEXT("H2"), FVector(1000.0, 0.0, 700.0), 250.0));

	FScenoStructureResult Result;
	FString Error;
	if (!TestTrue(TEXT("structure calculee"), ScenoTrussSolver::Solve(Structure, Result, Error)))
	{
		AddError(Error);
		return false;
	}

	TestTrue(TEXT("reactions egales 162,5 kg"), Near(Result.Spans[0].ReactionAKg, 162.5, 1e-3)
		&& Near(Result.Spans[0].ReactionBKg, 162.5, 1e-3));
	TestTrue(TEXT("charge totale 325 kg"), Near(Result.TotalLoadKg, 325.0, 1e-6));
	TestTrue(TEXT("au moins trois alertes"), Result.Alerts.Num() >= 3);
	TestTrue(TEXT("alerte de charge repartie"), Result.Alerts.ContainsByPredicate(
		[](const FScenoRiggingAlert& Alert) { return Alert.Code == TEXT("TRUSS_UNIFORM"); }));

	TArray<FString> Lines;
	ScenoRiggingReport::BuildLines(Structure, Result, TEXT("Salle Test"), Lines);
	TestTrue(TEXT("rapport detaille"), Lines.Num() > 30);
	TestTrue(TEXT("avertissement present"), Lines.ContainsByPredicate(
		[](const FString& Line) { return Line.Contains(TEXT("bureau d'etudes")); }));

	const FString PdfPath = Directory / TEXT("rapport.pdf");
	const FString CsvPath = Directory / TEXT("rapport.csv");
	const double PdfStart = FPlatformTime::Seconds();
	if (!TestTrue(TEXT("PDF ecrit"), ScenoRiggingReport::WritePdf(Structure, Result, TEXT("Salle Test"), PdfPath, Error)))
	{
		AddError(Error);
		return false;
	}
	const double PdfMs = (FPlatformTime::Seconds() - PdfStart) * 1000.0;

	const double CsvStart = FPlatformTime::Seconds();
	if (!TestTrue(TEXT("CSV ecrit"), ScenoRiggingReport::WriteCsv(Structure, Result, CsvPath, TEXT(';'), Error)))
	{
		AddError(Error);
		return false;
	}
	const double CsvMs = (FPlatformTime::Seconds() - CsvStart) * 1000.0;

	FString Pdf;
	TestTrue(TEXT("PDF relu"), FFileHelper::LoadFileToString(Pdf, *PdfPath));
	TestTrue(TEXT("titre du rapport"), Pdf.Contains(TEXT("RAPPORT DE CALCUL STATIQUE")));
	TestTrue(TEXT("nom de la structure"), Pdf.Contains(TEXT("Pont principal")));
	TestTrue(TEXT("nom du projet"), Pdf.Contains(TEXT("Salle Test")));
	TestTrue(TEXT("avertissement imprime"), Pdf.Contains(TEXT("validation par un bureau d'etudes")));
	TestTrue(TEXT("section imprimee"), Pdf.Contains(TEXT("sx30")));
	TestTrue(TEXT("moment imprime"), Pdf.Contains(*Number(Result.Spans[0].MaxMomentKgM, 1)));
	TestTrue(TEXT("fleche imprimee"), Pdf.Contains(*Number(Result.Spans[0].MaxDeflectionMm, 1)));
	TestTrue(TEXT("coef de levage imprime"), Pdf.Contains(*Number(Result.Hoists[0].SafetyFactor, 2)));
	TestTrue(TEXT("alerte imprimee"), Pdf.Contains(TEXT("TRUSS_UNIFORM")));
	TestTrue(TEXT("recommandation imprimee"), Pdf.Contains(TEXT("repartir")));

	const int64 PdfBytes = IFileManager::Get().FileSize(*PdfPath);
	TestTrue(TEXT("PDF non vide"), PdfBytes > 1000);

	FString Csv;
	TestTrue(TEXT("CSV relu"), FFileHelper::LoadFileToString(Csv, *CsvPath));
	TestTrue(TEXT("entete section"), Csv.Contains(TEXT("section;Id;Nom")));
	TestTrue(TEXT("ligne de pont"), Csv.Contains(TEXT("pont;P1;10.000")));
	TestTrue(TEXT("ligne de levage"), Csv.Contains(TEXT("levage;H1;")));
	TestTrue(TEXT("ligne d'alerte"), Csv.Contains(TEXT("alerte;Alerte;")));
	const int64 CsvBytes = IFileManager::Get().FileSize(*CsvPath);
	TestTrue(TEXT("CSV non vide"), CsvBytes > 500);

	// Mesure : structure de 40 ponts x 8 charges, calcul seul.
	FScenoStructure Bench;
	Bench.Name = TEXT("Banc");
	Bench.Sections.Add(Section);
	for (int32 SpanIndex = 0; SpanIndex < 40; ++SpanIndex)
	{
		FScenoTrussSpan BenchSpan = MakeSpan(FString::Printf(TEXT("B%d"), SpanIndex), Section.Id,
			12.0, Section.SelfWeightKgPerM);
		BenchSpan.MaxUniformLoadKgPerM = 250.0;
		for (int32 LoadIndex = 0; LoadIndex < 8; ++LoadIndex)
		{
			BenchSpan.Loads.Add(MakeLoad(FString::Printf(TEXT("BL%d"), LoadIndex), 40.0,
				1.0 + 1.4 * LoadIndex));
		}
		Bench.Spans.Add(BenchSpan);
	}

	FScenoStructureResult BenchResult;
	const double SolveStart = FPlatformTime::Seconds();
	const bool bBenchSolved = ScenoTrussSolver::Solve(Bench, BenchResult, Error);
	const double SolveMs = (FPlatformTime::Seconds() - SolveStart) * 1000.0;
	TestTrue(TEXT("banc calcule"), bBenchSolved);
	TestEqual(TEXT("40 ponts"), BenchResult.Spans.Num(), 40);

	AddInfo(FString::Printf(TEXT("Rapport : PDF %.3f ms (%lld o), CSV %.3f ms (%lld o), 40 ponts x 8 charges %.2f ms, %d alertes"),
		PdfMs, PdfBytes, CsvMs, CsvBytes, SolveMs, Result.Alerts.Num()));

	return true;
}

/** Overlay 3D : couleurs par etat, fleche exageree x100, points de levage annotes. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoRiggingOverlayTest,
	"Sceno.Rigging.Overlay.Charges",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoRiggingOverlayTest::RunTest(const FString& Parameters)
{
	const FScenoTrussSection Section = MakeStiffSection();

	FScenoStructure Structure;
	Structure.Name = TEXT("Overlay");
	Structure.Sections.Add(Section);

	FScenoTrussSpan Green = MakeSpan(TEXT("P1"), Section.Id, 6.0, Section.SelfWeightKgPerM);
	Green.MaxUniformLoadKgPerM = 300.0;
	Green.HoistAId = TEXT("HW");
	Green.HoistBId = TEXT("HE");
	Green.Loads.Add(MakeLoad(TEXT("L1"), 50.0, 2.0));
	Green.Loads.Add(MakeLoad(TEXT("L2"), 50.0, 4.0));
	Structure.Spans.Add(Green);

	FScenoTrussSpan Red = MakeSpan(TEXT("P2"), Section.Id, 6.0, Section.SelfWeightKgPerM);
	Red.MaxUniformLoadKgPerM = 30.0;
	Red.HoistAId = TEXT("H2W");
	Red.HoistBId = TEXT("H2E");
	Red.Loads.Add(MakeLoad(TEXT("L3"), 400.0, 3.0));
	Structure.Spans.Add(Red);

	Structure.Hoists.Add(MakeHoist(TEXT("HW"), FVector(0.0, 0.0, 700.0), 2000.0));
	Structure.Hoists.Add(MakeHoist(TEXT("HE"), FVector(600.0, 0.0, 700.0), 2000.0));
	Structure.Hoists.Add(MakeHoist(TEXT("H2W"), FVector(0.0, 400.0, 700.0), 500.0));
	Structure.Hoists.Add(MakeHoist(TEXT("H2E"), FVector(600.0, 400.0, 700.0), 500.0));

	FScenoStructureResult Result;
	FString Error;
	if (!TestTrue(TEXT("structure calculee"), ScenoTrussSolver::Solve(Structure, Result, Error)))
	{
		AddError(Error);
		return false;
	}
	TestEqual(TEXT("P1 vert"), static_cast<int32>(Result.Spans[0].Status), static_cast<int32>(EScenoRiggingStatus::Ok));
	TestEqual(TEXT("P2 rouge"), static_cast<int32>(Result.Spans[1].Status), static_cast<int32>(EScenoRiggingStatus::Critical));

	FScenoRiggingOverlay Overlay;
	const double BuildStart = FPlatformTime::Seconds();
	if (!TestTrue(TEXT("overlay construit"), ScenoRiggingOverlayBuilder::Build(Structure, Result, Overlay, Error)))
	{
		AddError(Error);
		return false;
	}
	const double BuildMs = (FPlatformTime::Seconds() - BuildStart) * 1000.0;

	TestEqual(TEXT("2 ponts"), Overlay.Spans.Num(), 2);
	TestTrue(TEXT("couleur verte"), Overlay.Spans[0].Color.Equals(ScenoSafetyFactors::StatusColor(EScenoRiggingStatus::Ok)));
	TestTrue(TEXT("couleur rouge"), Overlay.Spans[1].Color.Equals(ScenoSafetyFactors::StatusColor(EScenoRiggingStatus::Critical)));
	TestEqual(TEXT("axe de 2 points"), Overlay.Spans[0].AxisPoints.Num(), 2);
	TestEqual(TEXT("65 points de fleche"), Overlay.Spans[0].DeflectionPoints.Num(), 65);
	TestTrue(TEXT("exageration x100"), Near(Overlay.Spans[0].Exaggeration, 100.0, 1e-9));
	TestTrue(TEXT("fleche vers le bas"), Overlay.Spans[0].DeflectionPoints[32].Z
		< Overlay.Spans[0].AxisPoints[0].Z - 1.0);
	TestTrue(TEXT("fleche exageree = 10 x mm"), Near(
		Overlay.Spans[0].AxisPoints[0].Z - Overlay.Spans[0].DeflectionPoints[32].Z,
		Result.Spans[0].MaxDeflectionMm * 10.0, 0.02));
	TestTrue(TEXT("etiquette de pont"), Overlay.Spans[0].Label.Contains(TEXT("%")));
	TestTrue(TEXT("etiquette de pont en mm"), Overlay.Spans[0].Label.Contains(TEXT("mm")));

	TestEqual(TEXT("4 points de levage"), Overlay.Hoists.Num(), 4);
	TestTrue(TEXT("etiquette de levage"), Overlay.Hoists[0].Label.Contains(TEXT("kg"))
		&& Overlay.Hoists[0].Label.Contains(TEXT(":")));
	TestTrue(TEXT("position de levage"), Overlay.Hoists[1].Position.Equals(FVector(600.0, 0.0, 700.0)));

	TestTrue(TEXT("legende renseignee"), Overlay.Legend.Num() >= 2);
	TestTrue(TEXT("legende avec vert"), Overlay.Legend.ContainsByPredicate(
		[](const FScenoRiggingLegendEntry& Entry)
		{
			return Entry.Status == EScenoRiggingStatus::Ok && Entry.Count >= 3;
		}));
	TestTrue(TEXT("legende avec rouge"), Overlay.Legend.ContainsByPredicate(
		[](const FScenoRiggingLegendEntry& Entry)
		{
			return Entry.Status == EScenoRiggingStatus::Critical && Entry.Count == 3;
		}));
	TestEqual(TEXT("alertes rouges reprises"), Overlay.NumCritical, Result.NumCritical);

	AddInfo(FString::Printf(TEXT("Overlay : %.3f ms, %d ponts, %d points, taux P1 %s %%, fleche P1 %s mm, %d alertes rouges"),
		BuildMs, Overlay.Spans.Num(), Overlay.Hoists.Num(),
		*Number(Result.Spans[0].Utilization * 100.0, 1), *Number(Result.Spans[0].MaxDeflectionMm, 1),
		Overlay.NumCritical));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
