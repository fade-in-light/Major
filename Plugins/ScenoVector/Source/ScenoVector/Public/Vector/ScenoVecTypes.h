// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

#include "ScenoVecTypes.generated.h"

/** Type de primitive vectorielle d'un plan. */
UENUM()
enum class EScenoPrimitiveType : uint8
{
	Line,
	Polyline,
	Arc,
	Text,
	Symbol,
};

/** Type de vue orthographique. */
UENUM()
enum class EScenoViewType : uint8
{
	Plan,
	Section,
	Elevation,
};

/** Axe de visee (plan, elevation) ou normale du plan de coupe (section). */
UENUM()
enum class EScenoAxis : uint8
{
	X,
	Y,
	Z,
};

UENUM()
enum class EScenoDimensionType : uint8
{
	Linear,
	Angular,
	Radius,
};

/**
 * Point 2D en millimetres papier.
 *
 * `double` partout : a 1:50, une scene de 100 m tient sur 2 m de papier et le millimetre papier
 * vaut 5 cm reels ; le flottant simple ne tient pas la cote au dixieme de millimetre.
 */
USTRUCT()
struct SCENOVECTOR_API FScenoVec2
{
	GENERATED_BODY()

	UPROPERTY()
	double X = 0.0;

	UPROPERTY()
	double Y = 0.0;

	FScenoVec2() = default;

	FScenoVec2(double InX, double InY)
		: X(InX)
		, Y(InY)
	{
	}

	FScenoVec2 operator+(const FScenoVec2& Other) const { return FScenoVec2(X + Other.X, Y + Other.Y); }
	FScenoVec2 operator-(const FScenoVec2& Other) const { return FScenoVec2(X - Other.X, Y - Other.Y); }
	FScenoVec2 operator*(double Factor) const { return FScenoVec2(X * Factor, Y * Factor); }

	double Length() const { return FMath::Sqrt(X * X + Y * Y); }
	double DistanceTo(const FScenoVec2& Other) const { return (*this - Other).Length(); }

	FString ToString() const { return FString::Printf(TEXT("%.3f,%.3f"), X, Y); }
};

/** Primitive de dessin : trait, polyligne, arc, texte ou insertion de symbole. */
USTRUCT()
struct SCENOVECTOR_API FScenoDrawPrimitive
{
	GENERATED_BODY()

	UPROPERTY()
	EScenoPrimitiveType Type = EScenoPrimitiveType::Line;

	UPROPERTY()
	TArray<FScenoVec2> Points;

	UPROPERTY()
	FLinearColor Color = FLinearColor(0.05f, 0.05f, 0.05f, 1.0f);

	/** Epaisseur papier en millimetres (normes de dessin : 0,13 / 0,25 / 0,5 / 0,7). */
	UPROPERTY()
	float LineWeightMm = 0.25f;

	UPROPERTY()
	FName Layer = TEXT("geometry");

	UPROPERTY()
	FString Text;

	UPROPERTY()
	float TextHeightMm = 2.5f;

	UPROPERTY()
	FString SymbolId;
};

/** Cotation : points d'attache papier, ligne decalee, texte. */
USTRUCT()
struct SCENOVECTOR_API FScenoDimension
{
	GENERATED_BODY()

	UPROPERTY()
	EScenoDimensionType Type = EScenoDimensionType::Linear;

	UPROPERTY()
	FScenoVec2 Start;

	UPROPERTY()
	FScenoVec2 End;

	UPROPERTY()
	double OffsetMm = 0.0;

	/** Vide = valeur calculee depuis l'echelle. */
	UPROPERTY()
	FString Text;

	UPROPERTY()
	bool bManual = false;
};

/** Une vue orthographique prete a exporter : primitives et cotations en millimetres papier. */
USTRUCT()
struct SCENOVECTOR_API FScenoDrawingView
{
	GENERATED_BODY()

	UPROPERTY()
	EScenoViewType Type = EScenoViewType::Plan;

	UPROPERTY()
	FString Title;

	/** Papier / monde : 0,02 = 1:50. */
	UPROPERTY()
	double Scale = 0.02;

	UPROPERTY()
	double PaperWidthMm = 297.0;

	UPROPERTY()
	double PaperHeightMm = 210.0;

	UPROPERTY()
	TArray<FScenoDrawPrimitive> Primitives;

	UPROPERTY()
	TArray<FScenoDimension> Dimensions;

	int32 NumPrimitivesOfType(EScenoPrimitiveType InType) const
	{
		int32 Count = 0;
		for (const FScenoDrawPrimitive& Primitive : Primitives)
		{
			Count += (Primitive.Type == InType) ? 1 : 0;
		}
		return Count;
	}
};
