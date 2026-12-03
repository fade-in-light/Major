// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Enregistrements de la base unifiee.
 *
 * Structures simples (aucun UObject) : elles sont lues et ecrites par les repositories, puis
 * converties par les vues (3D, plan, listing). Il n'y a pas de SQL ici, ni d'ailleurs ailleurs
 * qu'en `Private/Repo` et `Private/Db`.
 */

/** Resultat d'une ecriture avec verrou optimiste. */
enum class EScenoWriteResult : uint8
{
	Ok,
	NotFound,
	/** La revision lue ne correspond plus : quelqu'un a ecrit entre-temps. */
	Conflict,
	Error,
};

/** Unites : positions et rotations en centimetres et degres (repere Unreal). */
struct SCENODATA_API FScenoProject
{
	FString Id;
	FString Name;
	int64 CreatedAt = 0;
	int64 UpdatedAt = 0;
	int32 SchemaVersion = 0;
};

struct SCENODATA_API FScenoLayer
{
	FString Id;
	FString ProjectId;
	FString Name;
	bool bVisible = true;
	int32 SortOrder = 0;
	/** Couleur d'affichage `#RRGGBB` (migration 006). */
	FString Color = TEXT("#808080");
	/** Un calque verrouille n'est pas editable, sans etre cache (migration 006). */
	bool bLocked = false;
	/** Incrementee a chaque ecriture (migration 003). */
	int32 Revision = 0;
};

/**
 * Groupe nomme de fixtures (migration 007) : une selection reutilisable.
 *
 * Un groupe est **orthogonal au calque** : le calque est l'appartenance unique d'une fixture
 * (ou elle est rangee), le groupe est une appartenance multiple (ce qu'on veut selectionner
 * ensemble). Confondre les deux rend impossible « les latéraux du pont 2 ».
 */
struct SCENODATA_API FScenoGroup
{
	FString Id;
	FString ProjectId;
	FString Name;
	int32 SortOrder = 0;
	int32 Revision = 0;
};

/** Nature d'un accessoire (migration 008). */
enum class EScenoAccessoryKind : uint8
{
	/** Decoupe la forme du faisceau. */
	Gobo,
	/** Filtre coloré qui refroidit ou réchauffe (CTB / CTO...). */
	Gel,
	/** Élargit le faisceau (frost, silk...). */
	Diffuser,
	/** Diaphragme : réduit le diamètre sans changer la couleur. */
	Iris,
};

/** Conversions texte <-> nature, pour la base et les rapports. */
namespace ScenoAccessoryKinds
{
	SCENODATA_API const TCHAR* ToString(EScenoAccessoryKind Kind);

	/** @return false si le texte n'est pas une nature connue. */
	SCENODATA_API bool FromString(const FString& Text, EScenoAccessoryKind& OutKind);
}

/**
 * Accessoire de bibliothèque (migration 008) : gobo, gélatine, diffuseur ou iris.
 *
 * Les valeurs que le rendu et la photométrie utilisent sont portées par la ligne, pas
 * déduites du nom : `Transmission` (0..1) est le facteur de perte, `MiredShift` le virage de
 * température (négatif = refroidit), `AngleDegrees` l'angle élargi d'un diffuseur.
 */
struct SCENODATA_API FScenoAccessory
{
	FString Id;
	FString ProjectId;
	EScenoAccessoryKind Kind = EScenoAccessoryKind::Gobo;
	FString Name;
	/** Référence commerciale (`R103`, `L201`, `breakup`). */
	FString Reference;
	/** Facteur de transmission 0..1 : 1 = transparent, 0.3 = 70 % de perte. */
	double Transmission = 1.0;
	/** Virage de température en mired (négatif = plus froid). */
	double MiredShift = 0.0;
	/** Angle de faisceau après l'accessoire (diffuseur) ; 0 = inchangé. */
	double AngleDegrees = 0.0;
	/** Nom de la texture procédurale ou du fichier de gobo. */
	FString Image;
	int32 Revision = 0;
};

struct SCENODATA_API FScenoFixtureTypeRow
{
	FString Id;
	FString Name;
	FString Manufacturer;
	/** Famille de la fiche (`Moving head`, `PAR`, `Strobe`...). */
	FString Category;
	/** Fichier GDTF brut (peut etre vide). */
	TArray<uint8> GdtfBlob;
	/** Canaux DMX du mode par defaut. */
	int32 Footprint = 0;
	/** Modes DMX serialises (`[{ "name": "Basic", "footprint": 16 }]`). */
	FString ModesJson;
	/** Dimensions reelles hors tout, en cm (0 = non renseignee). */
	double WidthCm = 0.0;
	double HeightCm = 0.0;
	double DepthCm = 0.0;
	/** Masse de l'appareil, en kg (0 = non renseignee). */
	double WeightKg = 0.0;
	/** Puissance electrique maximale, en watts (0 = non renseignee). */
	double PowerWatts = 0.0;
	/** Connecteurs d'alimentation et de signal, en texte libre. */
	FString Connectors;
};

struct SCENODATA_API FScenoFixture
{
	FString Id;
	FString ProjectId;
	FString LayerId;
	FString TypeId;
	FString DmxMode;
	int32 Universe = 1;
	int32 Address = 1;
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	/** Circuit electrique (E16) ; vide = non affectee. */
	FString CircuitId;
	/** Champs extensibles (couleur, accessoires...) : jamais le coeur du modele. */
	FString MetaJson;
	/** Incrementee a chaque ecriture (migration 003). */
	int32 Revision = 0;
};

/** Mode de rendu du viewport (E17) : donnee, consommee par le rendu quand il existera. */
enum class EScenoViewMode : uint8
{
	Wireframe,
	Shaded,
	Rendered
};

namespace ScenoViewModes
{
	SCENODATA_API const TCHAR* ToString(EScenoViewMode Mode);
	SCENODATA_API bool FromString(const FString& Text, EScenoViewMode& OutMode);
}

/**
 * Camera du viewport (E17) : orbite autour d'une cible, une par projet.
 *
 * Tout est en centimetres, l'unite de l'acteur. `Distance` est la distance a la cible, pas une
 * position : c'est ce qui rend l'orbite et le zoom independants de l'echelle de la scene.
 */
struct SCENODATA_API FScenoViewportCamera
{
	FVector Target = FVector::ZeroVector;
	/** Lacet autour de Z, en degres, normalise dans [0, 360). */
	double Yaw = 0.0;
	/** Elevation en degres, bornee a +/-89,9 : un pincement exact casserait le lacet. */
	double Pitch = 0.0;
	double Distance = 1200.0;
	/** Largeur couverte en orthographique, en centimetres. */
	double OrthoWidth = 1200.0;
	bool bOrtho = false;
	EScenoViewMode ViewMode = EScenoViewMode::Shaded;
	bool bBloom = true;
	double Exposure = 1.0;
	/** Incrementee a chaque enregistrement (migration 010). */
	int32 Revision = 0;
};

struct SCENODATA_API FScenoCircuit
{
	FString Id;
	FString ProjectId;
	FString Name;
	/** L1, L2 ou L3 : la phase porte le desequilibre d'un tableau triphase. */
	FString Phase = TEXT("L1");
	double Voltage = 230.0;
	double BreakerAmps = 16.0;
	/** Facteur de puissance : 1 pour du DMX/electronique, 0,9..0,95 pour des lampes. */
	double CosPhi = 0.95;
	/** Incrementee a chaque ecriture. */
	int32 Revision = 0;
};

struct SCENODATA_API FScenoCable
{
	FString Id;
	FString ProjectId;
	FString FromFixture;
	FString ToFixture;
	FString Connector;
	double LengthM = 0.0;
	FString Notes;
	/**
	 * Etiquette terrain (`L1-024`), attribuee a la creation et **jamais recalculee** : un cable
	 * etiquette puis deplace garde son repere (migration 013). Vide pour les cables anterieurs.
	 */
	FString Label;
	/** Incrementee a chaque ecriture (migration 003). */
	int32 Revision = 0;
};

struct SCENODATA_API FScenoInventoryItem
{
	FString Id;
	FString ProjectId;
	FString TypeId;
	int32 Quantity = 0;
	FString Owner;
	double DailyRate = 0.0;
	/** Ajoute par la migration 002 (`good` par defaut). */
	FString Condition = TEXT("good");
	/** Incrementee a chaque ecriture (migration 003). */
	int32 Revision = 0;
};
