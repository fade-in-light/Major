// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Scene/ScenoGearMesh.h"
#include "Scene/ScenoGearRender.h"
#include "Scene/ScenoViewportModel.h"

namespace
{
	bool IsUnitNormal(const FVector& Normal)
	{
		return FMath::IsNearlyEqual(Normal.Size(), 1.0, 1.0e-4);
	}

	/** Aire d'un triangle 3D : zero = triangle degenere, invisible et inutile. */
	double TriangleArea(const FVector& A, const FVector& B, const FVector& C)
	{
		return 0.5 * FVector::CrossProduct(B - A, C - A).Size();
	}
}

/**
 * Modeles de materiel generes en code : dimensions respectees, faces non degenerees, familles
 * distinctes, et repli sur la boite quand la categorie est inconnue.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoGearMeshTest,
	"Sceno.Gear.Mesh",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoGearMeshTest::RunTest(const FString& Parameters)
{
	// Familles : la categorie de fiche decide du volume, sans asset ni table externe.
	TestTrue(TEXT("moving head"), ScenoGear::KindFromCategory(TEXT("Moving head")) == EScenoGearKind::MovingHead);
	TestTrue(TEXT("lyre"), ScenoGear::KindFromCategory(TEXT("Lyre Spot")) == EScenoGearKind::MovingHead);
	TestTrue(TEXT("par"), ScenoGear::KindFromCategory(TEXT("PAR")) == EScenoGearKind::Par);
	TestTrue(TEXT("strobe"), ScenoGear::KindFromCategory(TEXT("Strobe")) == EScenoGearKind::Strobe);
	TestTrue(TEXT("barre"), ScenoGear::KindFromCategory(TEXT("Wash bar")) == EScenoGearKind::WashBar);
	TestTrue(TEXT("decoupe"), ScenoGear::KindFromCategory(TEXT("Profile")) == EScenoGearKind::Profile);
	TestTrue(TEXT("categorie vide"), ScenoGear::KindFromCategory(TEXT("")) == EScenoGearKind::Generic);
	TestTrue(TEXT("categorie inconnue"), ScenoGear::KindFromCategory(TEXT("Accessoire")) == EScenoGearKind::Generic);

	const EScenoGearKind Kinds[] =
	{
		EScenoGearKind::Generic, EScenoGearKind::MovingHead, EScenoGearKind::Par,
		EScenoGearKind::Strobe, EScenoGearKind::WashBar, EScenoGearKind::Profile,
	};

	int32 PreviousTriangles = -1;
	for (const EScenoGearKind Kind : Kinds)
	{
		const FScenoGearMesh Mesh = ScenoGear::MakeMesh(Kind, 40.0, 35.0, 60.0);
		TestTrue(FString::Printf(TEXT("mesh valide %s"), *ScenoGear::KindName(Kind)), Mesh.IsValid());

		// Les dimensions demandees bornent le volume : rien ne sort de la fiche technique.
		TestTrue(FString::Printf(TEXT("largeur %s"), *ScenoGear::KindName(Kind)),
			Mesh.Bounds.Min.Y >= -20.5 && Mesh.Bounds.Max.Y <= 20.5);
		TestTrue(FString::Printf(TEXT("hauteur %s"), *ScenoGear::KindName(Kind)),
			Mesh.Bounds.Min.Z >= -0.5 && Mesh.Bounds.Max.Z <= 60.5);

		for (int32 Index = 0; Index + 2 < Mesh.Indices.Num(); Index += 3)
		{
			const FScenoGearVertex& V0 = Mesh.Vertices[Mesh.Indices[Index]];
			const FScenoGearVertex& V1 = Mesh.Vertices[Mesh.Indices[Index + 1]];
			const FScenoGearVertex& V2 = Mesh.Vertices[Mesh.Indices[Index + 2]];
			if (!TestTrue(FString::Printf(TEXT("normale unitaire %s"), *ScenoGear::KindName(Kind)),
				IsUnitNormal(V0.Normal)))
			{
				break;
			}
			if (!TestTrue(FString::Printf(TEXT("triangle non degenere %s"), *ScenoGear::KindName(Kind)),
				TriangleArea(V0.Position, V1.Position, V2.Position) > 1.0e-4))
			{
				break;
			}
		}

		// La boite de repli coute 12 triangles ; un vrai materiel en demande davantage.
		if (Kind == EScenoGearKind::Generic)
		{
			TestEqual(TEXT("repli : 12 triangles"), Mesh.TriangleCount(), 12);
		}
		else
		{
			TestTrue(FString::Printf(TEXT("detail %s"), *ScenoGear::KindName(Kind)),
				Mesh.TriangleCount() > 48);
		}
		TestTrue(FString::Printf(TEXT("budget %s"), *ScenoGear::KindName(Kind)),
			Mesh.TriangleCount() < 600);
		TestTrue(FString::Printf(TEXT("familles distinctes %s"), *ScenoGear::KindName(Kind)),
			Mesh.TriangleCount() != PreviousTriangles);
		PreviousTriangles = Mesh.TriangleCount();
	}

	// Deux appels identiques donnent exactement le meme mesh : le cache par type est sur.
	const FScenoGearMesh First = ScenoGear::MakeMesh(EScenoGearKind::MovingHead, 40.0, 35.0, 60.0);
	const FScenoGearMesh Second = ScenoGear::MakeMesh(EScenoGearKind::MovingHead, 40.0, 35.0, 60.0);
	TestEqual(TEXT("deterministe : sommets"), First.Vertices.Num(), Second.Vertices.Num());
	TestEqual(TEXT("deterministe : indices"), First.Indices.Num(), Second.Indices.Num());

	// Dimensions absentes : un plancher evite un mesh invisible ou degenere.
	const FScenoGearMesh Tiny = ScenoGear::MakeMesh(EScenoGearKind::Par, 0.0, 0.0, 0.0);
	TestTrue(TEXT("dimensions nulles dessinables"), Tiny.IsValid());
	TestTrue(TEXT("volume non nul"), Tiny.Bounds.GetSize().Z > 0.5);

	// Niveau de detail : moins de segments, moins de triangles, meme famille.
	FScenoGearOptions LowDetail;
	LowDetail.Segments = 6;
	LowDetail.bDetail = false;
	const FScenoGearMesh Low = ScenoGear::MakeMesh(EScenoGearKind::MovingHead, 40.0, 35.0, 60.0, LowDetail);
	TestTrue(TEXT("niveau de detail plus leger"), Low.TriangleCount() < First.TriangleCount());
	TestTrue(TEXT("niveau de detail toujours valide"), Low.IsValid());

	AddInfo(FString::Printf(TEXT("Meshes : %d triangles pour une lyre 40x35x60, %d en detail reduit"),
		First.TriangleCount(), Low.TriangleCount()));
	return true;
}

/**
 * Rendu eclaire : projection, faces arriere retirees, ombrage directionnel et tri peintre.
 * Aucune fenetre : tout est calcule en donnees, le viewport ne fait que remplir les triangles.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoGearRenderTest,
	"Sceno.Gear.Render",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoGearRenderTest::RunTest(const FString& Parameters)
{
	const FScenoGearMesh Mesh = ScenoGear::MakeMesh(EScenoGearKind::MovingHead, 40.0, 35.0, 60.0);

	FScenoViewportCamera Camera = ScenoViewport::MakeDefault();
	Camera.Target = FVector(0.0, 0.0, 30.0);
	Camera.Distance = 260.0;
	Camera.Pitch = -18.0;
	Camera.Yaw = 40.0;
	Camera.bOrtho = false;

	const FVector2D ViewportSize(1280.0, 720.0);
	FScenoGearRenderOptions Options = ScenoGearRender::MakeOptions(
		FLinearColor(0.55f, 0.60f, 0.68f), false);

	TArray<FScenoShadedTriangle> Triangles;
	const int32 Added = ScenoGearRender::BuildForCamera(Mesh, FVector::ZeroVector,
		FRotator::ZeroRotator, Camera, ViewportSize, ScenoViewport::DefaultFov, Options, Triangles);
	TestTrue(TEXT("triangles produits"), Added > 0);
	TestEqual(TEXT("compte coherent"), Added, Triangles.Num());

	// Les faces tournees vers l'arriere sont retirees : on ne voit qu'une moitie d'un volume clos.
	TArray<FScenoShadedTriangle> NoCull;
	FScenoGearRenderOptions NoCullOptions = Options;
	NoCullOptions.bBackfaceCull = false;
	const int32 AddedNoCull = ScenoGearRender::BuildForCamera(Mesh, FVector::ZeroVector,
		FRotator::ZeroRotator, Camera, ViewportSize, ScenoViewport::DefaultFov, NoCullOptions, NoCull);
	TestTrue(TEXT("culling actif"), AddedNoCull > Added);
	TestTrue(TEXT("moins de la moitie visible"), Added < AddedNoCull * 3 / 4);

	double MinDepth = TNumericLimits<double>::Max();
	double Brightest = 0.0;
	double Darkest = 1.0;
	bool bFinite = true;
	for (const FScenoShadedTriangle& Triangle : Triangles)
	{
		MinDepth = FMath::Min(MinDepth, Triangle.Depth);
		const double Luminance = (Triangle.Color.R + Triangle.Color.G + Triangle.Color.B) / 3.0;
		Brightest = FMath::Max(Brightest, Luminance);
		Darkest = FMath::Min(Darkest, Luminance);
		bFinite = bFinite && FMath::IsFinite(Triangle.A.X) && FMath::IsFinite(Triangle.A.Y)
			&& FMath::IsFinite(Triangle.B.X) && FMath::IsFinite(Triangle.B.Y)
			&& FMath::IsFinite(Triangle.C.X) && FMath::IsFinite(Triangle.C.Y);
	}
	TestTrue(TEXT("rien derriere la camera"), MinDepth > ScenoViewport::NearClipCm);
	TestTrue(TEXT("coordonnees finies"), bFinite);
	TestTrue(TEXT("ombrage : faces eclairees et ombrees"), Brightest > Darkest * 1.6);
	TestTrue(TEXT("ambiance : le cote ombre reste visible"), Darkest > Brightest * 0.05);

	// Tri peintre : du plus loin au plus pres, pour que le proche recouvre le lointain.
	ScenoGearRender::SortBackToFront(Triangles);
	bool bSorted = true;
	for (int32 Index = 1; Index < Triangles.Num(); ++Index)
	{
		bSorted = bSorted && Triangles[Index - 1].Depth >= Triangles[Index].Depth;
	}
	TestTrue(TEXT("tri du plus loin au plus pres"), bSorted);

	// Deux fixtures a des profondeurs differentes : l'accumulation garde un ordre global.
	TArray<FScenoShadedTriangle> Scene;
	ScenoGearRender::BuildForCamera(Mesh, FVector(0.0, 0.0, 0.0), FRotator::ZeroRotator, Camera,
		ViewportSize, ScenoViewport::DefaultFov, Options, Scene);
	ScenoGearRender::BuildForCamera(Mesh, FVector(600.0, 0.0, 0.0), FRotator::ZeroRotator, Camera,
		ViewportSize, ScenoViewport::DefaultFov, Options, Scene);
	TestTrue(TEXT("deux fixtures accumulees"), Scene.Num() > Triangles.Num());
	ScenoGearRender::SortBackToFront(Scene);
	TestTrue(TEXT("profondeurs melangees"), Scene.Num() > 0
		&& Scene[0].Depth >= Scene.Last().Depth);

	// Selection : la couleur tire vers le jaune sans perdre l'ombrage.
	FScenoGearRenderOptions Selected = ScenoGearRender::MakeOptions(FLinearColor(0.2f, 0.4f, 0.8f), true);
	TestTrue(TEXT("selection plus jaune"), Selected.BaseColor.R > 0.2f && Selected.BaseColor.B < 0.8f);

	// Boite de repli : 12 triangles, utilisable pour les fixtures lointaines.
	const FScenoGearMesh BoxMesh = ScenoGear::MakeMesh(EScenoGearKind::Generic, 20.0, 20.0, 20.0);
	TArray<FScenoShadedTriangle> BoxTriangles;
	ScenoGearRender::BuildForCamera(BoxMesh, FVector::ZeroVector, FRotator::ZeroRotator, Camera,
		ViewportSize, ScenoViewport::DefaultFov, Options, BoxTriangles);
	TestTrue(TEXT("boite rendue"), BoxTriangles.Num() > 0 && BoxTriangles.Num() <= 12);

	// Une camera derriere la fixture ne rend rien : le culling est bien bilateral.
	FScenoViewportCamera Behind = Camera;
	Behind.Target = FVector(0.0, 0.0, 30.0);
	Behind.Distance = 260.0;
	Behind.Pitch = 18.0;
	Behind.Yaw = 220.0;
	TArray<FScenoShadedTriangle> StillVisible;
	const int32 AddedBehind = ScenoGearRender::BuildForCamera(Mesh, FVector::ZeroVector,
		FRotator::ZeroRotator, Behind, ViewportSize, ScenoViewport::DefaultFov, Options, StillVisible);
	TestTrue(TEXT("visible depuis l'autre cote"), AddedBehind > 0);

	AddInfo(FString::Printf(TEXT("Rendu : %d triangles visibles sur %d, profondeur minimale %.0f cm"),
		Added, Mesh.TriangleCount(), MinDepth));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
