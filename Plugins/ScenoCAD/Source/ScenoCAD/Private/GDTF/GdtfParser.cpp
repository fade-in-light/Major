// Copyright Epic Games, Inc. All Rights Reserved.

#include "GDTF/GdtfParser.h"
#include "ScenoLogs.h"

#include "XmlFile.h"
#include "Model/ScenoFixtureTypes.h"
#include "Model/ScenoImportReport.h"

#include "Misc/FileHelper.h"
#include "HAL/PlatformFileManager.h"

#if WITH_EDITOR
#include "FileUtilities/ZipArchiveReader.h"
#endif

static int32 ExtractLineNumber(const FString& Msg)
{
	// Recherche d'un motif "Line N" / "line N".
	int32 Idx = Msg.Find(TEXT("Line "), ESearchCase::IgnoreCase);
	if (Idx == INDEX_NONE)
	{
		Idx = Msg.Find(TEXT("line "), ESearchCase::IgnoreCase);
	}
	if (Idx == INDEX_NONE) return 0;
	Idx += 5; // skip "Line "/"line "
	FString Digits;
	while (Idx < Msg.Len() && FChar::IsDigit(Msg[Idx]))
	{
		Digits += Msg[Idx];
		++Idx;
	}
	return Digits.IsEmpty() ? 0 : FCString::Atoi(*Digits);
}

static bool ReadXmlContent(const FString& FilePath, FString& OutXml, FScenoImportReport& Report, const FString& EntryName)
{
	const FString Ext = FPaths::GetExtension(FilePath).ToLower();
	if (Ext == TEXT("gdtf") || Ext == TEXT("mvr"))
	{
#if WITH_EDITOR
		IPlatformFile& PF = FPlatformFileManager::Get().GetPlatformFile();
		IFileHandle* Handle = PF.OpenRead(*FilePath);
		if (!Handle)
		{
			Report.AddError(FilePath, 0, TEXT(""), TEXT("Impossible d'ouvrir l'archive"));
			return false;
		}
		FZipArchiveReader Reader(Handle); // prend possession du handle
		if (!Reader.IsValid())
		{
			Report.AddError(FilePath, 0, TEXT(""), TEXT("Archive ZIP invalide"));
			return false;
		}
		TArray<FString> Names = Reader.GetFileNames();
		FString FoundEntry;
		for (const FString& N : Names)
		{
			if (N.Equals(EntryName, ESearchCase::IgnoreCase) || N.EndsWith(EntryName, ESearchCase::IgnoreCase))
			{
				FoundEntry = N;
				break;
			}
		}
		if (FoundEntry.IsEmpty())
		{
			Report.AddError(FilePath, 0, TEXT(""), FString::Printf(TEXT("Entree '%s' introuvable dans l'archive"), *EntryName));
			return false;
		}
		TArray<uint8> Data;
		if (!Reader.TryReadFile(FoundEntry, Data))
		{
			Report.AddError(FilePath, 0, TEXT(""), TEXT("Lecture de l'entree ZIP echouee"));
			return false;
		}
		FUTF8ToTCHAR Conv(reinterpret_cast<const char*>(Data.GetData()), Data.Num());
		OutXml = FString(Conv.Length(), Conv.Get());
		return true;
#else
		Report.AddError(FilePath, 0, TEXT(""), TEXT("Import ZIP disponible uniquement en editeur"));
		return false;
#endif
	}

	if (!FFileHelper::LoadFileToString(OutXml, *FilePath))
	{
		Report.AddError(FilePath, 0, TEXT(""), TEXT("Impossible de lire le fichier"));
		return false;
	}
	return true;
}

bool FGdtfParser::ParseString(const FString& XmlString, FScenoFixtureType& OutType, FString& OutError)
{
	FXmlFile Xml(XmlString, EConstructMethod::ConstructFromBuffer);
	if (!Xml.IsValid())
	{
		OutError = TEXT("XML GDTF invalide");
		return false;
	}
	return Parse(Xml, OutType, OutError);
}

bool FGdtfParser::Parse(const FXmlFile& Xml, FScenoFixtureType& OutType, FString& OutError)
{
	OutType = FScenoFixtureType();
	OutType.Id = FGuid::NewGuid();

	const FXmlNode* Root = Xml.GetRootNode();
	if (Root == nullptr || Root->GetTag() != TEXT("GDTF"))
	{
		OutError = TEXT("racine <GDTF> attendue");
		return false;
	}

	// FixtureType
	if (const FXmlNode* FtNode = Root->FindChildNode(TEXT("FixtureType")))
	{
		OutType.Name = FtNode->GetAttribute(TEXT("Name"));
		OutType.Manufacturer = FtNode->GetAttribute(TEXT("Manufacturer"));

		// DMXModes
		if (const FXmlNode* ModesNode = FtNode->FindChildNode(TEXT("DMXModes")))
		{
			for (const FXmlNode* ModeNode : ModesNode->GetChildrenNodes())
			{
				if (ModeNode->GetTag() != TEXT("DMXMode"))
				{
					continue;
				}
				FScenoDmxMode Mode;
				Mode.Name = FName(*ModeNode->GetAttribute(TEXT("Name")));
				Mode.Footprint = FCString::Atoi(*ModeNode->GetAttribute(TEXT("Geometry")));

				if (const FXmlNode* ChansNode = ModeNode->FindChildNode(TEXT("DMXChannels")))
				{
					for (const FXmlNode* ChanNode : ChansNode->GetChildrenNodes())
					{
						if (ChanNode->GetTag() != TEXT("DMXChannel"))
						{
							continue;
						}
						FScenoDmxChannel Chan;
						Chan.Offset = FCString::Atoi(*ChanNode->GetAttribute(TEXT("Offset"))) - 1;
						if (Chan.Offset < 0) { Chan.Offset = 0; }
						Chan.Attribute = FName(*ChanNode->GetAttribute(TEXT("Attribute")));
						Chan.DefaultValue = FCString::Atoi(*ChanNode->GetAttribute(TEXT("Default")));
						Mode.Channels.Add(Chan);
					}
				}
				Mode.Footprint = Mode.Channels.Num() > Mode.Footprint ? Mode.Channels.Num() : Mode.Footprint;
				OutType.Modes.Add(Mode);
			}
		}

		// PhysicalDescriptions -> Pan/Tilt
		if (const FXmlNode* PhysNode = FtNode->FindChildNode(TEXT("PhysicalDescriptions")))
		{
			if (const FXmlNode* AxesNode = PhysNode->FindChildNode(TEXT("Axes")))
			{
				for (const FXmlNode* AxisNode : AxesNode->GetChildrenNodes())
				{
					const FString AxisName = AxisNode->GetAttribute(TEXT("Name")).ToLower();
					const float Range = FCString::Atof(*AxisNode->GetAttribute(TEXT("Maximum"))) -
					                   FCString::Atof(*AxisNode->GetAttribute(TEXT("Minimum")));
					if (AxisName.Contains(TEXT("pan")))
					{
						OutType.PanTilt.Pan = FMath::Abs(Range);
					}
					else if (AxisName.Contains(TEXT("tilt")))
					{
						OutType.PanTilt.Tilt = FMath::Abs(Range);
					}
				}
			}
		}

		// Wheels
		if (const FXmlNode* WheelsNode = FtNode->FindChildNode(TEXT("Wheels")))
		{
			for (const FXmlNode* WheelNode : WheelsNode->GetChildrenNodes())
			{
				if (WheelNode->GetTag() != TEXT("Wheel"))
				{
					continue;
				}
				FScenoWheel Wheel;
				Wheel.Name = FName(*WheelNode->GetAttribute(TEXT("Name")));
				OutType.Wheels.Add(Wheel);
			}
		}
	}

	if (OutType.Name.IsEmpty())
	{
		OutError = TEXT("FixtureType sans nom");
		return false;
	}

	return true;
}

bool FGdtfParser::ImportFromFile(const FString& FilePath, FScenoFixtureType& OutType, FScenoImportReport& OutReport)
{
	FString XmlString;
	if (!ReadXmlContent(FilePath, XmlString, OutReport, TEXT("description.xml")))
	{
		return false;
	}

	FString Error;
	FXmlFile Xml(XmlString, EConstructMethod::ConstructFromBuffer);
	if (!Xml.IsValid())
	{
		const FString Msg = Xml.GetLastError().IsEmpty() ? TEXT("XML GDTF invalide") : Xml.GetLastError();
		OutReport.AddError(FilePath, ExtractLineNumber(Msg), TEXT("GDTF"), Msg);
		return false;
	}

	const bool bOk = Parse(Xml, OutType, Error);
	if (!bOk)
	{
		OutReport.AddError(FilePath, ExtractLineNumber(Error), TEXT("GDTF"), Error);
		UE_LOG(LogScenoImport, Warning, TEXT("[ScenoImport] GDTF refuse : file=%s error=%s"),
			*FilePath, *Error);
		return false;
	}
	UE_LOG(LogScenoImport, Display, TEXT("[ScenoImport] GDTF importe : file=%s"), *FilePath);
	return true;
}
