// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoGearRender.h"

FScenoGearRenderOptions ScenoGearRender::MakeOptions(const FLinearColor& BaseColor,
	bool bHighlighted)
{
	// Le canvas eclaircit les couleurs lineaires a l'affichage : une base a pleine
	// luminosite donnait un materiel blanc. On l'assombrit pour retrouver un gris acier.
	const float Gain = 0.60f;
	FScenoGearRenderOptions Options;
	Options.BaseColor = bHighlighted
		? FLinearColor(
			FMath::Lerp(BaseColor.R * Gain, 1.0f, 0.45f),
			FMath::Lerp(BaseColor.G * Gain, 0.92f, 0.45f),
			FMath::Lerp(BaseColor.B * Gain, 0.20f, 0.45f),
			1.0f)
		: FLinearColor(BaseColor.R * Gain, BaseColor.G * Gain, BaseColor.B * Gain, 1.0f);
	Options.bHighlighted = bHighlighted;
	return Options;
}

int32 ScenoGearRender::Build(const FScenoGearMesh& Mesh, const FVector& Position,
	const FRotator& Rotation, const ScenoViewport::FScenoScreenProjector& Projector,
	const FScenoGearRenderOptions& Options, TArray<FScenoShadedTriangle>& OutTriangles)
{
	if (!Mesh.IsValid() || !Projector.bValid)
	{
		return 0;
	}

	const FQuat RotationQuat(Rotation);
	const FVector CameraOrigin = Projector.View.InverseTransformPosition(FVector::ZeroVector);
	const FVector LightDirection = Options.LightDirection.GetSafeNormal();
	const FLinearColor Base = Options.BaseColor;
	const double Ambient = FMath::Clamp(Options.Ambient, 0.0, 1.0);

	int32 Added = 0;
	for (int32 Index = 0; Index + 2 < Mesh.Indices.Num(); Index += 3)
	{
		const FScenoGearVertex& V0 = Mesh.Vertices[Mesh.Indices[Index]];
		const FScenoGearVertex& V1 = Mesh.Vertices[Mesh.Indices[Index + 1]];
		const FScenoGearVertex& V2 = Mesh.Vertices[Mesh.Indices[Index + 2]];

		const FVector World0 = RotationQuat.RotateVector(V0.Position) + Position;
		const FVector World1 = RotationQuat.RotateVector(V1.Position) + Position;
		const FVector World2 = RotationQuat.RotateVector(V2.Position) + Position;
		const FVector Normal = RotationQuat.RotateVector(V0.Normal).GetSafeNormal();

		const FVector Centroid = (World0 + World1 + World2) / 3.0;
		if (Options.bBackfaceCull && FVector::DotProduct(Normal, Centroid - CameraOrigin) > 0.0)
		{
			continue;
		}

		FVector2D Screen0;
		FVector2D Screen1;
		FVector2D Screen2;
		double Depth0 = 0.0;
		double Depth1 = 0.0;
		double Depth2 = 0.0;
		if (!Projector.Project(World0, Screen0, Depth0)
			|| !Projector.Project(World1, Screen1, Depth1)
			|| !Projector.Project(World2, Screen2, Depth2))
		{
			continue;
		}
		if (Depth0 <= ScenoViewport::NearClipCm || Depth1 <= ScenoViewport::NearClipCm
			|| Depth2 <= ScenoViewport::NearClipCm)
		{
			continue;
		}
		if (!FMath::IsFinite(Screen0.X) || !FMath::IsFinite(Screen0.Y)
			|| !FMath::IsFinite(Screen1.X) || !FMath::IsFinite(Screen1.Y)
			|| !FMath::IsFinite(Screen2.X) || !FMath::IsFinite(Screen2.Y))
		{
			continue;
		}

		// Un triangle plus petit qu'un demi-pixel ne se voit pas : il ne coute rien a jeter.
		const double Area = 0.5 * ((Screen1.X - Screen0.X) * (Screen2.Y - Screen0.Y)
			- (Screen2.X - Screen0.X) * (Screen1.Y - Screen0.Y));
		if (FMath::Abs(Area) < 0.5)
		{
			continue;
		}

		const double Diffuse = FMath::Max(0.0, FVector::DotProduct(Normal, LightDirection));
		const double Luminance = Ambient + (1.0 - Ambient) * Diffuse;

		// Le canvas convertit la couleur lineaire en sRGB a l'affichage : sans cette conversion
		// inverse, un gris moyen devenait un blanc (materiel delave, ombrage illisible).
		auto ToLinear = [](double Value)
		{
			return static_cast<float>(FMath::Pow(FMath::Clamp(Value, 0.0, 1.0), 2.2));
		};

		FScenoShadedTriangle& Triangle = OutTriangles.AddDefaulted_GetRef();
		Triangle.A = Screen0;
		Triangle.B = Screen1;
		Triangle.C = Screen2;
		Triangle.Depth = (Depth0 + Depth1 + Depth2) / 3.0;
		Triangle.Color = FLinearColor(
			ToLinear(Base.R * Luminance),
			ToLinear(Base.G * Luminance),
			ToLinear(Base.B * Luminance),
			1.0f);
		++Added;
	}

	return Added;
}

int32 ScenoGearRender::BuildForCamera(const FScenoGearMesh& Mesh, const FVector& Position,
	const FRotator& Rotation, const FScenoViewportCamera& Camera, const FVector2D& ViewportSize,
	double Fov, const FScenoGearRenderOptions& Options, TArray<FScenoShadedTriangle>& OutTriangles)
{
	ScenoViewport::FScenoScreenProjector Projector;
	Projector.Init(Camera, ViewportSize, Fov > 0.0 ? Fov : ScenoViewport::DefaultFov);
	return Build(Mesh, Position, Rotation, Projector, Options, OutTriangles);
}

void ScenoGearRender::SortBackToFront(TArray<FScenoShadedTriangle>& Triangles)
{
	Triangles.Sort([](const FScenoShadedTriangle& Left, const FScenoShadedTriangle& Right)
	{
		// Tri stable sur la profondeur : deux triangles a la meme distance gardent leur ordre.
		return Left.Depth > Right.Depth;
	});
}
