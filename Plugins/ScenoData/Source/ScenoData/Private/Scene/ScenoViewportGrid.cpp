// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoViewportGrid.h"

#include "Scene/ScenoViewportModel.h"

namespace
{
	constexpr uint8 GridAxisNone = 0;
	constexpr uint8 GridAxisX = 1;
	constexpr uint8 GridAxisY = 2;

	/** Projette et ajoute un segment ; une extremite derriere la camera le fait disparaitre. */
	void AddGridSegment(FScenoGrid& Grid, const FScenoViewportCamera& Camera,
		const FVector2D& Size, double Fov, const FVector& From, const FVector& To, uint8 Axis)
	{
		FVector2D Start;
		FVector2D End;
		double StartDepth = 0.0;
		double EndDepth = 0.0;

		if (!ScenoViewport::ProjectToScreen(Camera, From, Size, Fov, Start, StartDepth)
			|| !ScenoViewport::ProjectToScreen(Camera, To, Size, Fov, End, EndDepth))
		{
			return;
		}

		FScenoGridSegment Segment;
		Segment.Start = Start;
		Segment.End = End;
		Segment.Axis = Axis;
		Grid.Segments.Add(Segment);
		if (Axis != GridAxisNone)
		{
			++Grid.AxisCount;
		}
	}
}

void ScenoViewport::FScenoScreenProjector::Init(const FScenoViewportCamera& Camera,
	const FVector2D& InViewportSize, double Fov)
{
	ViewportSize = InViewportSize;
	bOrtho = Camera.bOrtho;
	FocalPixels = 0.0;
	PixelsPerCm = 0.0;
	bValid = ViewportSize.X > 0.0 && ViewportSize.Y > 0.0;

	if (!bValid)
	{
		return;
	}

	View = ScenoViewport::ViewMatrix(Camera);
	if (bOrtho)
	{
		PixelsPerCm = Camera.OrthoWidth > 0.0 ? ViewportSize.X / Camera.OrthoWidth : 0.0;
		bValid = PixelsPerCm > 0.0;
		return;
	}

	FocalPixels = (ViewportSize.Y * 0.5) / FMath::Tan(FMath::DegreesToRadians(Fov * 0.5));
}

bool ScenoViewport::FScenoScreenProjector::Project(const FVector& World, FVector2D& OutScreen,
	double& OutDepth) const
{
	OutScreen = FVector2D::ZeroVector;
	OutDepth = 0.0;

	if (!bValid)
	{
		return false;
	}

	// Espace camera : X devant, Y a droite, Z en haut (convention des rotations du moteur).
	const FVector InView = View.TransformPosition(World);
	if (InView.X <= NearClipCm)
	{
		return false;
	}
	OutDepth = InView.X;

	if (bOrtho)
	{
		OutScreen = FVector2D(
			ViewportSize.X * 0.5 + InView.Y * PixelsPerCm,
			ViewportSize.Y * 0.5 - InView.Z * PixelsPerCm);
		return true;
	}

	OutScreen = FVector2D(
		ViewportSize.X * 0.5 + InView.Y * FocalPixels / InView.X,
		ViewportSize.Y * 0.5 - InView.Z * FocalPixels / InView.X);
	return true;
}

bool ScenoViewport::ProjectToScreen(const FScenoViewportCamera& Camera, const FVector& World,
	const FVector2D& ViewportSize, double Fov, FVector2D& OutScreen, double& OutDepth)
{
	// Meme resultat que le projecteur precalcule, pour un seul point.
	FScenoScreenProjector Projector;
	Projector.Init(Camera, ViewportSize, Fov);
	return Projector.Project(World, OutScreen, OutDepth);
}

FScenoGrid ScenoViewport::BuildGrid(const FScenoViewportCamera& Camera,
	const FVector2D& ViewportSize, double Fov, int32 HalfLines, double StepOverrideCm)
{
	FScenoGrid Grid;
	Grid.StepCm = StepOverrideCm > 0.0 ? StepOverrideCm : GridStepCm(Camera.Distance);

	// Un pas de 10 cm vu de 12 m ne fait que quelques pixels : les lignes se chevauchent et la
	// grille devient une moire. On monte d'un cran (10 cm -> 1 m -> 10 m) tant que le pas ne
	// couvre pas 8 px a la distance de la cible. Un pas impose par l'utilisateur n'est pas
	// reajuste : la grille et le snap doivent rester sur la meme valeur.
	if (StepOverrideCm <= 0.0 && ViewportSize.X > 0.0 && ViewportSize.Y > 0.0)
	{
		const double PixelsPerCm = Camera.bOrtho
			? ViewportSize.X / FMath::Max(Camera.OrthoWidth, 1.0)
			: ViewportSize.Y / (2.0 * FMath::Max(Camera.Distance, 1.0)
				* FMath::Tan(FMath::DegreesToRadians(Fov * 0.5)));
		while (Grid.StepCm * PixelsPerCm < 8.0 && Grid.StepCm < 1000.0)
		{
			Grid.StepCm *= 10.0;
		}
	}

	int32 Lines = HalfLines;
	if (Lines == 0 && ViewportSize.X > 0.0 && ViewportSize.Y > 0.0)
	{
		// Hauteur du monde visible : en orthographique elle vient de la largeur couverte, en
		// perspective de la distance et du champ de vision. La grille s'y ajuste pour couvrir
		// l'ecran au lieu de tenir dans un mouchoir autour de la cible.
		const double HalfHeightCm = Camera.bOrtho
			? Camera.OrthoWidth * (ViewportSize.Y / ViewportSize.X) * 0.5
			: Camera.Distance * FMath::Tan(FMath::DegreesToRadians(Fov * 0.5));
		Lines = FMath::Clamp(FMath::CeilToInt(HalfHeightCm / Grid.StepCm),
			MinAutoHalfLines, MaxAutoHalfLines);
	}

	Grid.ExtentCm = Grid.StepCm * FMath::Max(Lines, 0);
	Grid.LineCount = Lines > 0 ? 2 * (2 * Lines + 1) : 0;

	if (Lines <= 0 || ViewportSize.X <= 0.0 || ViewportSize.Y <= 0.0)
	{
		return Grid;
	}

	// Grille posee au sol et centree sur ce qu'on regarde : en vue de dessus elle remplit
	// l'ecran, en perspective elle reste autour du sujet au lieu de partir a l'infini.
	const double CenterX = Camera.Target.X;
	const double CenterY = Camera.Target.Y;
	const double Extent = Grid.ExtentCm;

	for (int32 Index = -Lines; Index <= Lines; ++Index)
	{
		const double Offset = Index * Grid.StepCm;

		const double LineY = CenterY + Offset;
		AddGridSegment(Grid, Camera, ViewportSize, Fov,
			FVector(CenterX - Extent, LineY, 0.0), FVector(CenterX + Extent, LineY, 0.0),
			FMath::IsNearlyZero(LineY) ? GridAxisX : GridAxisNone);

		const double LineX = CenterX + Offset;
		AddGridSegment(Grid, Camera, ViewportSize, Fov,
			FVector(LineX, CenterY - Extent, 0.0), FVector(LineX, CenterY + Extent, 0.0),
			FMath::IsNearlyZero(LineX) ? GridAxisY : GridAxisNone);
	}

	return Grid;
}
