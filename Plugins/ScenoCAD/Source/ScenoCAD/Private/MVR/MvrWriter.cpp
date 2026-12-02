// Copyright Epic Games, Inc. All Rights Reserved.

#include "MVR/MvrWriter.h"
#include "MVR/MvrParser.h"

#include "Model/ScenoFixtureTypes.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"

#if WITH_EDITOR
#include "FileUtilities/ZipArchiveWriter.h"
#endif

namespace
{
	FString EscapeXml(const FString& Value)
	{
		FString Out = Value;
		Out.ReplaceInline(TEXT("&"), TEXT("&amp;"));
		Out.ReplaceInline(TEXT("<"), TEXT("&lt;"));
		Out.ReplaceInline(TEXT(">"), TEXT("&gt;"));
		Out.ReplaceInline(TEXT("\""), TEXT("&quot;"));
		return Out;
	}

	/** Nom de fichier GDTF : `Fabricant Modele.gdtf`, sans caractere interdit par un ZIP. */
	FString SpecFileName(const FString& Spec)
	{
		FString Base = Spec.IsEmpty() ? FString(TEXT("Unknown")) : Spec;
		for (TCHAR& Char : Base)
		{
			const bool bForbidden = Char == '/' || Char == TCHAR(92) || Char == ':' || Char == '*'
				|| Char == '?' || Char == TCHAR(34) || Char == '<' || Char == '>' || Char == '|';
			if (bForbidden)
			{
				Char = '_';
			}
		}
		return Base.EndsWith(TEXT(".gdtf"), ESearchCase::IgnoreCase) ? Base : Base + TEXT(".gdtf");
	}
}

FString FMvrWriter::WriteToString(const FScenoMvrScene& Scene)
{
	FString Xml;
	Xml += TEXT("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
	Xml += TEXT("<GeneralSceneDescription verMajor=\"1\" verMinor=\"5\">\n");
	Xml += TEXT("  <UserData/>\n");
	Xml += TEXT("  <Scene>\n");
	Xml += TEXT("    <Layers>\n");

	int32 NextFixtureId = 1001;
	for (const FScenoMvrLayer& Layer : Scene.Layers)
	{
		const FString LayerUuid = FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphens).ToUpper();
		Xml += FString::Printf(TEXT("      <Layer name=\"%s\" uuid=\"%s\">\n"),
			*EscapeXml(Layer.Name.ToString()), *LayerUuid);
		Xml += TEXT("        <ChildList>\n");

		for (const FScenoFixtureInstance& Fixture : Layer.Fixtures)
		{
			// Metres memoire -> millimetres MVR ; Y inverse par le miroir du repere (cf. parseur).
			const FVector LocationMm = FVector(Fixture.Transform.GetLocation().X,
				-Fixture.Transform.GetLocation().Y,
				Fixture.Transform.GetLocation().Z) * 1000.0;
			const double YawDegrees = -Fixture.Transform.Rotator().Yaw;
			const double Yaw = FMath::DegreesToRadians(YawDegrees);
			const double Cos = FMath::Cos(Yaw);
			const double Sin = FMath::Sin(Yaw);

			const FString Uuid = Fixture.Uuid.IsEmpty()
				? FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphens).ToUpper()
				: Fixture.Uuid;
			const FString Name = Fixture.Name.IsEmpty()
				? FString::Printf(TEXT("Fixture %d"), NextFixtureId)
				: Fixture.Name;
			const int32 FixtureId = Fixture.FixtureId > 0 ? Fixture.FixtureId : NextFixtureId;

			// Adresse DMX absolue : c'est ce que lit un fichier MVR standard.
			const int32 AbsoluteAddress = (Fixture.Universe - 1) * 512 + Fixture.Address;

			Xml += FString::Printf(TEXT("          <Fixture name=\"%s\" uuid=\"%s\">\n"),
				*EscapeXml(Name), *Uuid);
			Xml += FString::Printf(
				TEXT("            <Matrix>{%f,%f,%f}{%f,%f,%f}{0.000000,0.000000,1.000000}{%f,%f,%f}</Matrix>\n"),
				Cos, Sin, 0.0,
				-Sin, Cos, 0.0,
				LocationMm.X, LocationMm.Y, LocationMm.Z);
			Xml += FString::Printf(TEXT("            <GDTFSpec>%s</GDTFSpec>\n"),
				*EscapeXml(SpecFileName(Fixture.GdtfSpec)));
			Xml += FString::Printf(TEXT("            <GDTFMode>%s</GDTFMode>\n"),
				*EscapeXml(Fixture.DmxMode.ToString()));
			Xml += TEXT("            <Addresses>\n");
			Xml += FString::Printf(TEXT("              <Address break=\"0\">%d</Address>\n"), AbsoluteAddress);
			
			Xml += TEXT("            </Addresses>\n");
			Xml += FString::Printf(TEXT("            <FixtureID>%d</FixtureID>\n"), FixtureId);
			Xml += TEXT("            <UnitNumber>0</UnitNumber>\n");
			Xml += TEXT("          </Fixture>\n");

			++NextFixtureId;
		}

		Xml += TEXT("        </ChildList>\n");
		Xml += TEXT("      </Layer>\n");
	}

	Xml += TEXT("    </Layers>\n");
	Xml += TEXT("  </Scene>\n");
	Xml += TEXT("</GeneralSceneDescription>\n");
	return Xml;
}

bool FMvrWriter::WriteToFile(const FScenoMvrScene& Scene, const FString& FilePath, FString& OutError)
{
	const FString Xml = WriteToString(Scene);

#if WITH_EDITOR
	IFileManager& FileManager = IFileManager::Get();
	FileManager.MakeDirectory(*FPaths::GetPath(FilePath), true);

	IFileHandle* Handle = FPlatformFileManager::Get().GetPlatformFile().OpenWrite(*FilePath);
	if (Handle == nullptr)
	{
		OutError = FString::Printf(TEXT("ecriture impossible : %s"), *FilePath);
		return false;
	}

	{
		FZipArchiveWriter Writer(Handle);
		TArray<uint8> Data;
		FTCHARToUTF8 Converted(*Xml);
		Data.Append(reinterpret_cast<const uint8*>(Converted.Get()), Converted.Length());
		// Le destructeur du writer ferme et supprime le handle : ne pas le supprimer nous-memes.
		Writer.AddFile(TEXT("GeneralSceneDescription.xml"), Data, FDateTime::Now());
	}
	return true;
#else
	OutError = TEXT("ecriture MVR (ZIP) disponible uniquement en editeur");
	return false;
#endif
}
