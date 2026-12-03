// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

class FScenoDatabase;

/** Gravite d'une alerte de validation. Aucune alerte n'empeche une action. */
enum class EScenoValidationSeverity : uint8
{
	Info,
	Warning,
	Error
};

/** Texte stable pour l'UI et les rapports. */
SCENODATA_API const TCHAR* ScenoValidationSeverityToString(EScenoValidationSeverity Severity);

/** Identifiants des regles livrees avec T5. */
namespace ScenoValidationRuleIds
{
	constexpr const TCHAR* DmxOverlap = TEXT("dmx.overlap");
	constexpr const TCHAR* DmxRange = TEXT("dmx.range");
	constexpr const TCHAR* LayoutCollision = TEXT("layout.collision");
	constexpr const TCHAR* PowerBudget = TEXT("power.budget");
	constexpr const TCHAR* PowerMissingCircuit = TEXT("power.circuit-missing");
}

/** Une alerte lisible : la regle, l'objet vise et le message. */
struct SCENODATA_API FScenoValidationIssue
{
	FString RuleId;
	FString RuleLabel;
	EScenoValidationSeverity Severity = EScenoValidationSeverity::Warning;
	/** Fixture, circuit ou cable concerne (selon la regle). */
	FString SubjectId;
	FString SubjectLabel;
	FString Message;
};

/** Fixture telle que les regles la voient : aucune reference a la base. */
struct SCENODATA_API FScenoValidationFixture
{
	FString Id;
	FString Label;
	FString TypeId;
	FString LayerId;
	FVector Location = FVector::ZeroVector;
	FRotator Rotation = FRotator::ZeroRotator;
	/** Dimensions du type, en cm ; 0 = inconnue (la regle de collision applique un plancher). */
	double WidthCm = 0.0;
	double DepthCm = 0.0;
	int32 Universe = 1;
	int32 Address = 1;
	int32 Footprint = 1;
	FString CircuitId;
	/** Puissance du type en watts ; 0 = inconnue. */
	double Watts = 0.0;
};

struct SCENODATA_API FScenoValidationCircuit
{
	FString Id;
	FString Name;
	FString Phase;
	double Voltage = 230.0;
	double BreakerAmps = 16.0;
	double CosPhi = 0.95;
};

/** Instantane immuable consomme par les regles. */
struct SCENODATA_API FScenoValidationScene
{
	FString ProjectId;
	TArray<FScenoValidationFixture> Fixtures;
	TArray<FScenoValidationCircuit> Circuits;
};

/**
 * Une regle independante : elle lit la scene et ajoute des alertes.
 *
 * Contrat : `Validate` ne modifie jamais la scene et ne touche ni a la base ni a l'UI.
 * Elle est donc appelable depuis un test, le panneau ou un futur export.
 */
class SCENODATA_API IScenoValidationRule
{
public:
	virtual ~IScenoValidationRule() = default;

	virtual FString GetId() const = 0;
	virtual FString GetLabel() const = 0;
	virtual FString GetDescription() const = 0;
	virtual EScenoValidationSeverity GetDefaultSeverity() const = 0;

	virtual void Validate(const FScenoValidationScene& Scene,
		TArray<FScenoValidationIssue>& OutIssues) const = 0;
};

/** Metadonnees d'une regle pour le panneau (activation/desactivation). */
struct SCENODATA_API FScenoValidationRuleInfo
{
	FString Id;
	FString Label;
	FString Description;
	EScenoValidationSeverity Severity = EScenoValidationSeverity::Warning;
};

/**
 * Moteur de validation : registre de regles + execution filtree.
 *
 * Les alertes sont triees par gravite decroissante, puis par regle et par sujet. Le moteur
 * n'ecrit rien : une scene valide ou invalide reste strictement identique apres l'execution.
 */
class SCENODATA_API FScenoValidationEngine
{
public:
	/** Regles livrees : collisions 2D, DMX, energie. */
	static TArray<TSharedRef<IScenoValidationRule>> DefaultRules();

	static TArray<FScenoValidationRuleInfo> DescribeRules(
		const TArray<TSharedRef<IScenoValidationRule>>& Rules);

	/** Execute les regles non desactivees. `DisabledRuleIds` vide = toutes actives. */
	static TArray<FScenoValidationIssue> Run(const FScenoValidationScene& Scene,
		const TArray<TSharedRef<IScenoValidationRule>>& Rules,
		const TSet<FString>& DisabledRuleIds);

	/** Raccourci avec les regles par defaut. */
	static TArray<FScenoValidationIssue> RunDefault(const FScenoValidationScene& Scene,
		const TSet<FString>& DisabledRuleIds);
};

namespace ScenoValidation
{
	/**
	 * Charge l'instantane d'un projet depuis SQLite (fixtures, dimensions/puissances des types,
	 * circuits). Lecture seule : aucune commande, aucune revision incrementee.
	 */
	SCENODATA_API bool LoadScene(FScenoDatabase& Database, const FString& ProjectId,
		FScenoValidationScene& OutScene, FString& OutError);
}
