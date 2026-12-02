// Copyright Epic Games, Inc. All Rights Reserved.

#include "MVR/MvrParser.h"
#include "ScenoLogs.h"

#include "XmlFile.h"
#include "Model/ScenoFixtureTypes.h"
#include "Model/ScenoImportReport.h"

#include "Misc/FileHelper.h"
#include "HAL/PlatformFileManager.h"

#if WITH_EDITOR
#include "FileUtilities/ZipArchiveReader.h"
#endif

static int32 ExtractLineNumberMvr(const FString& Msg)
{
	int32 Idx = Msg.Find(TEXT("Line "), ESearchCase::IgnoreCase);
	if (Idx == INDEX_NONE) Idx = Msg.Find(TEXT("line "), ESearchCase::IgnoreCase);
	if (Idx == INDEX_NONE) return 0;
	Idx += 5;
	FString Digits;
	while (Idx < Msg.Len() && FChar::IsDigit(Msg[Idx])) { Digits += Msg[Idx]; ++Idx; }
	return Digits.IsEmpty() ? 0 : FCString::Atoi(*Digits);
}

static bool ReadXmlContentMvr(const FString& FilePath, FString& OutXml, FScenoImportReport& Report, const FString& EntryName)
{
	const FString Ext = FPaths::GetExtension(FilePath).ToLower();
	if (Ext == TEXT("mvr") || Ext == TEXT("gdtf"))
	{
#if WITH_EDITOR
		IPlatformFile& PF = FPlatformFileManager::Get().GetPlatformFile();
		IFileHandle* Handle = PF.OpenRead(*FilePath);
		if (!Handle) { Report.AddError(FilePath, 0, TEXT(""), TEXT("Impossible d'ouvrir l'archive")); return false; }
		FZipArchiveReader Reader(Handle);
		if (!Reader.IsValid()) { Report.AddError(FilePath, 0, TEXT(""), TEXT("Archive ZIP invalide")); return false; }
		TArray<FString> Names = Reader.GetFileNames();
		FString FoundEntry;
		for (const FString& N : Names)
		{
			if (N.Equals(EntryName, ESearchCase::IgnoreCase) || N.EndsWith(EntryName, ESearchCase::IgnoreCase)) { FoundEntry = N; break; }
		}
		if (FoundEntry.IsEmpty()) { Report.AddError(FilePath, 0, TEXT(""), FString::Printf(TEXT("Entree '%s' introuvable dans l'archive"), *EntryName)); return false; }
		TArray<uint8> Data;
		if (!Reader.TryReadFile(FoundEntry, Data)) { Report.AddError(FilePath, 0, TEXT(""), TEXT("Lecture de l'entree ZIP echouee")); return false; }
		FUTF8ToTCHAR Conv(reinterpret_cast<const char*>(Data.GetData()), Data.Num());
		OutXml = FString(Conv.Length(), Conv.Get());
		return true;
#else
		Report.AddError(FilePath, 0, TEXT(""), TEXT("Import ZIP disponible uniquement en editeur"));
		return false;
#endif
	}
	if (!FFileHelper::LoadFileToString(OutXml, *FilePath)) { Report.AddError(FilePath, 0, TEXT(""), TEXT("Impossible de lire le fichier")); return false; }
	return true;
}

/**
 * Matrice MVR : quatre lignes de trois nombres `{a,b,c}{d,e,f}{g,h,i}{tx,ty,tz}`.
 * Lignes 1 a 3 = axes locaux (millimetres), ligne 4 = translation en millimetres.
 *
 * Repere : le fichier porte le repere du modele, sans miroir. X, Y et Z gardent
 * leur signe et le lacet reste `atan2` de l'axe X local. Une scene MVR est
 * techniquement droitiere alors qu'Unreal est gauche, mais retourner un axe a la
 * frontiere fait apparaitre des scenes mirror aux deux bouts sans que personne ne
 * sache plus quel fichier de reference dit vrai. On garde donc une regle unique,
 * ecrite ici et dans `MvrWriter`, verifiee par `Sceno.Catalog.MvrFrame` sur des
 * coordonnees fixes.
 * Les rotations hors lacet ne sont pas extraites.
 */
static FTransform ParseMvrMatrix(const FString& Text)
{
	TArray<FString> Parts;
	Text.Replace(TEXT("{"), TEXT(" ")).Replace(TEXT("}"), TEXT(" ")).Replace(TEXT(","), TEXT(" "))
		.ParseIntoArrayWS(Parts);

	TArray<double> Numbers;
	Numbers.Reserve(Parts.Num());
	for (const FString& Part : Parts)
	{
		Numbers.Add(FCString::Atod(*Part));
	}

	if (Numbers.Num() < 12)
	{
		return FTransform::Identity;
	}

	// Ligne 1 = axe X local.
	const double AxisX = Numbers[0];
	const double AxisY = Numbers[1];
	const double YawDegrees = FMath::RadiansToDegrees(FMath::Atan2(AxisY, AxisX));

	FTransform Transform;
	Transform.SetLocation(FVector(Numbers[9], Numbers[10], Numbers[11]) / 1000.0);
	Transform.SetRotation(FRotator(0.0, YawDegrees, 0.0).Quaternion());
	Transform.SetScale3D(FVector::OneVector);
	return Transform;
}

static FTransform ParseMvrTransform(const FXmlNode* Node)
{
	if (const FXmlNode* Matrix = Node->FindChildNode(TEXT("Matrix")))
	{
		return ParseMvrMatrix(Matrix->GetContent());
	}

	FVector Loc = FVector::ZeroVector;
	FVector Rot = FVector::ZeroVector;
	FVector Scl = FVector::OneVector;

	if (const FXmlNode* Pos = Node->FindChildNode(TEXT("Position")))
	{
		if (const FXmlNode* L = Pos->FindChildNode(TEXT("Location")))
		{
			Loc.X = FCString::Atof(*L->GetAttribute(TEXT("x")));
			Loc.Y = FCString::Atof(*L->GetAttribute(TEXT("y")));
			Loc.Z = FCString::Atof(*L->GetAttribute(TEXT("z")));
		}
		if (const FXmlNode* R = Pos->FindChildNode(TEXT("Rotation")))
		{
			Rot.X = FCString::Atof(*R->GetAttribute(TEXT("x")));
			Rot.Y = FCString::Atof(*R->GetAttribute(TEXT("y")));
			Rot.Z = FCString::Atof(*R->GetAttribute(TEXT("z")));
		}
		if (const FXmlNode* S = Pos->FindChildNode(TEXT("Scale")))
		{
			Scl.X = FCString::Atof(*S->GetAttribute(TEXT("x")));
			Scl.Y = FCString::Atof(*S->GetAttribute(TEXT("y")));
			Scl.Z = FCString::Atof(*S->GetAttribute(TEXT("z")));
			if (Scl.IsNearlyZero()) { Scl = FVector::OneVector; }
		}
	}

	FTransform T;
	T.SetLocation(Loc / 1000.f);
	T.SetRotation(FRotator(Rot.X, Rot.Y, Rot.Z).Quaternion());
	T.SetScale3D(Scl);
	return T;
}

bool FMvrParser::ParseString(const FString& XmlString, FScenoMvrScene& OutScene, FString& OutError)
{
	FXmlFile Xml(XmlString, EConstructMethod::ConstructFromBuffer);
	if (!Xml.IsValid())
	{
		OutError = TEXT("XML MVR invalide");
		return false;
	}
	return Parse(Xml, OutScene, OutError);
}

bool FMvrParser::Parse(const FXmlFile& Xml, FScenoMvrScene& OutScene, FString& OutError)
{
	OutScene = FScenoMvrScene();

	const FXmlNode* Root = Xml.GetRootNode();
	if (Root == nullptr)
	{
		OutError = TEXT("racine MVR manquante");
		return false;
	}

	const FXmlNode* SceneNode = Root->FindChildNode(TEXT("Scene"));
	if (SceneNode == nullptr)
	{
		SceneNode = Root; // tolere une racine directe
	}

	const FXmlNode* LayersNode = SceneNode->FindChildNode(TEXT("Layers"));
	if (LayersNode == nullptr)
	{
		OutError = TEXT("noeud <Layers> manquant");
		return false;
	}

	for (const FXmlNode* LayerNode : LayersNode->GetChildrenNodes())
	{
		if (LayerNode->GetTag() != TEXT("Layer"))
		{
			continue;
		}

		FScenoMvrLayer Layer;
		Layer.Name = FName(*LayerNode->GetAttribute(TEXT("name")));

		const FXmlNode* ChildList = LayerNode->FindChildNode(TEXT("ChildList"));
		if (ChildList != nullptr)
		{
			for (const FXmlNode* Child : ChildList->GetChildrenNodes())
			{
				if (Child->GetTag() != TEXT("Fixture"))
				{
					continue;
				}

				FScenoFixtureInstance Inst;
				Inst.Id = FGuid::NewGuid();

				// Spec et mode : attributs dans les fichiers ecrits a la main, elements dans les
				// exports reels (grandMA3, Vectorworks, Capture).
				Inst.GdtfSpec = Child->GetAttribute(TEXT("gdtfSpec"));
				if (Inst.GdtfSpec.IsEmpty())
				{
					if (const FXmlNode* Spec = Child->FindChildNode(TEXT("GDTFSpec")))
					{
						Inst.GdtfSpec = Spec->GetContent().TrimStartAndEnd();
					}
				}

				FString Mode = Child->GetAttribute(TEXT("gdtfMode"));
				if (Mode.IsEmpty())
				{
					if (const FXmlNode* ModeNode = Child->FindChildNode(TEXT("GDTFMode")))
					{
						Mode = ModeNode->GetContent().TrimStartAndEnd();
					}
				}
				Inst.DmxMode = FName(*Mode);

				const FString AddressAttr = Child->GetAttribute(TEXT("address"));
				if (!AddressAttr.IsEmpty())
				{
					Inst.Universe = FCString::Atoi(*Child->GetAttribute(TEXT("universe")));
					if (Inst.Universe <= 0) { Inst.Universe = 1; }
					Inst.Address = FCString::Atoi(*AddressAttr);
					if (Inst.Address <= 0) { Inst.Address = 1; }
				}
				else
				{
					// Format standard : une adresse DMX absolue, tous univers confondus
					// (`<Address break="0">20993</Address>` = univers 42, adresse 1).
					int32 Absolute = 0;
					if (const FXmlNode* Addresses = Child->FindChildNode(TEXT("Addresses")))
					{
						if (const FXmlNode* Address = Addresses->FindChildNode(TEXT("Address")))
						{
							Absolute = FCString::Atoi(*Address->GetContent().TrimStartAndEnd());
						}
					}
					if (Absolute <= 0)
					{
						if (const FXmlNode* Address = Child->FindChildNode(TEXT("Address")))
						{
							Absolute = FCString::Atoi(*Address->GetAttribute(TEXT("address")));
						}
					}

					if (Absolute > 0)
					{
						Inst.Universe = (Absolute - 1) / 512 + 1;
						Inst.Address = (Absolute - 1) % 512 + 1;
					}
					else
					{
						Inst.Universe = 1;
						Inst.Address = 1;
					}
				}
				Inst.Layer = Layer.Name;
				Inst.Transform = ParseMvrTransform(Child);

				Layer.Fixtures.Add(Inst);
			}
		}

		OutScene.Layers.Add(Layer);
	}

	return true;
}

bool FMvrParser::ImportFromFile(const FString& FilePath, FScenoMvrScene& OutScene, FScenoImportReport& OutReport)
{
	FString XmlString;
	if (!ReadXmlContentMvr(FilePath, XmlString, OutReport, TEXT("GeneralSceneDescription.xml")))
	{
		return false;
	}

	FString Error;
	FXmlFile Xml(XmlString, EConstructMethod::ConstructFromBuffer);
	if (!Xml.IsValid())
	{
		const FString Msg = Xml.GetLastError().IsEmpty() ? TEXT("XML MVR invalide") : Xml.GetLastError();
		OutReport.AddError(FilePath, ExtractLineNumberMvr(Msg), TEXT("MVR"), Msg);
		return false;
	}

	const bool bOk = Parse(Xml, OutScene, Error);
	if (!bOk)
	{
		OutReport.AddError(FilePath, ExtractLineNumberMvr(Error), TEXT("MVR"), Error);
		UE_LOG(LogScenoImport, Warning, TEXT("[ScenoImport] MVR refuse : file=%s error=%s"),
			*FilePath, *Error);
		return false;
	}
	UE_LOG(LogScenoImport, Display, TEXT("[ScenoImport] MVR importe : file=%s"), *FilePath);
	return true;
}
