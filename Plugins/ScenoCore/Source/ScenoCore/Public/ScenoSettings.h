// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FJsonObject;

/** Langue de l'interface. */
enum class EScenoLanguage : uint8
{
	French,
	English,
};

/** Unite affichee dans l'interface (la base stocke toujours en metres). */
enum class EScenoDisplayUnit : uint8
{
	Meters,
	Centimeters,
	Feet,
};

/** Qualite de rendu du viewport. */
enum class EScenoRenderQuality : uint8
{
	Low,
	Medium,
	High,
	Ultra,
};

/**
 * Preferences de l'application (E08), persistees en JSON.
 *
 * Emplacement : `%LOCALAPPDATA%/ScenoSuite/Settings.json` (via `FPlatformProcess::UserSettingsDir()`),
 * donc hors du projet et survit a une mise a jour de l'application.
 *
 * Regles :
 *  - toute valeur est validee avant d'etre acceptee : un chemin relatif, vide, non absolu ou
 *    contenant des caracteres interdits est refuse avec un message, la valeur precedente reste ;
 *  - `Load` ne jette jamais : fichier absent ou corrompu -> defauts + avertissement logge ;
 *  - `Save` cree le dossier parent et ecrit en une passe (fichier temporaire puis renommage),
 *    pour ne pas laisser un JSON tronque si l'ecriture est interrompue.
 *
 * Le modele ne depend ni de Slate ni de l'editeur : testable sans fenetre.
 */
class SCENOCORE_API FScenoSettings
{
public:
	FScenoSettings();

	/** Chemin du fichier de reglages de l'utilisateur courant. */
	static FString GetDefaultFilePath();

	/** Charge le fichier ; retourne false (et garde les defauts) si absent ou illisible. */
	bool Load(const FString& FilePath = FString());
	bool Save(const FString& FilePath = FString()) const;
	bool IsLoaded() const { return bLoaded; }

	void ResetToDefaults();

	// --- Chemins -----------------------------------------------------------
	const FString& GetProjectsDirectory() const { return ProjectsDirectory; }
	const FString& GetGdtfLibraryDirectory() const { return GdtfLibraryDirectory; }
	const FString& GetCapturesDirectory() const { return CapturesDirectory; }
	const FString& GetExportsDirectory() const { return ExportsDirectory; }

	/** Refuse un chemin invalide : valeur inchangee, `OutError` explique pourquoi. */
	bool SetProjectsDirectory(const FString& InPath, FString& OutError);
	bool SetGdtfLibraryDirectory(const FString& InPath, FString& OutError);
	bool SetCapturesDirectory(const FString& InPath, FString& OutError);
	bool SetExportsDirectory(const FString& InPath, FString& OutError);

	// --- Presentation ------------------------------------------------------
	EScenoLanguage GetLanguage() const { return Language; }
	void SetLanguage(EScenoLanguage InLanguage) { Language = InLanguage; }

	EScenoDisplayUnit GetDisplayUnit() const { return DisplayUnit; }
	void SetDisplayUnit(EScenoDisplayUnit InUnit) { DisplayUnit = InUnit; }

	EScenoRenderQuality GetRenderQuality() const { return RenderQuality; }
	void SetRenderQuality(EScenoRenderQuality InQuality) { RenderQuality = InQuality; }

	// --- Sauvegarde automatique -------------------------------------------
	bool IsAutoSaveEnabled() const { return bAutoSave; }
	void SetAutoSaveEnabled(bool bEnabled) { bAutoSave = bEnabled; }

	int32 GetAutoSaveMinutes() const { return AutoSaveMinutes; }
	/** Refuse hors de 1..120 minutes. */
	bool SetAutoSaveMinutes(int32 InMinutes, FString& OutError);

	// --- Utilitaires -------------------------------------------------------
	/** Facteur de conversion depuis les metres pour l'unite courante. */
	static double GetUnitScale(EScenoDisplayUnit InUnit);

	TSharedRef<FJsonObject> ToJson() const;
	/** Applique un objet JSON ; les champs absents gardent leur valeur courante. */
	void FromJson(const TSharedPtr<FJsonObject>& Object);

	/** "projets=… langue=fr unites=m qualite=high autosave=5min". */
	FString Describe() const;

	/** Valide un dossier : absolu, sans caractere interdit. */
	static bool ValidateDirectory(const FString& InPath, FString& OutError);

	static FString LanguageToString(EScenoLanguage InLanguage);
	static bool TryParseLanguage(const FString& Text, EScenoLanguage& OutLanguage);
	static FString UnitToString(EScenoDisplayUnit InUnit);
	static bool TryParseUnit(const FString& Text, EScenoDisplayUnit& OutUnit);
	static FString QualityToString(EScenoRenderQuality InQuality);
	static bool TryParseQuality(const FString& Text, EScenoRenderQuality& OutQuality);

private:
	FString ProjectsDirectory;
	FString GdtfLibraryDirectory;
	FString CapturesDirectory;
	FString ExportsDirectory;
	EScenoLanguage Language = EScenoLanguage::French;
	EScenoDisplayUnit DisplayUnit = EScenoDisplayUnit::Meters;
	EScenoRenderQuality RenderQuality = EScenoRenderQuality::High;
	bool bAutoSave = true;
	int32 AutoSaveMinutes = 5;
	bool bLoaded = false;
};
