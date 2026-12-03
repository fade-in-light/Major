// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoPreview3D.h"

#include "Scene/ScenoViewportGrid.h"

namespace
{
	double SanitizeDimension(double Value, double Fallback)
	{
		const double Resolved = Value > 0.0 ? Value : Fallback;
		return FMath::Clamp(Resolved, 1.0, 100000.0);
	}
}

FScenoPreviewBox ScenoPreview::MakeBox(const FVector& Position, const FRotator& Rotation,
	double WidthCm, double DepthCm, double HeightCm, double FallbackSizeCm)
{
	const double Fallback = FallbackSizeCm > 0.0 ? FallbackSizeCm : 20.0;
	const double Width = SanitizeDimension(WidthCm, Fallback);
	const double Depth = SanitizeDimension(DepthCm, Width);
	const double Height = SanitizeDimension(HeightCm, FMath::Max(Width * 1.25, 10.0));
	const double HalfWidth = Width * 0.5;
	const double HalfDepth = Depth * 0.5;
	const double HalfHeight = Height * 0.5;

	FScenoPreviewBox Box;
	Box.Position = Position;
	Box.Rotation = Rotation;
	Box.WidthCm = Width;
	Box.DepthCm = Depth;
	Box.HeightCm = Height;
	Box.Center = Position + FVector(0.0, 0.0, HalfHeight);

	const FVector LocalCorners[BoxCornerCount] =
	{
		FVector(-HalfWidth, -HalfDepth, -HalfHeight),
		FVector(HalfWidth, -HalfDepth, -HalfHeight),
		FVector(HalfWidth, HalfDepth, -HalfHeight),
		FVector(-HalfWidth, HalfDepth, -HalfHeight),
		FVector(-HalfWidth, -HalfDepth, HalfHeight),
		FVector(HalfWidth, -HalfDepth, HalfHeight),
		FVector(HalfWidth, HalfDepth, HalfHeight),
		FVector(-HalfWidth, HalfDepth, HalfHeight)
	};

	Box.Corners.Reserve(BoxCornerCount);
	Box.BoundsMin = FVector(TNumericLimits<double>::Max());
	Box.BoundsMax = FVector(TNumericLimits<double>::Lowest());
	for (const FVector& Local : LocalCorners)
	{
		const FVector World = Position + Rotation.RotateVector(Local) + FVector(0.0, 0.0, HalfHeight);
		Box.Corners.Add(World);
		Box.BoundsMin.X = FMath::Min(Box.BoundsMin.X, World.X);
		Box.BoundsMin.Y = FMath::Min(Box.BoundsMin.Y, World.Y);
		Box.BoundsMin.Z = FMath::Min(Box.BoundsMin.Z, World.Z);
		Box.BoundsMax.X = FMath::Max(Box.BoundsMax.X, World.X);
		Box.BoundsMax.Y = FMath::Max(Box.BoundsMax.Y, World.Y);
		Box.BoundsMax.Z = FMath::Max(Box.BoundsMax.Z, World.Z);
	}

	return Box;
}

const TArray<FIntPoint>& ScenoPreview::GetBoxEdges()
{
	// Bas, haut, puis les quatre montants : 12 aretes, geometrie constante.
	static const TArray<FIntPoint> Edges =
	{
		FIntPoint(0, 1), FIntPoint(1, 2), FIntPoint(2, 3), FIntPoint(3, 0),
		FIntPoint(4, 5), FIntPoint(5, 6), FIntPoint(6, 7), FIntPoint(7, 4),
		FIntPoint(0, 4), FIntPoint(1, 5), FIntPoint(2, 6), FIntPoint(3, 7)
	};
	return Edges;
}

bool ScenoPreview::ProjectBox(const FScenoViewportCamera& Camera, const FVector2D& ViewportSize,
	double Fov, const FScenoPreviewBox& Box, FScenoPreviewProjectedBox& OutProjected)
{
	OutProjected = FScenoPreviewProjectedBox();
	OutProjected.Corners.SetNumZeroed(Box.Corners.Num());
	OutProjected.Depths.SetNumZeroed(Box.Corners.Num());

	for (int32 Index = 0; Index < Box.Corners.Num(); ++Index)
	{
		FVector2D Screen;
		double Depth = 0.0;
		if (ScenoViewport::ProjectToScreen(Camera, Box.Corners[Index], ViewportSize, Fov, Screen, Depth)
			&& Depth > ScenoViewport::NearClipCm)
		{
			OutProjected.Corners[Index] = Screen;
			OutProjected.Depths[Index] = Depth;
			++OutProjected.VisibleCount;
		}
	}

	const FVector ToCenter = Box.Center - ScenoViewport::CameraLocation(Camera);
	OutProjected.CenterDistance = ToCenter.Size();
	if (OutProjected.VisibleCount > 0)
	{
		OutProjected.CenterScreen = FVector2D::ZeroVector;
		for (int32 Index = 0; Index < OutProjected.Corners.Num(); ++Index)
		{
			if (OutProjected.Depths[Index] > ScenoViewport::NearClipCm)
			{
				OutProjected.CenterScreen += OutProjected.Corners[Index];
			}
		}
		OutProjected.CenterScreen /= static_cast<double>(OutProjected.VisibleCount);
	}
	return OutProjected.VisibleCount > 0;
}

void FScenoPreviewBatch::Reset()
{
	BoxCount = 0;
	CornerScreen.Reset();
	CornerDepth.Reset();
	CenterScreen.Reset();
	CenterDistance.Reset();
	DrawOrder.Reset();
}

void FScenoPreviewBatch::Begin(const FScenoViewportCamera& Camera,
	const FVector2D& ViewportSize, double Fov, int32 MaxBoxes)
{
	const int32 Boxes = FMath::Max(0, MaxBoxes);
	Reset();

	// Une matrice de vue pour toute l'image, au lieu d'une par point.
	Projector.Init(Camera, ViewportSize, Fov);
	CameraLocation = ScenoViewport::CameraLocation(Camera);

	// Une seule reservation : les images suivantes reutilisent la meme memoire.
	const int32 Corners = Boxes * ScenoPreview::BoxCornerCount;
	if (CornerScreen.Max() < Corners)
	{
		CornerScreen.Reserve(Corners);
		CornerDepth.Reserve(Corners);
	}
	if (CenterScreen.Max() < Boxes)
	{
		CenterScreen.Reserve(Boxes);
		CenterDistance.Reserve(Boxes);
	}
	DrawOrder.Reserve(Boxes);
}

int32 FScenoPreviewBatch::AddBox(const FVector& Position, const FRotator& Rotation,
	double WidthCm, double DepthCm, double HeightCm, double FallbackSizeCm)
{
	const double Fallback = FallbackSizeCm > 0.0 ? FallbackSizeCm : 20.0;
	const double Width = SanitizeDimension(WidthCm, Fallback);
	const double Depth = SanitizeDimension(DepthCm, Width);
	const double Height = SanitizeDimension(HeightCm, FMath::Max(Width * 1.25, 10.0));
	const double HalfWidth = Width * 0.5;
	const double HalfDepth = Depth * 0.5;
	const double HalfHeight = Height * 0.5;

	// Memes coins que `ScenoPreview::MakeBox`, sur la pile : aucune boite temporaire.
	const FVector LocalCorners[ScenoPreview::BoxCornerCount] =
	{
		FVector(-HalfWidth, -HalfDepth, -HalfHeight),
		FVector(HalfWidth, -HalfDepth, -HalfHeight),
		FVector(HalfWidth, HalfDepth, -HalfHeight),
		FVector(-HalfWidth, HalfDepth, -HalfHeight),
		FVector(-HalfWidth, -HalfDepth, HalfHeight),
		FVector(HalfWidth, -HalfDepth, HalfHeight),
		FVector(HalfWidth, HalfDepth, HalfHeight),
		FVector(-HalfWidth, HalfDepth, HalfHeight)
	};

	const int32 BoxIndex = BoxCount++;
	const int32 FirstCorner = CornerScreen.AddUninitialized(ScenoPreview::BoxCornerCount);
	CornerDepth.AddUninitialized(ScenoPreview::BoxCornerCount);
	CenterScreen.Add(FVector2D::ZeroVector);
	CenterDistance.Add(0.0);

	int32 Visible = 0;
	FVector2D Sum = FVector2D::ZeroVector;
	for (int32 Corner = 0; Corner < ScenoPreview::BoxCornerCount; ++Corner)
	{
		const FVector World = Position + Rotation.RotateVector(LocalCorners[Corner])
			+ FVector(0.0, 0.0, HalfHeight);
		FVector2D Screen;
		double CornerDepthValue = 0.0;
		const bool bVisible = Projector.Project(World, Screen, CornerDepthValue)
			&& CornerDepthValue > ScenoViewport::NearClipCm;
		CornerScreen[FirstCorner + Corner] = bVisible ? Screen : FVector2D::ZeroVector;
		CornerDepth[FirstCorner + Corner] = bVisible ? CornerDepthValue : 0.0;
		if (bVisible)
		{
			Sum += Screen;
			++Visible;
		}
	}

	if (Visible == 0)
	{
		return INDEX_NONE;
	}

	const FVector Center = Position + FVector(0.0, 0.0, HalfHeight);
	CenterScreen[BoxIndex] = Sum / static_cast<double>(Visible);
	CenterDistance[BoxIndex] = (Center - CameraLocation).Size();
	DrawOrder.Add(BoxIndex);
	return BoxIndex;
}

void FScenoPreviewBatch::End()
{
	DrawOrder.Sort([this](const int32 A, const int32 B)
	{
		const double DistanceA = CenterDistance.IsValidIndex(A) ? CenterDistance[A] : 0.0;
		const double DistanceB = CenterDistance.IsValidIndex(B) ? CenterDistance[B] : 0.0;
		if (DistanceA != DistanceB)
		{
			return DistanceA > DistanceB;
		}
		return A < B;
	});
}

double ScenoPreview::SuggestFocusDistance(const FScenoPreviewBox& Box)
{
	const double Largest = FMath::Max3(Box.WidthCm, Box.DepthCm, Box.HeightCm);
	return FMath::Clamp(Largest * 8.0, 200.0, 3000.0);
}
