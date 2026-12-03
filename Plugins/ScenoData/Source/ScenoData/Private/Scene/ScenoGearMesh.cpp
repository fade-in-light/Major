// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoGearMesh.h"

namespace
{
	/** Assembleur de faces : chaque face porte sa normale, l'ombrage reste plat. */
	struct FBuilder
	{
		TArray<FScenoGearVertex> Vertices;
		TArray<int32> Indices;

		int32 AddVertex(const FVector& Position, const FVector& Normal)
		{
			FScenoGearVertex& Vertex = Vertices.AddDefaulted_GetRef();
			Vertex.Position = Position;
			Vertex.Normal = Normal;
			return Vertices.Num() - 1;
		}

		void AddTriangle(const FVector& A, const FVector& B, const FVector& C, const FVector& Normal)
		{
			const int32 IndexA = AddVertex(A, Normal);
			const int32 IndexB = AddVertex(B, Normal);
			const int32 IndexC = AddVertex(C, Normal);
			Indices.Add(IndexA);
			Indices.Add(IndexB);
			Indices.Add(IndexC);
		}

		void AddQuad(const FVector& A, const FVector& B, const FVector& C, const FVector& D,
			const FVector& Normal)
		{
			AddTriangle(A, B, C, Normal);
			AddTriangle(A, C, D, Normal);
		}

		/** Boite centree, demi-dimensions donnees. */
		void AddBox(const FVector& Center, const FVector& Half)
		{
			const double X0 = Center.X - Half.X, X1 = Center.X + Half.X;
			const double Y0 = Center.Y - Half.Y, Y1 = Center.Y + Half.Y;
			const double Z0 = Center.Z - Half.Z, Z1 = Center.Z + Half.Z;

			const FVector Right(1.0, 0.0, 0.0);
			const FVector Back(0.0, 1.0, 0.0);
			const FVector Up(0.0, 0.0, 1.0);

			AddQuad(FVector(X1, Y0, Z0), FVector(X1, Y1, Z0), FVector(X1, Y1, Z1), FVector(X1, Y0, Z1), Right);
			AddQuad(FVector(X0, Y1, Z0), FVector(X0, Y0, Z0), FVector(X0, Y0, Z1), FVector(X0, Y1, Z1), -Right);
			AddQuad(FVector(X0, Y1, Z0), FVector(X1, Y1, Z0), FVector(X1, Y1, Z1), FVector(X0, Y1, Z1), Back);
			AddQuad(FVector(X1, Y0, Z0), FVector(X0, Y0, Z0), FVector(X0, Y0, Z1), FVector(X1, Y0, Z1), -Back);
			AddQuad(FVector(X0, Y0, Z1), FVector(X1, Y0, Z1), FVector(X1, Y1, Z1), FVector(X0, Y1, Z1), Up);
			AddQuad(FVector(X0, Y1, Z0), FVector(X1, Y1, Z0), FVector(X1, Y0, Z0), FVector(X0, Y0, Z0), -Up);
		}

		/**
		 * Cylindre droit. `Axis` : 0 = X (optique), 1 = Y, 2 = Z.
		 * Les capuchons sont des eventails : un disque plat se lit comme une optique.
		 */
		void AddCylinder(const FVector& Center, int32 Axis, double Radius, double HalfLength,
			int32 Segments, bool bCaps)
		{
			const int32 Count = FMath::Clamp(Segments, 3, 64);
			FVector AxisVector = FVector::ForwardVector;
			FVector BasisU = FVector::RightVector;
			FVector BasisV = FVector::UpVector;
			if (Axis == 1)
			{
				AxisVector = FVector::RightVector;
				BasisU = FVector::ForwardVector;
				BasisV = FVector::UpVector;
			}
			else if (Axis == 2)
			{
				AxisVector = FVector::UpVector;
				BasisU = FVector::ForwardVector;
				BasisV = FVector::RightVector;
			}

			for (int32 Index = 0; Index < Count; ++Index)
			{
				const double AngleA = 2.0 * PI * Index / Count;
				const double AngleB = 2.0 * PI * (Index + 1) / Count;
				const FVector RadialA = BasisU * FMath::Cos(AngleA) + BasisV * FMath::Sin(AngleA);
				const FVector RadialB = BasisU * FMath::Cos(AngleB) + BasisV * FMath::Sin(AngleB);
				const FVector NormalA = RadialA;
				const FVector NormalB = RadialB;

				const FVector StartA = Center - AxisVector * HalfLength + RadialA * Radius;
				const FVector EndA = Center + AxisVector * HalfLength + RadialA * Radius;
				const FVector StartB = Center - AxisVector * HalfLength + RadialB * Radius;
				const FVector EndB = Center + AxisVector * HalfLength + RadialB * Radius;

				// Deux triangles par segment, normale interpolee pour un cylindre lisse.
				const int32 IA0 = AddVertex(StartA, NormalA);
				const int32 IA1 = AddVertex(EndA, NormalA);
				const int32 IB0 = AddVertex(StartB, NormalB);
				const int32 IB1 = AddVertex(EndB, NormalB);
				Indices.Add(IA0);
				Indices.Add(IA1);
				Indices.Add(IB0);
				Indices.Add(IB0);
				Indices.Add(IA1);
				Indices.Add(IB1);

				if (bCaps)
				{
					const FVector StartCenter = Center - AxisVector * HalfLength;
					const FVector EndCenter = Center + AxisVector * HalfLength;
					AddTriangle(StartCenter, StartA, StartB, -AxisVector);
					AddTriangle(EndCenter, EndA, EndB, AxisVector);
				}
			}
		}
	};

	double Safe(double Value)
	{
		return Value > 0.0 ? Value : 4.0;
	}
}

EScenoGearKind ScenoGear::KindFromCategory(const FString& Category, const FString& TypeName)
{
	const FString Haystack = (Category + TEXT(" ") + TypeName).ToLower();

	if (Haystack.Contains(TEXT("moving")) || Haystack.Contains(TEXT("mover"))
		|| Haystack.Contains(TEXT("lyre")) || Haystack.Contains(TEXT("head")))
	{
		return EScenoGearKind::MovingHead;
	}
	if (Haystack.Contains(TEXT("strobe")) || Haystack.Contains(TEXT("stroboscope")))
	{
		return EScenoGearKind::Strobe;
	}
	if (Haystack.Contains(TEXT("bar")) || Haystack.Contains(TEXT("batten")))
	{
		return EScenoGearKind::WashBar;
	}
	if (Haystack.Contains(TEXT("profile")) || Haystack.Contains(TEXT("spot"))
		|| Haystack.Contains(TEXT("fresnel")) || Haystack.Contains(TEXT("projecteur"))
		|| Haystack.Contains(TEXT("parnel")) || Haystack.Contains(TEXT("decoupe")))
	{
		return EScenoGearKind::Profile;
	}
	if (Haystack.Contains(TEXT("par")) || Haystack.Contains(TEXT("wash")))
	{
		return EScenoGearKind::Par;
	}
	return EScenoGearKind::Generic;
}

FString ScenoGear::KindName(EScenoGearKind Kind)
{
	switch (Kind)
	{
	case EScenoGearKind::MovingHead:
		return TEXT("moving head");
	case EScenoGearKind::Par:
		return TEXT("par");
	case EScenoGearKind::Strobe:
		return TEXT("strobe");
	case EScenoGearKind::WashBar:
		return TEXT("barre");
	case EScenoGearKind::Profile:
		return TEXT("decoupe");
	default:
		return TEXT("generique");
	}
}

FScenoGearMesh ScenoGear::MakeMesh(EScenoGearKind Kind, double WidthCm, double DepthCm,
	double HeightCm, const FScenoGearOptions& Options)
{
	const double Width = Safe(WidthCm);
	const double Depth = Safe(DepthCm);
	const double Height = Safe(HeightCm);
	const int32 Segments = FMath::Clamp(Options.Segments, 3, 64);

	FBuilder Builder;
	switch (Kind)
	{
	case EScenoGearKind::MovingHead:
	{
		// Pied, deux bras d'etrier, tete, optique : la silhouette qui se lit de loin.
		Builder.AddBox(FVector(0.0, 0.0, Height * 0.14),
			FVector(Depth * 0.42, Width * 0.46, Height * 0.14));
		const double ArmThickness = FMath::Max(1.2, Width * 0.07);
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			Builder.AddBox(FVector(0.0, Side * (Width * 0.44 - ArmThickness * 0.5), Height * 0.42),
				FVector(Depth * 0.22, ArmThickness * 0.5, Height * 0.22));
		}
		Builder.AddBox(FVector(0.0, 0.0, Height * 0.78),
			FVector(Depth * 0.30, Width * 0.34, Height * 0.22));
		if (Options.bDetail)
		{
			Builder.AddCylinder(FVector(Depth * 0.30, 0.0, Height * 0.78), 0,
				FMath::Min(Width, Depth) * 0.17, Depth * 0.06, Segments, true);
		}
		break;
	}
	case EScenoGearKind::Par:
	{
		Builder.AddBox(FVector(0.0, 0.0, Height * 0.07),
			FVector(Width * 0.16, Depth * 0.28, Height * 0.07));
		Builder.AddCylinder(FVector(0.0, 0.0, Height * 0.55), 0,
			FMath::Min(Width, Depth) * 0.44, Height * 0.32, Segments, true);
		if (Options.bDetail)
		{
			Builder.AddCylinder(FVector(Height * 0.32 + 0.6, 0.0, Height * 0.55), 0,
				FMath::Min(Width, Depth) * 0.30, Height * 0.05, Segments, true);
		}
		break;
	}
	case EScenoGearKind::Strobe:
	{
		Builder.AddBox(FVector(0.0, 0.0, Height * 0.09),
			FVector(Width * 0.28, Depth * 0.30, Height * 0.09));
		Builder.AddBox(FVector(0.0, 0.0, Height * 0.55),
			FVector(Depth * 0.30, Width * 0.48, Height * 0.34));
		Builder.AddBox(FVector(Depth * 0.30, 0.0, Height * 0.55),
			FVector(Depth * 0.05, Width * 0.40, Height * 0.26));
		if (Options.bDetail)
		{
			// Vasque de flash : un disque en avant du corps, comme sur une strobe de salle.
			Builder.AddCylinder(FVector(Depth * 0.33, 0.0, Height * 0.55), 0,
				FMath::Min(Width * 0.32, Height * 0.22), Depth * 0.04, Segments, true);
		}
		break;
	}
	case EScenoGearKind::WashBar:
	{
		Builder.AddBox(FVector(0.0, 0.0, Height * 0.62),
			FVector(Depth * 0.30, Width * 0.48, Height * 0.30));
		const int32 LensCount = FMath::Clamp(FMath::RoundToInt(Width / FMath::Max(9.0, Height * 0.9)), 2, 6);
		// Les optiques restent dans l'emprise de la barre : rien ne depasse la fiche technique.
		const double LensRadius = FMath::Min(Height * 0.13, Width * 0.10);
		for (int32 Index = 0; Index < LensCount; ++Index)
		{
			const double Fraction = LensCount > 1 ? Index / static_cast<double>(LensCount - 1) : 0.5;
			const double OffsetY = (-0.5 + Fraction) * FMath::Max(0.0, Width * 0.5 - LensRadius * 1.4);
			Builder.AddCylinder(FVector(Depth * 0.30, OffsetY, Height * 0.62), 0,
				LensRadius, Depth * 0.05, Segments, true);
		}
		break;
	}
	case EScenoGearKind::Profile:
	{
		Builder.AddBox(FVector(0.0, 0.0, Height * 0.06),
			FVector(Width * 0.16, Depth * 0.24, Height * 0.06));
		Builder.AddCylinder(FVector(0.0, 0.0, Height * 0.58), 0,
			FMath::Min(Width, Depth) * 0.34, Height * 0.40, Segments, true);
		if (Options.bDetail)
		{
			Builder.AddBox(FVector(-Height * 0.22, 0.0, Height * 0.58),
				FVector(Height * 0.16, Width * 0.14, Height * 0.09));
		}
		break;
	}
	default:
		Builder.AddBox(FVector(0.0, 0.0, Height * 0.5), FVector(Width * 0.5, Depth * 0.5, Height * 0.5));
		break;
	}

	FScenoGearMesh Mesh;
	Mesh.Vertices = MoveTemp(Builder.Vertices);
	Mesh.Indices = MoveTemp(Builder.Indices);

	FBox Bounds(ForceInit);
	for (const FScenoGearVertex& Vertex : Mesh.Vertices)
	{
		Bounds += Vertex.Position;
	}
	Mesh.Bounds = Bounds;
	return Mesh;
}
