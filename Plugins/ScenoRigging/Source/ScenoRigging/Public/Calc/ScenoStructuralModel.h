// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ScenoStructuralModel.generated.h"

/**
 * Modele structurel de rigging (etape 15).
 *
 * Unites : masses en kg (kgf pour les efforts), longueurs de portee en metres, positions de
 * levage en centimetres (repere Unreal, Z vers le haut) pour la vue 3D. Aucune valeur constructeur
 * n'est supposee : une section incomplete ou un palan sans capacite est refuse par le solveur,
 * jamais complete par un defaut silencieux.
 */

/** Categorie d'usage : fixe le coefficient de securite minimal (cf. ScenoSafetyFactors). */
UENUM()
enum class EScenoRiggingCategory : uint8
{
	/** Charge aerienne au-dessus du public : 8:1. */
	AerialPublic,
	/** Charge aerienne technique, hors public : 5:1. */
	AerialTechnical,
	/** Structure au sol : 3:1. */
	Ground,
	/** Elingues et sangles : 7:1. */
	Sling,
};

/** Caracteristiques mecaniques d'un pont, saisies manuellement depuis la fiche constructeur. */
USTRUCT()
struct SCENORIGGING_API FScenoTrussSection
{
	GENERATED_BODY()

	UPROPERTY()
	FString Id;

	UPROPERTY()
	FString Name;

	/** Module d'Young (MPa = N/mm2). 0 = non renseigne. */
	UPROPERTY()
	double YoungModulusMPa = 0.0;

	/** Moment d'inertie de flexion (cm4). 0 = non renseigne. */
	UPROPERTY()
	double InertiaCm4 = 0.0;

	/** Module de flexion elastique (cm3). 0 = non renseigne. */
	UPROPERTY()
	double SectionModulusCm3 = 0.0;

	/** Contrainte admissible (MPa), apres coefficient du fabricant. 0 = non renseignee. */
	UPROPERTY()
	double AllowableStressMPa = 0.0;

	/** Poids propre du pont (kg/m). 0 = non renseigne. */
	UPROPERTY()
	double SelfWeightKgPerM = 0.0;

	/** Fleche admissible : portee / ratio (200 = L/200). 0 = pas de limite de service. */
	UPROPERTY()
	double DeflectionLimitRatio = 200.0;

	/** Toutes les donnees necessaires au calcul sont-elles saisies ? */
	bool IsComplete() const
	{
		return YoungModulusMPa > 0.0 && InertiaCm4 > 0.0 && SectionModulusCm3 > 0.0
			&& AllowableStressMPa > 0.0 && SelfWeightKgPerM > 0.0;
	}
};

/** Charge ponctuelle appliquee sur une travee. */
USTRUCT()
struct SCENORIGGING_API FScenoLoad
{
	GENERATED_BODY()

	UPROPERTY()
	FString Id;

	UPROPERTY()
	FString Name;

	/** Masse reprise (kg). */
	UPROPERTY()
	double MassKg = 0.0;

	/** Position d'application depuis l'appui A (m). */
	UPROPERTY()
	double PositionM = 0.0;

	/** Categorie de la charge : au-dessus du public ou non. */
	UPROPERTY()
	EScenoRiggingCategory Category = EScenoRiggingCategory::AerialTechnical;
};

/** Travee isostatique : un pont entre deux points de levage (ou deux appuis). */
USTRUCT()
struct SCENORIGGING_API FScenoTrussSpan
{
	GENERATED_BODY()

	UPROPERTY()
	FString Id;

	/** Identifiant de la section utilisee (`FScenoStructure::Sections`). */
	UPROPERTY()
	FString SectionId;

	/** Portee entre appuis (m). */
	UPROPERTY()
	double LengthM = 0.0;

	/** Poids propre effectivement repris (kg/m) ; 0 = explicitement neglige. */
	UPROPERTY()
	double SelfWeightKgPerM = 0.0;

	/** Charge uniforme admissible constructeur (kg/m) ; 0 = non renseignee. */
	UPROPERTY()
	double MaxUniformLoadKgPerM = 0.0;

	/** Charge ponctuelle admissible constructeur (kg) ; 0 = non renseignee. */
	UPROPERTY()
	double MaxPointLoadKg = 0.0;

	/** Appui A (identifiant d'un `FScenoHoistPoint`) ; vide = appui non modelise. */
	UPROPERTY()
	FString HoistAId;

	/** Appui B (identifiant d'un `FScenoHoistPoint`) ; vide = appui non modelise. */
	UPROPERTY()
	FString HoistBId;

	UPROPERTY()
	EScenoRiggingCategory Category = EScenoRiggingCategory::AerialTechnical;

	UPROPERTY()
	TArray<FScenoLoad> Loads;

	/** Somme des charges ponctuelles (kg). */
	double TotalPointLoadKg() const
	{
		double Total = 0.0;
		for (const FScenoLoad& Load : Loads)
		{
			Total += Load.MassKg;
		}
		return Total;
	}
};

/** Point de levage : palan, chaine ou elingue d'accroche. */
USTRUCT()
struct SCENORIGGING_API FScenoHoistPoint
{
	GENERATED_BODY()

	UPROPERTY()
	FString Id;

	UPROPERTY()
	FString Name;

	/** Position dans la scene (cm). */
	UPROPERTY()
	FVector Position = FVector::ZeroVector;

	/** Capacite utile (kg) ; 0 = non renseignee, refus si le point porte une charge. */
	UPROPERTY()
	double CapacityKg = 0.0;

	/** Charge independante des ponts (kg) : echelle, praticable, decor. */
	UPROPERTY()
	double ExtraLoadKg = 0.0;

	UPROPERTY()
	EScenoRiggingCategory Category = EScenoRiggingCategory::AerialTechnical;
};

/** Structure complete : sections, travees et points de levage d'une implantation. */
USTRUCT()
struct SCENORIGGING_API FScenoStructure
{
	GENERATED_BODY()

	UPROPERTY()
	FString Name;

	UPROPERTY()
	TArray<FScenoTrussSection> Sections;

	UPROPERTY()
	TArray<FScenoTrussSpan> Spans;

	UPROPERTY()
	TArray<FScenoHoistPoint> Hoists;

	const FScenoTrussSection* FindSection(const FString& Id) const
	{
		return Sections.FindByPredicate([&Id](const FScenoTrussSection& Section) { return Section.Id == Id; });
	}

	const FScenoHoistPoint* FindHoist(const FString& Id) const
	{
		return Hoists.FindByPredicate([&Id](const FScenoHoistPoint& Hoist) { return Hoist.Id == Id; });
	}

	FScenoHoistPoint* FindHoist(const FString& Id)
	{
		return Hoists.FindByPredicate([&Id](const FScenoHoistPoint& Hoist) { return Hoist.Id == Id; });
	}
};
