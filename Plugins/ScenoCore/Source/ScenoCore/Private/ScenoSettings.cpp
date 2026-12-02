// Copyright Epic Games, Inc. All Rights Reserved.

#include "ScenoSettings.h"

#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ScenoLogs.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Dom/JsonObject.h"

namespace
{
	/** Dossier de travail de l'application, independant du projet ouvert. */
	FString GetAppRootDirectory()
	{
		FString Root = FPlatformProcess::UserSettingsDir();
		if (Root.IsEmpty())
		{
			Root = FPaths::ProjectSavedDir();
		}
		return FPaths::ConvertRelativePathToFull(Root) / TEXT("ScenoSuite");
	}
}

FScenoSettings::FScenoSettings()
{
	ResetToDefaults();
}

FString FScenoSettings::GetDefaultFilePath()
{
	return GetAppRootDirectory() / TEXT("Settings.json");
}

void FScenoSettings::ResetToDefaults()
{
	const FString Root = GetAppRootDirectory();
	ProjectsDirectory = Root / TEXT("Projects");
	GdtfLibraryDirectory = Root / TEXT("GdtfLibrary");
	CapturesDirectory = Root / TEXT("Captures");
	ExportsDirectory = Root / TEXT("Exports");
	Language = EScenoLanguage::French;
	DisplayUnit = EScenoDisplayUnit::Meters;
	RenderQuality = EScenoRenderQuality::High;
	bAutoSave = true;
	AutoSaveMinutes = 5;
}

// ---------------------------------------------------------------------------
// Chemins
// ---------------------------------------------------------------------------

bool FScenoSettings::ValidateDirectory(const FString& InPath, FString& OutError)
{
	OutError.Reset();
	if (InPath.TrimStartAndEnd().IsEmpty())
	{
		OutError = TEXT("le chemin est vide");
		return false;
	}
	if (InPath.Contains(TEXT("\n")) || InPath.Contains(TEXT("\r")) || InPath.Contains(TEXT("\"")))
	{
		OutError = TEXT("le chemin contient un caractere interdit");
		return false;
	}
	if (FPaths::IsRelative(InPath))
	{
		OutError = TEXT("le chemin doit etre absolu");
		return false;
	}
	return true;
}

bool FScenoSettings::SetProjectsDirectory(const FString& InPath, FString& OutError)
{
	if (!ValidateDirectory(InPath, OutError))
	{
		OutError = FString::Printf(TEXT("dossier des projets refuse (%s)"), *OutError);
		return false;
	}
	ProjectsDirectory = FPaths::ConvertRelativePathToFull(InPath);
	return true;
}

bool FScenoSettings::SetGdtfLibraryDirectory(const FString& InPath, FString& OutError)
{
	if (!ValidateDirectory(InPath, OutError))
	{
		OutError = FString::Printf(TEXT("bibliotheque GDTF refusee (%s)"), *OutError);
		return false;
	}
	GdtfLibraryDirectory = FPaths::ConvertRelativePathToFull(InPath);
	return true;
}

bool FScenoSettings::SetCapturesDirectory(const FString& InPath, FString& OutError)
{
	if (!ValidateDirectory(InPath, OutError))
	{
		OutError = FString::Printf(TEXT("dossier des captures refuse (%s)"), *OutError);
		return false;
	}
	CapturesDirectory = FPaths::ConvertRelativePathToFull(InPath);
	return true;
}

bool FScenoSettings::SetExportsDirectory(const FString& InPath, FString& OutError)
{
	if (!ValidateDirectory(InPath, OutError))
	{
		OutError = FString::Printf(TEXT("dossier des exports refuse (%s)"), *OutError);
		return false;
	}
	ExportsDirectory = FPaths::ConvertRelativePathToFull(InPath);
	return true;
}

bool FScenoSettings::SetAutoSaveMinutes(int32 InMinutes, FString& OutError)
{
	OutError.Reset();
	if (InMinutes < 1 || InMinutes > 120)
	{
		OutError = FString::Printf(TEXT("intervalle d'autosave hors limites (1..120) : %d"), InMinutes);
		return false;
	}
	AutoSaveMinutes = InMinutes;
	return true;
}

double FScenoSettings::GetUnitScale(EScenoDisplayUnit InUnit)
{
	switch (InUnit)
	{
	case EScenoDisplayUnit::Centimeters:
		return 100.0;
	case EScenoDisplayUnit::Feet:
		return 3.280839895;
	case EScenoDisplayUnit::Meters:
	default:
		return 1.0;
	}
}

// ---------------------------------------------------------------------------
// Serialisation
// ---------------------------------------------------------------------------

TSharedRef<FJsonObject> FScenoSettings::ToJson() const
{
	TSharedRef<FJsonObject> Object = MakeShared<FJsonObject>();
	Object->SetStringField(TEXT("version"), TEXT("1"));
	Object->SetStringField(TEXT("projects"), ProjectsDirectory);
	Object->SetStringField(TEXT("gdtf"), GdtfLibraryDirectory);
	Object->SetStringField(TEXT("captures"), CapturesDirectory);
	Object->SetStringField(TEXT("exports"), ExportsDirectory);
	Object->SetStringField(TEXT("language"), LanguageToString(Language));
	Object->SetStringField(TEXT("units"), UnitToString(DisplayUnit));
	Object->SetStringField(TEXT("quality"), QualityToString(RenderQuality));
	Object->SetBoolField(TEXT("autosave"), bAutoSave);
	Object->SetNumberField(TEXT("autosaveMinutes"), AutoSaveMinutes);
	return Object;
}

void FScenoSettings::FromJson(const TSharedPtr<FJsonObject>& Object)
{
	if (!Object.IsValid())
	{
		return;
	}

	FString Text;
	FString Error;

	// Les chemins passes par un fichier edite a la main sont valides comme ceux de l'interface :
	// une valeur invalide est ignoree, pas appliquee.
	if (Object->TryGetStringField(TEXT("projects"), Text) && ValidateDirectory(Text, Error))
	{
		ProjectsDirectory = FPaths::ConvertRelativePathToFull(Text);
	}
	if (Object->TryGetStringField(TEXT("gdtf"), Text) && ValidateDirectory(Text, Error))
	{
		GdtfLibraryDirectory = FPaths::ConvertRelativePathToFull(Text);
	}
	if (Object->TryGetStringField(TEXT("captures"), Text) && ValidateDirectory(Text, Error))
	{
		CapturesDirectory = FPaths::ConvertRelativePathToFull(Text);
	}
	if (Object->TryGetStringField(TEXT("exports"), Text) && ValidateDirectory(Text, Error))
	{
		ExportsDirectory = FPaths::ConvertRelativePathToFull(Text);
	}

	if (Object->TryGetStringField(TEXT("language"), Text))
	{
		TryParseLanguage(Text, Language);
	}
	if (Object->TryGetStringField(TEXT("units"), Text))
	{
		TryParseUnit(Text, DisplayUnit);
	}
	if (Object->TryGetStringField(TEXT("quality"), Text))
	{
		TryParseQuality(Text, RenderQuality);
	}

	bool bFlag = false;
	if (Object->TryGetBoolField(TEXT("autosave"), bFlag))
	{
		bAutoSave = bFlag;
	}
	double Minutes = 0.0;
	if (Object->TryGetNumberField(TEXT("autosaveMinutes"), Minutes))
	{
		SetAutoSaveMinutes(static_cast<int32>(Minutes), Error);
	}
}

bool FScenoSettings::Load(const FString& FilePath)
{
	const FString Path = FilePath.IsEmpty() ? GetDefaultFilePath() : FilePath;
	FString Raw;
	if (!FFileHelper::LoadFileToString(Raw, *Path))
	{
		UE_LOG(LogScenoApp, Display, TEXT("[ScenoSettings] aucun fichier (%s) : defauts"), *Path);
		return false;
	}

	TSharedPtr<FJsonObject> Object;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Raw);
	if (!FJsonSerializer::Deserialize(Reader, Object) || !Object.IsValid())
	{
		UE_LOG(LogScenoApp, Warning,
			TEXT("[ScenoSettings] fichier illisible (%s) : defauts conserves"), *Path);
		return false;
	}

	ResetToDefaults();
	FromJson(Object);
	bLoaded = true;
	UE_LOG(LogScenoApp, Display, TEXT("[ScenoSettings] charge : %s"), *Describe());
	return true;
}

bool FScenoSettings::Save(const FString& FilePath) const
{
	const FString Path = FilePath.IsEmpty() ? GetDefaultFilePath() : FilePath;
	const FString Directory = FPaths::GetPath(Path);
	if (!Directory.IsEmpty() && !IFileManager::Get().DirectoryExists(*Directory))
	{
		if (!IFileManager::Get().MakeDirectory(*Directory, true))
		{
			UE_LOG(LogScenoApp, Warning, TEXT("[ScenoSettings] dossier impossible (%s)"), *Directory);
			return false;
		}
	}

	FString Raw;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Raw);
	if (!FJsonSerializer::Serialize(ToJson(), Writer))
	{
		UE_LOG(LogScenoApp, Warning, TEXT("[ScenoSettings] serialisation impossible"));
		return false;
	}

	// Ecriture en une passe : un fichier temporaire puis renommage, pour ne jamais laisser
	// un Settings.json tronque si l'ecriture est interrompue.
	const FString Temporary = Path + TEXT(".tmp");
	if (!FFileHelper::SaveStringToFile(Raw, *Temporary))
	{
		UE_LOG(LogScenoApp, Warning, TEXT("[ScenoSettings] ecriture impossible (%s)"), *Temporary);
		return false;
	}
	if (!IFileManager::Get().Move(*Path, *Temporary, true, true))
	{
		UE_LOG(LogScenoApp, Warning, TEXT("[ScenoSettings] renommage impossible (%s)"), *Path);
		IFileManager::Get().Delete(*Temporary, false, true, true);
		return false;
	}

	UE_LOG(LogScenoApp, Display, TEXT("[ScenoSettings] enregistre : %s"), *Path);
	return true;
}

// ---------------------------------------------------------------------------
// Conversion texte
// ---------------------------------------------------------------------------

FString FScenoSettings::LanguageToString(EScenoLanguage InLanguage)
{
	return InLanguage == EScenoLanguage::English ? TEXT("en") : TEXT("fr");
}

bool FScenoSettings::TryParseLanguage(const FString& Text, EScenoLanguage& OutLanguage)
{
	if (Text.Equals(TEXT("en"), ESearchCase::IgnoreCase))
	{
		OutLanguage = EScenoLanguage::English;
		return true;
	}
	if (Text.Equals(TEXT("fr"), ESearchCase::IgnoreCase))
	{
		OutLanguage = EScenoLanguage::French;
		return true;
	}
	return false;
}

FString FScenoSettings::UnitToString(EScenoDisplayUnit InUnit)
{
	switch (InUnit)
	{
	case EScenoDisplayUnit::Centimeters:
		return TEXT("cm");
	case EScenoDisplayUnit::Feet:
		return TEXT("ft");
	case EScenoDisplayUnit::Meters:
	default:
		return TEXT("m");
	}
}

bool FScenoSettings::TryParseUnit(const FString& Text, EScenoDisplayUnit& OutUnit)
{
	if (Text.Equals(TEXT("cm"), ESearchCase::IgnoreCase))
	{
		OutUnit = EScenoDisplayUnit::Centimeters;
		return true;
	}
	if (Text.Equals(TEXT("ft"), ESearchCase::IgnoreCase))
	{
		OutUnit = EScenoDisplayUnit::Feet;
		return true;
	}
	if (Text.Equals(TEXT("m"), ESearchCase::IgnoreCase))
	{
		OutUnit = EScenoDisplayUnit::Meters;
		return true;
	}
	return false;
}

FString FScenoSettings::QualityToString(EScenoRenderQuality InQuality)
{
	switch (InQuality)
	{
	case EScenoRenderQuality::Low:
		return TEXT("low");
	case EScenoRenderQuality::Medium:
		return TEXT("medium");
	case EScenoRenderQuality::Ultra:
		return TEXT("ultra");
	case EScenoRenderQuality::High:
	default:
		return TEXT("high");
	}
}

bool FScenoSettings::TryParseQuality(const FString& Text, EScenoRenderQuality& OutQuality)
{
	if (Text.Equals(TEXT("low"), ESearchCase::IgnoreCase))
	{
		OutQuality = EScenoRenderQuality::Low;
		return true;
	}
	if (Text.Equals(TEXT("medium"), ESearchCase::IgnoreCase))
	{
		OutQuality = EScenoRenderQuality::Medium;
		return true;
	}
	if (Text.Equals(TEXT("high"), ESearchCase::IgnoreCase))
	{
		OutQuality = EScenoRenderQuality::High;
		return true;
	}
	if (Text.Equals(TEXT("ultra"), ESearchCase::IgnoreCase))
	{
		OutQuality = EScenoRenderQuality::Ultra;
		return true;
	}
	return false;
}

FString FScenoSettings::Describe() const
{
	return FString::Printf(
		TEXT("projets=%s gdtf=%s captures=%s exports=%s langue=%s unites=%s qualite=%s autosave=%s(%d min)"),
		*ProjectsDirectory, *GdtfLibraryDirectory, *CapturesDirectory, *ExportsDirectory,
		*LanguageToString(Language), *UnitToString(DisplayUnit), *QualityToString(RenderQuality),
		bAutoSave ? TEXT("on") : TEXT("off"), AutoSaveMinutes);
}
