// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "GDTF/GdtfParser.h"
#include "MVR/MvrParser.h"
#include "MVR/MvrWriter.h"
#include "Model/ScenoFixtureTypes.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoGdtfParserTest,
	"Sceno.CAD.GDTF.Parse",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoGdtfParserTest::RunTest(const FString& Parameters)
{
	const FString Xml = TEXT(
		"<GDTF DataVersion=\"1.1\">\n"
		"  <FixtureType Name=\"TestHead\" Manufacturer=\"Sceno\">\n"
		"    <DMXModes>\n"
		"      <DMXMode Name=\"Standard\" Geometry=\"1\">\n"
		"        <DMXChannels>\n"
		"          <DMXChannel Offset=\"1\" Attribute=\"Dimmer\" Default=\"0\"/>\n"
		"          <DMXChannel Offset=\"2\" Attribute=\"Pan\" Default=\"0\"/>\n"
		"          <DMXChannel Offset=\"3\" Attribute=\"Tilt\" Default=\"0\"/>\n"
		"        </DMXChannels>\n"
		"      </DMXMode>\n"
		"    </DMXModes>\n"
		"    <PhysicalDescriptions>\n"
		"      <Axes>\n"
		"        <Axis Name=\"Pan\" Minimum=\"-270\" Maximum=\"270\"/>\n"
		"        <Axis Name=\"Tilt\" Minimum=\"-135\" Maximum=\"135\"/>\n"
		"      </Axes>\n"
		"    </PhysicalDescriptions>\n"
		"    <Wheels>\n"
		"      <Wheel Name=\"Gobo1\"/>\n"
		"    </Wheels>\n"
		"  </FixtureType>\n"
		"</GDTF>\n");

	FScenoFixtureType Type;
	FString Error;
	TestTrue(TEXT("Parse GDTF OK"), FGdtfParser::ParseString(Xml, Type, Error));
	TestEqual(TEXT("Nom"), Type.Name, FString(TEXT("TestHead")));
	TestEqual(TEXT("Fabricant"), Type.Manufacturer, FString(TEXT("Sceno")));
	TestEqual(TEXT("1 mode"), Type.Modes.Num(), 1);
	if (Type.Modes.Num() > 0)
	{
		TestEqual(TEXT("3 canaux"), Type.Modes[0].Channels.Num(), 3);
		TestEqual(TEXT("Footprint"), Type.Modes[0].Footprint, 3);
	}
	TestTrue(TEXT("Pan ~540"), FMath::IsNearlyEqual(Type.PanTilt.Pan, 540.f));
	TestTrue(TEXT("Tilt ~270"), FMath::IsNearlyEqual(Type.PanTilt.Tilt, 270.f));
	TestEqual(TEXT("1 roue"), Type.Wheels.Num(), 1);

	// XML invalide.
	FScenoFixtureType Bad;
	FString BadError;
	TestFalse(TEXT("XML invalide refuse"), FGdtfParser::ParseString(TEXT("<GDTF>"), Bad, BadError));

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoMvrRoundTripTest,
	"Sceno.CAD.MVR.RoundTrip",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoMvrRoundTripTest::RunTest(const FString& Parameters)
{
	const FString Xml = TEXT(
		"<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
		"<GeneralSceneDescription>\n"
		"  <Scene>\n"
		"    <Layers>\n"
		"      <Layer name=\"Truss\">\n"
		"        <ChildList>\n"
		"          <Fixture gdtfMode=\"Standard\" universe=\"2\" address=\"10\"/>\n"
		"        </ChildList>\n"
		"      </Layer>\n"
		"    </Layers>\n"
		"  </Scene>\n"
		"</GeneralSceneDescription>\n");

	FScenoMvrScene Scene;
	FString Error;
	TestTrue(TEXT("Parse MVR OK"), FMvrParser::ParseString(Xml, Scene, Error));
	TestEqual(TEXT("1 calque"), Scene.Layers.Num(), 1);
	if (Scene.Layers.Num() > 0)
	{
		TestEqual(TEXT("1 fixture"), Scene.Layers[0].Fixtures.Num(), 1);
		if (Scene.Layers[0].Fixtures.Num() > 0)
		{
			TestEqual(TEXT("Univers"), Scene.Layers[0].Fixtures[0].Universe, 2);
			TestEqual(TEXT("Adresse"), Scene.Layers[0].Fixtures[0].Address, 10);
		}
	}

	// Round-trip : re-exporter puis re-parser.
	const FString Exported = FMvrWriter::WriteToString(Scene);
	FScenoMvrScene Scene2;
	FString Error2;
	TestTrue(TEXT("Re-parse OK"), FMvrParser::ParseString(Exported, Scene2, Error2));
	TestEqual(TEXT("Round-trip calques"), Scene2.Layers.Num(), Scene.Layers.Num());

	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoGdtfImportFileTest,
	"Sceno.CAD.GDTF.ImportFile",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoGdtfImportFileTest::RunTest(const FString& Parameters)
{
	const FString Path = FPaths::ProjectDir() + TEXT("Tests/Fixtures/sample.gdtf.xml");
	FScenoFixtureType Type;
	FScenoImportReport Report;
	const bool bOk = FGdtfParser::ImportFromFile(Path, Type, Report);
	TestTrue(TEXT("Import GDTF OK"), bOk);
	TestFalse(TEXT("Aucune erreur"), Report.HasErrors());
	TestEqual(TEXT("Nom"), Type.Name, FString(TEXT("MovingHead32")));
	TestEqual(TEXT("Fabricant"), Type.Manufacturer, FString(TEXT("Sceno")));
	TestTrue(TEXT("2 modes"), Type.Modes.Num() >= 2);
	// Mode etendu : 32 canaux.
	bool bFound32 = false;
	for (const FScenoDmxMode& M : Type.Modes)
	{
		if (M.Channels.Num() == 32) { bFound32 = true; }
	}
	TestTrue(TEXT("Mode 32 canaux present"), bFound32);
	TestEqual(TEXT("2 roues"), Type.Wheels.Num(), 2);
	TestTrue(TEXT("Pan 540"), FMath::IsNearlyEqual(Type.PanTilt.Pan, 540.f));
	TestTrue(TEXT("Tilt 270"), FMath::IsNearlyEqual(Type.PanTilt.Tilt, 270.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoMvrImportFileTest,
	"Sceno.CAD.MVR.ImportFile",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoMvrImportFileTest::RunTest(const FString& Parameters)
{
	const FString Path = FPaths::ProjectDir() + TEXT("Tests/Fixtures/sample.mvr.xml");
	FScenoMvrScene Scene;
	FScenoImportReport Report;
	const bool bOk = FMvrParser::ImportFromFile(Path, Scene, Report);
	TestTrue(TEXT("Import MVR OK"), bOk);
	TestFalse(TEXT("Aucune erreur"), Report.HasErrors());
	TestEqual(TEXT("1 calque"), Scene.Layers.Num(), 1);
	if (Scene.Layers.Num() > 0)
	{
		TestEqual(TEXT("50 fixtures"), Scene.Layers[0].Fixtures.Num(), 50);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoImportCorruptTest,
	"Sceno.CAD.Import.Corrupt",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoImportCorruptTest::RunTest(const FString& Parameters)
{
	const FString Path = FPaths::ProjectDir() + TEXT("Tests/Fixtures/corrupt.xml");
	FScenoFixtureType Type;
	FScenoImportReport Report;
	const bool bOk = FGdtfParser::ImportFromFile(Path, Type, Report);
	TestFalse(TEXT("Import corrompu refuse"), bOk);
	TestTrue(TEXT("Rapport contient des erreurs"), Report.HasErrors());
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
