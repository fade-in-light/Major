// Copyright Epic Games, Inc. All Rights Reserved.

#include "MVR/MvrWriter.h"
#include "MVR/MvrParser.h"

#include "Model/ScenoFixtureTypes.h"

FString FMvrWriter::WriteToString(const FScenoMvrScene& Scene)
{
	FString Xml;
	Xml += TEXT("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
	Xml += TEXT("<GeneralSceneDescription>\n");
	Xml += TEXT("  <Scene>\n");
	Xml += TEXT("    <Layers>\n");

	for (const FScenoMvrLayer& Layer : Scene.Layers)
	{
		Xml += FString::Printf(TEXT("      <Layer name=\"%s\">\n"), *Layer.Name.ToString());
		Xml += TEXT("        <ChildList>\n");
		for (const FScenoFixtureInstance& F : Layer.Fixtures)
		{
			const FVector L = F.Transform.GetLocation() * 1000.f;
			Xml += FString::Printf(
				TEXT("          <Fixture gdtfMode=\"%s\" universe=\"%d\" address=\"%d\">\n"),
				*F.DmxMode.ToString(), F.Universe, F.Address);
			Xml += TEXT("            <Position>\n");
			Xml += FString::Printf(TEXT("              <Location x=\"%.3f\" y=\"%.3f\" z=\"%.3f\"/>\n"), L.X, L.Y, L.Z);
			Xml += TEXT("            </Position>\n");
			Xml += TEXT("          </Fixture>\n");
		}
		Xml += TEXT("        </ChildList>\n");
		Xml += TEXT("      </Layer>\n");
	}

	Xml += TEXT("    </Layers>\n");
	Xml += TEXT("  </Scene>\n");
	Xml += TEXT("</GeneralSceneDescription>\n");
	return Xml;
}
