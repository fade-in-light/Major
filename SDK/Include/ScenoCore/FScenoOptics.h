// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "FScenoOptics.generated.h"

/**
 * Parametres optiques d'un projecteur, derives d'un profil GDTF.
 * Le mapping attribut GDTF -> champ est centralise dans SetFromGdtfAttribute.
 */
USTRUCT(BlueprintType)
struct FScenoOptics
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Optics") float BeamAngleDeg = 20.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Optics") float FieldAngleDeg = 24.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Optics") float Zoom = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Optics") float FocusDistance = 10.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Optics") float Frost = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Optics") float Iris = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Optics") float PrismFacets = 1.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Optics") float PrismRotation = 0.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Optics") FVector4 Shutters = FVector4(0, 0, 0, 0);
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Optics") FName GoboSlot;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Optics") FName GoboRotation;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Optics") float ColorTemperature = 6500.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Optics") float Candelas = 12000.f;

	/** Mapping centralise attribut GDTF -> champ. Renvoie true si l'attribut est reconnu. */
	bool SetFromGdtfAttribute(const FName& Attribute, float Value)
	{
		const FString A = Attribute.ToString().ToLower();
		if (A == TEXT("zoom")) { Zoom = FMath::Clamp(Value, 0.f, 1.f); return true; }
		if (A == TEXT("frost")) { Frost = FMath::Clamp(Value, 0.f, 1.f); return true; }
		if (A == TEXT("iris")) { Iris = FMath::Clamp(Value, 0.f, 1.f); return true; }
		if (A == TEXT("prismrotation")) { PrismRotation = Value; return true; }
		if (A == TEXT("colortemperature") || A == TEXT("cto")) { ColorTemperature = Value; return true; }
		if (A == TEXT("candela") || A == TEXT("luminousflux")) { Candelas = Value; return true; }
		if (A == TEXT("focus") || A == TEXT("focusdistance")) { FocusDistance = Value; return true; }
		return false;
	}

	/** Mapping pour les attributs de type nom (gobo, etc.). */
	bool SetFromGdtfAttribute(const FName& Attribute, const FName& Value)
	{
		const FString A = Attribute.ToString().ToLower();
		if (A.Contains(TEXT("gobo")) && A.Contains(TEXT("rotation"))) { GoboRotation = Value; return true; }
		if (A.Contains(TEXT("gobo"))) { GoboSlot = Value; return true; }
		return false;
	}
};
