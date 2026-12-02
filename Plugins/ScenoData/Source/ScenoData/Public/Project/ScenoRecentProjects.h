// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Liste des projets recents (E05).
 *
 * Persistee dans un fichier texte propre a l'application (une ligne par chemin), pas
 * dans la configuration du projet Unreal : un `.sceno` ouvert depuis n'importe ou doit
 * se retrouver dans les recents. `GConfig` a ete ecarte : il ne relit pas de facon fiable
 * un fichier hors de sa liste.
 *
 * Regles : le plus recent en tete, pas de doublon (comparaison insensible a la casse),
 * liste plafonnee, et les chemins disparus peuvent etre retires.
 */
class SCENODATA_API FScenoRecentProjects
{
public:
	/** `InIniFilename` vide : `Saved/Config/ScenoAppProjects.ini`. */
	explicit FScenoRecentProjects(const FString& InIniFilename = FString());

	/** Nombre maximum d'entrees conservees. */
	static int32 MaxEntries();

	void Load();
	void Save() const;

	/** Remonte le chemin en tete ; renvoie false si le chemin est vide. */
	bool Add(const FString& ProjectPath);
	bool Remove(const FString& ProjectPath);

	/** Retire les chemins qui n'existent plus ; renvoie le nombre retire. */
	int32 PruneMissing();

	const TArray<FString>& Get() const { return Entries; }
	const FString& GetIniFilename() const { return IniFilename; }

	/** Chemin par defaut du fichier de recents (une ligne par chemin). */
	static FString DefaultIniFilename();

private:
	FString IniFilename;
	TArray<FString> Entries;
};
