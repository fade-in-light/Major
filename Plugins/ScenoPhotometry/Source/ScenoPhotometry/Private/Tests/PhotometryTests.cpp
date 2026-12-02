// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "ScenoUnits.h"
#include "Misc/Paths.h"
#include "Photo/ScenoPhotoPersistence.h"
#include "Photo/IesParser.h"
#include "Photo/LdtParser.h"
#include "Photo/LuxMapper.h"
#include "Photo/ScenoPhotometry.h"

namespace
{
	FString FixturePath(const TCHAR* Relative)
	{
		return FPaths::ProjectDir() / TEXT("Tests/Fixtures") / Relative;
	}

	/** Reference : parseur Python independant sur les memes fichiers constructeur. */
	struct FFix
	{
		const TCHAR* File;
		const TCHAR* Label;
		int32 NumVerticals;
		int32 NumHorizontals;
		float PeakCd;
		float Cd0;
		float BeamDeg;
		float FieldDeg;
		float DistanceM;
		float VerticalDeg;
		float AzimuthDeg;
		float FourthVerticalDeg;
		float LuxAxis;
		float LuxAtVertical;
		float LuxAtVerticalAzimuth;
		float LuxAt20Deg;
	};

	const FFix Fixtures[] = {
		{ TEXT("IES/ETC_SourceFour_19deg_750W.ies"), TEXT("ETC Source Four 19 deg"),
			46, 181, 255884.544f, 240842.0736f, 14.0509f, 18.9792f, 5.f, 6.f, 44.f, 12.f,
			9633.682944f, 6043.781036f, 7008.735494f, 186.771415f },
		{ TEXT("IES/ETC_SourceFour_36deg_750W.ies"), TEXT("ETC Source Four 36 deg"),
			46, 181, 103167.3792f, 100443.7728f, 23.6430f, 33.5704f, 5.f, 10.f, 44.f, 20.f,
			4017.750912f, 2151.283008f, 2173.092230f, 59.842753f },
		{ TEXT("IES/ETC_SourceFourPAR_NSP_750W.ies"), TEXT("ETC Source Four PAR NSP"),
			46, 181, 346871.25f, 346871.25f, 10.4337f, 18.9495f, 4.f, 6.f, 44.f, 12.f,
			21679.453125f, 8125.526702f, 7484.936502f, 758.472767f },
		{ TEXT("IES/ETC_SourceFourFresnel_Spot_750W.ies"), TEXT("ETC Source Four Fresnel spot"),
			61, 241, 126308.789f, 125869.297f, 10.8036f, 20.6773f, 6.f, 10.5f, 45.f, 18.f,
			3496.369358f, 312.909352f, 318.225714f, 0.f },
		{ TEXT("IES/ETC_ColorSourcePAR_ML.ies"), TEXT("ETC ColorSource PAR ML"),
			61, 241, 15303.4911354f, 15303.4911354f, 43.2414f, 59.6984f, 3.f, 10.5f, 45.f, 21.f,
			1700.387904f, 1566.114443f, 906.603941f, 856.367007f },
	};

	FScenoPhotoSource MakeSource(const FScenoPhotometricProfile& Profile)
	{
		FScenoPhotoSource Source;
		Source.Id = TEXT("fixture");
		Source.Profile = Profile;
		Source.PositionCm = FVector(0.0, 0.0, 1000.0);
		Source.AimDirection = FVector(0.0, 0.0, -1.0);
		Source.UpDirection = FVector(1.0, 0.0, 0.0);
		Source.Dimming = 1.f;
		FString Error;
		ScenoPhotometry::PrepareSource(Source, Error);
		return Source;
	}

	/** Point a distance donnee, angle vertical et azimut (degres) dans le plan de la source. */
	FVector PointAt(const FScenoPhotoSource& Source, float DistanceM, float VerticalDeg, float AzimuthDeg)
	{
		const FVector Aim = Source.AimDirection.GetSafeNormal();
		const FVector Right = FVector::CrossProduct(Source.UpDirection, Aim).GetSafeNormal();
		const FVector Up = FVector::CrossProduct(Aim, Right).GetSafeNormal();
		const float V = FMath::DegreesToRadians(VerticalDeg);
		const float H = FMath::DegreesToRadians(AzimuthDeg);
		const float DistanceCm = ScenoUnits::ToUe(DistanceM);
		return Source.PositionCm
			+ Aim * (DistanceCm * FMath::Cos(V))
			+ Up * (DistanceCm * FMath::Sin(V) * FMath::Cos(H))
			+ Right * (DistanceCm * FMath::Sin(V) * FMath::Sin(H));
	}

	float RelativeErrorPercent(float Measured, float Reference)
	{
		return Reference != 0.f ? FMath::Abs(Measured - Reference) / FMath::Abs(Reference) * 100.f : 0.f;
	}

	bool ParseFixture(const FFix& Fixture, FScenoPhotometricProfile& OutProfile, FString& OutError)
	{
		OutProfile = FScenoPhotometricProfile();
		return FScenoIesParser::ParseFile(FixturePath(Fixture.File), OutProfile, OutError);
	}
}

/** Les cinq fichiers IES reels se parsent et retrouvent les valeurs de reference. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoPhotoIesFixturesTest,
	"Sceno.Photo.Ies.RealFixtures",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoPhotoIesFixturesTest::RunTest(const FString& Parameters)
{
	float WorstError = 0.f;
	for (const FFix& Fixture : Fixtures)
	{
		FScenoPhotometricProfile Profile;
		FString Error;
		TestTrue(FString::Printf(TEXT("%s : parse"), Fixture.Label),
			ParseFixture(Fixture, Profile, Error));
		if (!Error.IsEmpty())
		{
			AddError(FString::Printf(TEXT("%s : %s"), Fixture.Label, *Error));
			continue;
		}

		TestEqual(FString::Printf(TEXT("%s : angles verticaux"), Fixture.Label),
			Profile.NumVerticals(), Fixture.NumVerticals);
		TestEqual(FString::Printf(TEXT("%s : plans C"), Fixture.Label),
			Profile.NumHorizontals(), Fixture.NumHorizontals);

		const float Peak = Profile.Candela[0];
		float MaxValue = 0.f;
		for (const float Value : Profile.Candela)
		{
			MaxValue = FMath::Max(MaxValue, Value);
		}
		const float PeakError = RelativeErrorPercent(MaxValue, Fixture.PeakCd);
		const float Cd0Error = RelativeErrorPercent(Profile.Candela[0], Fixture.Cd0);
		WorstError = FMath::Max3(WorstError, PeakError, Cd0Error);
		TestTrue(FString::Printf(TEXT("%s : pic %.3f cd (ref %.3f)"), Fixture.Label, MaxValue, Fixture.PeakCd),
			PeakError < 0.2f);
		TestTrue(FString::Printf(TEXT("%s : intensite axiale %.3f cd (ref %.3f)"), Fixture.Label, Peak, Fixture.Cd0),
			Cd0Error < 0.2f);

		TestTrue(FString::Printf(TEXT("%s : faisceau %.4f deg (ref %.4f)"), Fixture.Label,
			Profile.BeamAngleDeg, Fixture.BeamDeg),
			FMath::Abs(Profile.BeamAngleDeg - Fixture.BeamDeg) < 0.5f);
		TestTrue(FString::Printf(TEXT("%s : champ %.4f deg (ref %.4f)"), Fixture.Label,
			Profile.FieldAngleDeg, Fixture.FieldDeg),
			FMath::Abs(Profile.FieldAngleDeg - Fixture.FieldDeg) < 0.5f);
		TestTrue(FString::Printf(TEXT("%s : flux %.1f lm"), Fixture.Label, Profile.LuminousFluxLm),
			Profile.LuminousFluxLm > 0.f);

		AddInfo(FString::Printf(
			TEXT("%s : %d x %d angles, pic %.3f cd, cd0 %.3f, faisceau %.3f deg, champ %.3f deg, flux %.1f lm"),
			Fixture.Label, Profile.NumHorizontals(), Profile.NumVerticals(), MaxValue, Profile.Candela[0],
			Profile.BeamAngleDeg, Profile.FieldAngleDeg, Profile.LuminousFluxLm));
	}
	AddInfo(FString::Printf(TEXT("Ecart maximal pic/cd0 vs reference : %.4f %%"), WorstError));
	TestTrue(TEXT("ecart pic et cd0 < 0,2 %"), WorstError < 0.2f);
	return true;
}

/** Un IES invalide est rejete avec un message explicite, jamais avec un profil vide. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoPhotoIesInvalidTest,
	"Sceno.Photo.Ies.Invalid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoPhotoIesInvalidTest::RunTest(const FString& Parameters)
{
	auto ExpectFailure = [this](const FString& Label, const FString& Text, const TCHAR* ExpectedFragment)
	{
		FScenoPhotometricProfile Profile;
		FString Error;
		const bool bParsed = FScenoIesParser::ParseString(Text, TEXT("test.ies"), Profile, Error);
		TestFalse(Label, bParsed);
		TestTrue(FString::Printf(TEXT("%s : message '%s'"), *Label, *Error),
			Error.Contains(ExpectedFragment));
		AddInfo(FString::Printf(TEXT("%s -> %s"), *Label, *Error));
	};

	ExpectFailure(TEXT("en-tete absent"),
		TEXT("NOTIES\nTILT=NONE\n1 1000 1 3 1 1 1 0 0 0\n1 1 1\n0 45 90\n0\n0 0 0\n"),
		TEXT("IESNA"));

	ExpectFailure(TEXT("TILT externe"),
		TEXT("IESNA:LM-63-2002\nTILT=ext.ies\n1 1000 1 3 1 1 1 0 0 0\n1 1 1\n0 45 90\n0\n1 1 1\n"),
		TEXT("TILT"));

	ExpectFailure(TEXT("matrice tronquee"),
		TEXT("IESNA:LM-63-2002\nTILT=NONE\n1 1000 1 3 2 1 1 0 0 0\n1 1 1\n0 45 90\n0 90\n100 100 100\n100 100\n"),
		TEXT("tronque"));

	ExpectFailure(TEXT("multiplicateur nul"),
		TEXT("IESNA:LM-63-2002\nTILT=NONE\n1 1000 0 3 1 1 1 0 0 0\n1 1 1\n0 45 90\n0\n100 100 100\n"),
		TEXT("multiplicateur"));

	ExpectFailure(TEXT("angles non croissants"),
		TEXT("IESNA:LM-63-2002\nTILT=NONE\n1 1000 1 3 1 1 1 0 0 0\n1 1 1\n0 90 45\n0\n100 100 100\n"),
		TEXT("croissants"));
	return true;
}

/** Le LDT reel (laboratoire Viso) est converti en candelas absolues. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoPhotoLdtTest,
	"Sceno.Photo.Ldt.RealFixture",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoPhotoLdtTest::RunTest(const FString& Parameters)
{
	FScenoPhotometricProfile Profile;
	FString Error;
	TestTrue(TEXT("LDT Prolicht : parse"),
		FScenoLdtParser::ParseFile(FixturePath(TEXT("LDT/Prolicht_E30-0019_20.ldt")), Profile, Error));
	if (!Error.IsEmpty())
	{
		AddError(Error);
		return false;
	}

	TestEqual(TEXT("LDT : plans C"), Profile.NumHorizontals(), 20);
	TestEqual(TEXT("LDT : gammas"), Profile.NumVerticals(), 37);
	TestTrue(FString::Printf(TEXT("LDT : flux %.1f lm"), Profile.LuminousFluxLm),
		FMath::IsNearlyEqual(Profile.LuminousFluxLm, 5134.f, 1.f));
	TestTrue(TEXT("LDT : nom luminaire"), Profile.Name.Contains(TEXT("Prolicht E30-0019")));
	TestTrue(FString::Printf(TEXT("LDT : fabricant '%s'"), *Profile.Manufacturer),
		Profile.Manufacturer.Contains(TEXT("Ingemann")));

	const float Cd0 = Profile.CandelaAt(0.f, 0.f);
	float MaxValue = 0.f;
	for (const float Value : Profile.Candela)
	{
		MaxValue = FMath::Max(MaxValue, Value);
	}
	TestTrue(FString::Printf(TEXT("LDT : cd(0,0) %.3f (ref 1386.807)"), Cd0),
		RelativeErrorPercent(Cd0, 1386.807f) < 0.2f);
	TestTrue(FString::Printf(TEXT("LDT : pic %.3f cd (ref 1424.527)"), MaxValue),
		RelativeErrorPercent(MaxValue, 1424.527f) < 0.2f);

	AddInfo(FString::Printf(TEXT("LDT Prolicht : %d x %d, flux %.1f lm, cd(0,0) %.3f, pic %.3f, faisceau %.3f, champ %.3f"),
		Profile.NumHorizontals(), Profile.NumVerticals(), Profile.LuminousFluxLm, Cd0, MaxValue,
		Profile.BeamAngleDeg, Profile.FieldAngleDeg));
	return true;
}

/** Les cinq projecteurs retrouvent les eclairements de reference a moins de 3 %. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoPhotoFiveFixturesTest,
	"Sceno.Photo.Calc.FiveFixtures",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoPhotoFiveFixturesTest::RunTest(const FString& Parameters)
{
	float WorstError = 0.f;
	for (const FFix& Fixture : Fixtures)
	{
		FScenoPhotometricProfile Profile;
		FString Error;
		if (!ParseFixture(Fixture, Profile, Error))
		{
			AddError(FString::Printf(TEXT("%s : %s"), Fixture.Label, *Error));
			continue;
		}
		const FScenoPhotoSource Source = MakeSource(Profile);
		const float MaintenanceFactor = 1.f;
		const FVector AxisPoint = PointAt(Source, Fixture.DistanceM, 0.f, 0.f);
		const FVector VerticalPoint = PointAt(Source, Fixture.DistanceM, Fixture.VerticalDeg, 0.f);
		const FVector AzimuthPoint = PointAt(Source, Fixture.DistanceM, Fixture.VerticalDeg, Fixture.AzimuthDeg);
		const FVector TwentyPoint = PointAt(Source, Fixture.DistanceM, Fixture.FourthVerticalDeg, 0.f);

		const float Measured[4] = {
			ScenoPhotometry::IlluminanceLux(Source, AxisPoint, MaintenanceFactor),
			ScenoPhotometry::IlluminanceLux(Source, VerticalPoint, MaintenanceFactor),
			ScenoPhotometry::IlluminanceLux(Source, AzimuthPoint, MaintenanceFactor),
			ScenoPhotometry::IlluminanceLux(Source, TwentyPoint, MaintenanceFactor) };
		const float Reference[4] = {
			Fixture.LuxAxis, Fixture.LuxAtVertical, Fixture.LuxAtVerticalAzimuth, Fixture.LuxAt20Deg };

		for (int32 Index = 0; Index < 4; ++Index)
		{
			const float ErrorPercent = RelativeErrorPercent(Measured[Index], Reference[Index]);
			WorstError = FMath::Max(WorstError, ErrorPercent);
			TestTrue(FString::Printf(
				TEXT("%s point %d : %.3f lx (ref %.3f, ecart %.3f %%)"),
				Fixture.Label, Index, Measured[Index], Reference[Index], ErrorPercent),
				ErrorPercent < 3.f);
			AddInfo(FString::Printf(TEXT("%s point %d : mesure %.3f lx / reference %.3f lx -> %.3f %%"),
				Fixture.Label, Index, Measured[Index], Reference[Index], ErrorPercent));
		}
	}
	AddInfo(FString::Printf(TEXT("Ecart maximal 5 projecteurs : %.4f %% (limite 3 %%)"), WorstError));
	TestTrue(TEXT("ecart maximal < 3 %"), WorstError < 3.f);
	return true;
}

/** Unites et loi de l'inverse du carre. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoPhotoUnitsTest,
	"Sceno.Photo.Calc.Units",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoPhotoUnitsTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("1 fc = 10,7639104 lx"),
		FMath::IsNearlyEqual(ScenoPhotometry::FootCandlesToLux(1.f), 10.7639104f, 1.e-4f));
	TestTrue(TEXT("10 763,9104 lx = 1000 fc"),
		FMath::IsNearlyEqual(ScenoPhotometry::LuxToFootCandles(10763.9104f), 1000.f, 1.e-2f));

	FScenoPhotometricProfile Profile;
	FString Error;
	const FFix& Par = Fixtures[2];
	if (!ParseFixture(Par, Profile, Error))
	{
		AddError(Error);
		return false;
	}
	const FScenoPhotoSource Source = MakeSource(Profile);
	const FVector Point = PointAt(Source, 4.f, 0.f, 0.f);
	const float Lux = ScenoPhotometry::IlluminanceLux(Source, Point, 0.8f);
	const float Expected = Par.Cd0 / 16.f * 0.8f;
	TestTrue(FString::Printf(TEXT("PAR NSP a 4 m, MF 0,8 : %.4f lx (attendu %.4f)"), Lux, Expected),
		RelativeErrorPercent(Lux, Expected) < 0.01f);
	TestTrue(FString::Printf(TEXT("conversion : %.2f fc"), ScenoPhotometry::LuxToFootCandles(Lux)),
		FMath::IsNearlyEqual(ScenoPhotometry::LuxToFootCandles(Lux), Lux / 10.7639104f, 1.e-3f));

	// Derriere le projecteur : aucune contribution.
	const FVector Behind = Source.PositionCm + FVector(0.0, 0.0, 500.0);
	TestEqual(TEXT("point derriere la source = 0 lux"),
		ScenoPhotometry::IlluminanceLux(Source, Behind, 1.f), 0.f);
	return true;
}

/** Dix sources s'additionnent lineairement, sans saturation. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoPhotoMultiSourceTest,
	"Sceno.Photo.Calc.MultiSource",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoPhotoMultiSourceTest::RunTest(const FString& Parameters)
{
	FScenoPhotometricProfile Profile;
	FString Error;
	if (!ParseFixture(Fixtures[4], Profile, Error))
	{
		AddError(Error);
		return false;
	}

	const FVector Target(0.0, 0.0, 0.0);
	TArray<FScenoPhotoSource> Sources;
	for (int32 Index = 0; Index < 10; ++Index)
	{
		FScenoPhotoSource Source;
		Source.Id = FString::Printf(TEXT("wash_%d"), Index);
		Source.Profile = Profile;
		Source.PositionCm = FVector(-450.f + 100.f * Index, (Index % 2 == 0) ? -200.f : 200.f, 300.f);
		Source.AimDirection = (Target - Source.PositionCm).GetSafeNormal();
		Source.UpDirection = FVector(1.0, 0.0, 0.0);
		Source.Dimming = 0.7f + 0.03f * Index;
		Source.FrostTransmission = 0.9f;
		Source.IrisTransmission = 1.f - 0.01f * Index;
		Source.GoboTransmission = 1.f;
		Source.Id = FString::Printf(TEXT("wash_%d"), Index);
		if (!ScenoPhotometry::PrepareSource(Source, Error))
		{
			AddError(Error);
			return false;
		}
		Sources.Add(Source);
	}

	float Expected = 0.f;
	for (const FScenoPhotoSource& Source : Sources)
	{
		Expected += ScenoPhotometry::IlluminanceLux(Source, Target, 0.8f);
	}
	const float Sum = ScenoPhotometry::SumIlluminanceLux(Sources, Target, 0.8f);
	TestTrue(FString::Printf(TEXT("somme 10 sources : %.3f lx (attendu %.3f)"), Sum, Expected),
		RelativeErrorPercent(Sum, Expected) < 1.e-4f);
	TestTrue(FString::Printf(TEXT("aucune saturation : %.0f lx"), Sum), Sum > 1000.f);
	AddInfo(FString::Printf(TEXT("10 sources : %.3f lx, moyenne %.3f lx/source"), Sum, Sum / 10.f));

	// Dix copies identiques : exactement dix fois une source.
	TArray<FScenoPhotoSource> Copies;
	for (int32 Index = 0; Index < 10; ++Index)
	{
		Copies.Add(Sources[0]);
	}
	const float Single = ScenoPhotometry::IlluminanceLux(Sources[0], Target, 0.8f);
	const float Ten = ScenoPhotometry::SumIlluminanceLux(Copies, Target, 0.8f);
	TestTrue(FString::Printf(TEXT("10 copies = 10 x %.3f lx -> %.3f lx"), Single, Ten),
		RelativeErrorPercent(Ten, Single * 10.f) < 1.e-4f);
	return true;
}

/** Cartographie : occlusion, statistiques, MF et coherence CSV/UI. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoPhotoLuxMapTest,
	"Sceno.Photo.Map.Grid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoPhotoLuxMapTest::RunTest(const FString& Parameters)
{
	FScenoPhotometricProfile Profile;
	FString Error;
	if (!ParseFixture(Fixtures[1], Profile, Error))
	{
		AddError(Error);
		return false;
	}
	FScenoPhotoSource Source = MakeSource(Profile);
	Source.PositionCm = FVector(0.0, 0.0, 500.0);
	Source.AimDirection = FVector(0.0, 0.0, -1.0);
	ScenoPhotometry::PrepareSource(Source, Error);
	const TArray<FScenoPhotoSource> Sources{ Source };

	FScenoLuxGrid Grid;
	Grid.OriginCm = FVector(-450.0, -450.0, 0.0);
	Grid.AxisXCm = FVector(1.0, 0.0, 0.0);
	Grid.AxisYCm = FVector(0.0, 1.0, 0.0);
	Grid.SpacingCm = 10.f;
	Grid.MaintenanceFactor = 0.8f;
	Grid.ResetSamples(91, 91, 10.f);

	const FScenoPhotoOcclusionDelegate NoOcclusion;
	TestTrue(TEXT("cartographie sans occlusion"), FScenoLuxMapper::Map(Sources, Grid, NoOcclusion, Error));
	if (!Error.IsEmpty())
	{
		AddError(Error);
		return false;
	}
	const float FullCenter = Grid.SampleLux(45, 45);
	TestTrue(FString::Printf(TEXT("centre non nul : %.3f lx"), FullCenter), FullCenter > 0.f);

	FScenoLuxGrid Occluded;
	Occluded.OriginCm = Grid.OriginCm;
	Occluded.AxisXCm = Grid.AxisXCm;
	Occluded.AxisYCm = Grid.AxisYCm;
	Occluded.SpacingCm = 10.f;
	Occluded.MaintenanceFactor = 0.8f;
	Occluded.ResetSamples(91, 91, 10.f);
	FScenoPhotoOcclusionDelegate BlockHalf;
	BlockHalf.BindLambda([](const FVector&, const FVector& Point, int32, float& OutTransmission) -> bool
	{
		OutTransmission = Point.X < 0.0 ? 0.f : 1.f;
		return true;
	});
	TestTrue(TEXT("cartographie avec occlusion"), FScenoLuxMapper::Map(Sources, Occluded, BlockHalf, Error));
	TestEqual(TEXT("moitie cachee = 0 lux"), Occluded.SampleLux(0, 45), 0.f);
	TestTrue(TEXT("moitie eclairee inchangee"),
		FMath::IsNearlyEqual(Occluded.SampleLux(90, 45), Grid.SampleLux(90, 45), 1.e-3f));

	const FScenoPhotometryPanel Panel = FScenoLuxMapper::BuildPanel(
		Grid, Sources, Source.Id, Grid.SamplePositionCm(45, 45));
	TestEqual(TEXT("panel : nombre d'echantillons"), Panel.Stats.SampleCount, 91 * 91);
	TestEqual(TEXT("panel : 6 bandes de legende"), Panel.Legend.Num(), 6);
	TestTrue(TEXT("panel : max >= moyenne >= min"),
		Panel.Stats.MaxLux >= Panel.Stats.AverageLux && Panel.Stats.AverageLux >= Panel.Stats.MinLux);
	TestEqual(TEXT("panel : lux au point = echantillon central"),
		Panel.Stats.LuxAtPoint, Grid.SampleLux(45, 45));

	FScenoLuxGrid Rescaled = Grid;
	FScenoLuxMapper::RescaleMaintenance(Rescaled, 0.4f);
	TestTrue(TEXT("MF 0,8 -> 0,4 divise les lux par 2"),
		FMath::IsNearlyEqual(Rescaled.SampleLux(45, 45), FullCenter * 0.5f, 1.e-3f));
	TestTrue(TEXT("MF stocke"), FMath::IsNearlyEqual(Rescaled.MaintenanceFactor, 0.4f));

	const FString Csv = FScenoLuxMapper::ExportCsv(Grid, Panel);
	TArray<FString> Lines;
	Csv.ParseIntoArrayLines(Lines, false);
	int32 HeaderIndex = INDEX_NONE;
	for (int32 Index = 0; Index < Lines.Num(); ++Index)
	{
		if (Lines[Index].StartsWith(TEXT("x_cm,y_cm,lux")))
		{
			HeaderIndex = Index;
			break;
		}
	}
	TestTrue(TEXT("CSV : entete present"), HeaderIndex != INDEX_NONE);
	if (HeaderIndex != INDEX_NONE)
	{
		int32 DataLines = 0;
		for (int32 Index = HeaderIndex + 1; Index < Lines.Num(); ++Index)
		{
			if (!Lines[Index].TrimStartAndEnd().IsEmpty())
			{
				++DataLines;
			}
		}
		TestEqual(TEXT("CSV : nombre de lignes de donnees"), DataLines, 91 * 91);
		TArray<FString> FirstRow;
		Lines[HeaderIndex + 1].ParseIntoArray(FirstRow, TEXT(","), false);
		TestEqual(TEXT("CSV : 3 colonnes"), FirstRow.Num(), 3);
		if (FirstRow.Num() == 3)
		{
			TestEqual(TEXT("CSV : lux identique a l'UI"), FirstRow[2],
				FString::Printf(TEXT("%.3f"), Grid.SampleLux(0, 0)));
		}
	}
	AddInfo(FString::Printf(TEXT("grille 91 x 91, min %.3f / moyenne %.3f / max %.3f lx, CSV %d octets"),
		Panel.Stats.MinLux, Panel.Stats.AverageLux, Panel.Stats.MaxLux, Csv.Len()));
	return true;
}

/** 100 000 echantillons en moins de 200 ms (CPU, une source). */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoPhotoLuxMapPerfTest,
	"Sceno.Photo.Map.Performance",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoPhotoLuxMapPerfTest::RunTest(const FString& Parameters)
{
	FScenoPhotometricProfile Profile;
	FString Error;
	if (!ParseFixture(Fixtures[0], Profile, Error))
	{
		AddError(Error);
		return false;
	}
	FScenoPhotoSource Source = MakeSource(Profile);
	Source.PositionCm = FVector(0.0, 0.0, 800.0);
	ScenoPhotometry::PrepareSource(Source, Error);
	const TArray<FScenoPhotoSource> Sources{ Source };

	FScenoLuxGrid Grid;
	Grid.OriginCm = FVector(-1000.0, -625.0, 0.0);
	Grid.SpacingCm = 5.f;
	Grid.MaintenanceFactor = 0.8f;
	Grid.ResetSamples(400, 250, 5.f);
	TestEqual(TEXT("100 000 echantillons"), Grid.Num(), 100000);

	const double Start = FPlatformTime::Seconds();
	const bool bOk = FScenoLuxMapper::Map(Sources, Grid, FScenoPhotoOcclusionDelegate(), Error);
	const double ElapsedMs = (FPlatformTime::Seconds() - Start) * 1000.0;
	TestTrue(TEXT("cartographie 100 k"), bOk);
	if (!Error.IsEmpty())
	{
		AddError(Error);
	}
	TestTrue(FString::Printf(TEXT("100 k echantillons en %.2f ms (< 200 ms)"), ElapsedMs), ElapsedMs < 200.0);
	AddInfo(FString::Printf(TEXT("Cartographie 100 000 echantillons / 1 source : %.2f ms (%.0f ech/s)"),
		ElapsedMs, 100000.0 / FMath::Max(ElapsedMs, 0.001) * 1000.0));
	return bOk;
}

/** Fausses couleurs : rampe log et legende coherentes avec le CSV. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoPhotoFalseColorTest,
	"Sceno.Photo.Ui.FalseColor",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoPhotoFalseColorTest::RunTest(const FString& Parameters)
{
	const FLinearColor Low = FScenoLuxMapper::FalseColor(1.f, 10000.f);
	const FLinearColor Mid = FScenoLuxMapper::FalseColor(100.f, 10000.f);
	const FLinearColor High = FScenoLuxMapper::FalseColor(10000.f, 10000.f);
	TestTrue(TEXT("1 lx : bleu dominant"), Low.B > Low.R);
	TestTrue(TEXT("10 000 lx : rouge dominant"), High.R > High.B);
	TestTrue(FString::Printf(TEXT("100 lx intermediaire : (%.2f, %.2f, %.2f)"), Mid.R, Mid.G, Mid.B),
		Mid.G > 0.5f);

	TArray<FScenoLuxLegendEntry> Legend;
	FScenoLuxMapper::BuildLegend(10000.f, Legend);
	TestEqual(TEXT("legende : 6 bandes"), Legend.Num(), 6);
	for (int32 Index = 0; Index < Legend.Num(); ++Index)
	{
		TestTrue(FString::Printf(TEXT("bande %d : %.1f - %.1f lx"), Index,
			Legend[Index].MinLux, Legend[Index].MaxLux), Legend[Index].MaxLux > Legend[Index].MinLux);
		if (Index > 0)
		{
			TestTrue(TEXT("bandes croissantes"), Legend[Index].MinLux >= Legend[Index - 1].MaxLux - 0.01f);
		}
	}
	return true;
}

/** Profil IES/LDT : le blob source et les champs analyses survivent a un aller-retour SQLite. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoPhotoPersistenceTest,
	"Sceno.Photometry.Persistence.RoundTrip",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoPhotoPersistenceTest::RunTest(const FString& Parameters)
{
	const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests") /
		FString::Printf(TEXT("photo-%s"), *FGuid::NewGuid().ToString(EGuidFormats::Digits));
	IFileManager::Get().MakeDirectory(*Directory, true);

	FScenoDatabase Database;
	FString Error;
	TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("photo.db"), Error));

	FScenoPhotometricProfile Profile;
	Profile.VerticalAnglesDeg = { 0.f, 45.f, 90.f };
	Profile.HorizontalAnglesDeg = { 0.f };
	Profile.Candela = { 12000.f, 8000.f, 500.f };
	Profile.LuminousFluxLm = 15000.f;
	Profile.ColorTemperatureK = 5600.f;
	Profile.BeamAngleDeg = 24.f;
	Profile.FieldAngleDeg = 48.f;
	Profile.Name = TEXT("Profil de test");
	Profile.Manufacturer = TEXT("Sceno");

	TArray<uint8> Source;
	Source.SetNumUninitialized(32);
	for (int32 Index = 0; Index < Source.Num(); ++Index)
	{
		Source[Index] = static_cast<uint8>(Index + 1);
	}

	TestTrue(TEXT("profil enregistre"), ScenoPhotoPersistence::SaveProfile(Database, TEXT("projet.test"),
		TEXT("source.test"), TEXT("profil.ies"), Source, Profile, Error));

	FScenoPhotometricProfile Loaded;
	FString FileName;
	TArray<uint8> LoadedSource;
	TestTrue(TEXT("profil relu"), ScenoPhotoPersistence::LoadProfile(Database, TEXT("source.test"),
		Loaded, FileName, LoadedSource, Error));
	TestEqual(TEXT("nom de fichier"), FileName, FString(TEXT("profil.ies")));
	TestEqual(TEXT("trois intensites"), Loaded.Candela.Num(), 3);
	TestEqual(TEXT("pic conserve"), Loaded.Candela[0], 12000.f);
	TestEqual(TEXT("angle de faisceau"), Loaded.BeamAngleDeg, 24.f);
	TestTrue(TEXT("fichier source identique"), LoadedSource == Source);
	TestFalse(TEXT("source inconnue refusee"), ScenoPhotoPersistence::LoadProfile(Database, TEXT("inconnu"),
		Loaded, FileName, LoadedSource, Error));

	Database.Close();
	IFileManager::Get().DeleteDirectory(*Directory, false, true);
	return true;
}

#endif
