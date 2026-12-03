// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/PlatformTime.h"
#include "Scene/ScenoPreview3D.h"
#include "Scene/ScenoViewportModel.h"

/**
 * Mesure de cadence CPU du rendu des volumes (T12).
 *
 * Deux chemins sont executes dans le meme processus, sur les memes 300 fixtures :
 *  - le chemin precedent, tel que le client le faisait : une boite et deux tableaux par fixture,
 *    une copie de structure (avec libelle) dans un tableau, puis un tri de ces structures ;
 *  - le lot `FScenoPreviewBatch`, qui garde sa memoire et trie des indices.
 *
 * La comparaison porte donc sur le code, pas sur la machine. Les nombres sont ecrits dans le
 * log d'automatisation et repris dans Docs/Performance.md.
 */
namespace
{
	constexpr int32 PerfBoxCount = 300;
	constexpr double PerfSpacingCm = 200.0;
	constexpr int32 PerfWarmupPasses = 10;
	constexpr int32 PerfMeasuredPasses = 120;
	/** Trois series : on garde la meilleure, le bruit machine ne peut qu'ajouter du temps. */
	constexpr int32 PerfRounds = 3;

	/** Meilleur temps moyen sur plusieurs series (voir `PerfRounds`). */
	template <typename MeasureType>
	double MeasureBestOf(MeasureType&& Measure, int32 Rounds)
	{
		double Best = TNumericLimits<double>::Max();
		for (int32 Round = 0; Round < Rounds; ++Round)
		{
			double Average = 0.0;
			Measure(Average);
			Best = FMath::Min(Best, Average);
		}
		return Best;
	}

	/** Grille de 300 fixtures, comme la scene de demonstration du viewport. */
	void BuildPerfFixtures(TArray<FVector>& OutPositions, TArray<FRotator>& OutRotations,
		TArray<FString>& OutLabels)
	{
		const int32 Columns = FMath::CeilToInt(FMath::Sqrt(static_cast<float>(PerfBoxCount)));
		OutPositions.Reserve(PerfBoxCount);
		OutRotations.Reserve(PerfBoxCount);
		OutLabels.Reserve(PerfBoxCount);
		for (int32 Index = 0; Index < PerfBoxCount; ++Index)
		{
			const int32 Column = Index % Columns;
			const int32 Row = Index / Columns;
			OutPositions.Add(FVector(Column * PerfSpacingCm - 1700.0,
				Row * PerfSpacingCm - 1700.0, 0.0));
			OutRotations.Add(FRotator(0.0, (Index * 7) % 360, 0.0));
			OutLabels.Add(FString::Printf(TEXT("Fixture demo %d"), Index));
		}
	}

	FScenoViewportCamera MakePerfCamera()
	{
		FScenoViewportCamera Camera = ScenoViewport::MakeDefault();
		Camera.Target = FVector::ZeroVector;
		Camera.Yaw = 35.0;
		Camera.Pitch = 25.0;
		Camera.Distance = 8000.0;
		return Camera;
	}

	/** Chemin precedent : une boite et deux tableaux par fixture, tri de structures. */
	int32 MeasurePreviousPath(const FScenoViewportCamera& Camera, const FVector2D& ViewportSize,
		const TArray<FVector>& Positions, const TArray<FRotator>& Rotations,
		const TArray<FString>& Labels, int32 Passes, double& OutAverageMs)
	{
		struct FPreviousItem
		{
			FScenoPreviewProjectedBox Projected;
			FString Label;
			double Distance = 0.0;
		};

		int32 Visible = 0;
		const double Start = FPlatformTime::Seconds();
		for (int32 Pass = 0; Pass < Passes; ++Pass)
		{
			TArray<FPreviousItem> Items;
			Items.Reserve(Positions.Num());
			for (int32 Index = 0; Index < Positions.Num(); ++Index)
			{
				const FScenoPreviewBox Box = ScenoPreview::MakeBox(Positions[Index], Rotations[Index],
					40.0, 30.0, 60.0, 20.0);
				FPreviousItem Item;
				if (!ScenoPreview::ProjectBox(Camera, ViewportSize, ScenoViewport::DefaultFov, Box,
					Item.Projected))
				{
					continue;
				}
				Item.Label = Labels[Index];
				Item.Distance = Item.Projected.CenterDistance;
				Items.Add(MoveTemp(Item));
			}
			Items.Sort([](const FPreviousItem& A, const FPreviousItem& B)
			{
				return A.Distance > B.Distance;
			});
			Visible = Items.Num();
		}
		const double Elapsed = FPlatformTime::Seconds() - Start;
		OutAverageMs = Passes > 0 ? Elapsed * 1000.0 / Passes : 0.0;
		return Visible;
	}

	/** Lot reutilise : aucune allocation apres la premiere image, tri d'indices. */
	int32 MeasureBatchPath(FScenoPreviewBatch& Batch, const FScenoViewportCamera& Camera,
		const FVector2D& ViewportSize, const TArray<FVector>& Positions,
		const TArray<FRotator>& Rotations, int32 Passes, double& OutAverageMs)
	{
		int32 Visible = 0;
		const double Start = FPlatformTime::Seconds();
		for (int32 Pass = 0; Pass < Passes; ++Pass)
		{
			Batch.Begin(Camera, ViewportSize, ScenoViewport::DefaultFov, Positions.Num());
			for (int32 Index = 0; Index < Positions.Num(); ++Index)
			{
				Batch.AddBox(Positions[Index], Rotations[Index], 40.0, 30.0, 60.0, 20.0);
			}
			Batch.End();
			Visible = Batch.DrawOrder.Num();
		}
		const double Elapsed = FPlatformTime::Seconds() - Start;
		OutAverageMs = Passes > 0 ? Elapsed * 1000.0 / Passes : 0.0;
		return Visible;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoPerfVolumesTest, "Sceno.Perf.ViewportVolumes",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoPerfVolumesTest::RunTest(const FString& Parameters)
{
	TArray<FVector> Positions;
	TArray<FRotator> Rotations;
	TArray<FString> Labels;
	BuildPerfFixtures(Positions, Rotations, Labels);

	const FScenoViewportCamera Camera = MakePerfCamera();
	const FVector2D ViewportSize(1280.0, 720.0);

	FScenoPreviewBatch Batch;

	// --- Parite : le lot doit projeter exactement comme le chemin precedent ----
	const FScenoPreviewBox ReferenceBox = ScenoPreview::MakeBox(Positions[0], Rotations[0],
		40.0, 30.0, 60.0, 20.0);
	FScenoPreviewProjectedBox ReferenceProjected;
	TestTrue(TEXT("boite de reference projetee"),
		ScenoPreview::ProjectBox(Camera, ViewportSize, ScenoViewport::DefaultFov, ReferenceBox,
			ReferenceProjected));

	Batch.Begin(Camera, ViewportSize, ScenoViewport::DefaultFov, Positions.Num());
	for (int32 Index = 0; Index < Positions.Num(); ++Index)
	{
		Batch.AddBox(Positions[Index], Rotations[Index], 40.0, 30.0, 60.0, 20.0);
	}
	Batch.End();

	double MaxCornerError = 0.0;
	for (int32 Corner = 0; Corner < ScenoPreview::BoxCornerCount; ++Corner)
	{
		MaxCornerError = FMath::Max(MaxCornerError,
			FVector2D::Distance(Batch.CornerScreen[Corner], ReferenceProjected.Corners[Corner]));
	}
	TestTrue(TEXT("coins identiques a ProjectBox"), MaxCornerError < 1e-6);
	TestTrue(TEXT("centre projete identique"),
		FVector2D::Distance(Batch.CenterScreen[0], ReferenceProjected.CenterScreen) < 1e-6);
	TestEqual(TEXT("distance du centre identique"), Batch.CenterDistance[0],
		ReferenceProjected.CenterDistance, 1e-6);
	TestEqual(TEXT("une entree par fixture ajoutee"), Batch.BoxCount, Positions.Num());

	// Le tri va du plus loin au plus pres.
	bool bSortedFarToNear = true;
	for (int32 Index = 1; Index < Batch.DrawOrder.Num(); ++Index)
	{
		if (Batch.CenterDistance[Batch.DrawOrder[Index - 1]]
			< Batch.CenterDistance[Batch.DrawOrder[Index]])
		{
			bSortedFarToNear = false;
			break;
		}
	}
	TestTrue(TEXT("ordre de dessin du plus loin au plus pres"), bSortedFarToNear);

	// --- Mesure -----------------------------------------------------------
	double PreviousMs = 0.0;
	double BatchMs = 0.0;
	MeasurePreviousPath(Camera, ViewportSize, Positions, Rotations, Labels, PerfWarmupPasses,
		PreviousMs);
	MeasureBatchPath(Batch, Camera, ViewportSize, Positions, Rotations, PerfWarmupPasses, BatchMs);

	// Trois series, meilleure de chacune : un pic machine ne fait pas echouer la comparaison.
	PreviousMs = MeasureBestOf([&](double& Average)
	{
		MeasurePreviousPath(Camera, ViewportSize, Positions, Rotations, Labels,
			PerfMeasuredPasses, Average);
	}, PerfRounds);

	int32 BatchVisible = 0;
	BatchMs = MeasureBestOf([&](double& Average)
	{
		BatchVisible = MeasureBatchPath(Batch, Camera, ViewportSize, Positions, Rotations,
			PerfMeasuredPasses, Average);
	}, PerfRounds);

	double Unused = 0.0;
	const int32 PreviousVisible = MeasurePreviousPath(Camera, ViewportSize, Positions, Rotations,
		Labels, 1, Unused);

	AddInfo(FString::Printf(
		TEXT("300 fixtures, %d visibles : chemin precedent %.4f ms, lot %.4f ms (x%.2f)"),
		BatchVisible, PreviousMs, BatchMs, BatchMs > 0.0 ? PreviousMs / BatchMs : 0.0));

	TestEqual(TEXT("meme nombre de volumes visibles"), BatchVisible, PreviousVisible);
	TestTrue(TEXT("les deux chemins dessinent quelque chose"), BatchVisible > 0);
	TestTrue(TEXT("lot sous le budget de 2 ms pour 300 fixtures"), BatchMs < 2.0);
	// Marge de 25 % : le lot mesure est plus de trois fois plus rapide, mais une machine
	// chargee peut reduire l'ecart ; le seuil ne doit pas dependre du bruit.
	TestTrue(TEXT("lot au moins 25 % plus rapide que le chemin precedent par fixture"),
		BatchMs < PreviousMs * 0.75);

	// La memoire est reutilisee : un second passage ne doit plus rien allouer.
	const int32 CapacityAfterWarmup = Batch.CornerScreen.Max();
	MeasureBatchPath(Batch, Camera, ViewportSize, Positions, Rotations, 5, BatchMs);
	TestEqual(TEXT("capacite conservee entre les images"), Batch.CornerScreen.Max(),
		CapacityAfterWarmup);

	return true;
}

#endif
