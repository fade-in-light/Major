// Copyright Epic Games, Inc. All Rights Reserved.

#include "Photo/ScenoLuxSurfaceActor.h"

#include "Components/StaticMeshComponent.h"
#include "DrawDebugHelpers.h"
#include "Engine/StaticMesh.h"
#include "ScenoUnits.h"
#include "UObject/ConstructorHelpers.h"

AScenoLuxSurfaceActor::AScenoLuxSurfaceActor()
{
	PrimaryActorTick.bCanEverTick = false;

	Plane = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("LuxSurface"));
	RootComponent = Plane;
	Plane->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Plane->SetCastShadow(false);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneAsset(
		TEXT("/Engine/BasicShapes/Plane.Plane"));
	if (PlaneAsset.Succeeded())
	{
		Plane->SetStaticMesh(PlaneAsset.Object);
	}
}

void AScenoLuxSurfaceActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	RefreshPlane();
}

void AScenoLuxSurfaceActor::ConfigureGrid(const FVector& OriginCm, const FVector& AxisXCm,
	const FVector& AxisYCm, int32 CountX, int32 CountY, float SpacingCm)
{
	Grid.OriginCm = OriginCm;
	Grid.AxisXCm = AxisXCm.GetSafeNormal();
	Grid.AxisYCm = AxisYCm.GetSafeNormal();
	if (Grid.AxisXCm.IsNearlyZero())
	{
		Grid.AxisXCm = FVector::ForwardVector;
	}
	if (Grid.AxisYCm.IsNearlyZero())
	{
		Grid.AxisYCm = FVector::RightVector;
	}
	Grid.ResetSamples(CountX, CountY, SpacingCm);
	RefreshPlane();
}

bool AScenoLuxSurfaceActor::ComputeFromSources(const TArray<FScenoPhotoSource>& Sources,
	float MaintenanceFactor, FString& OutError)
{
	if (Grid.CountX < 1 || Grid.CountY < 1)
	{
		OutError = TEXT("surface : grille non configuree");
		return false;
	}

	Grid.MaintenanceFactor = FMath::Max(0.f, MaintenanceFactor);
	FScenoPhotoOcclusionDelegate NoOcclusion;
	if (!FScenoLuxMapper::Map(Sources, Grid, NoOcclusion, OutError))
	{
		return false;
	}

	const FVector Center = Grid.OriginCm
		+ Grid.AxisXCm.GetSafeNormal() * (Grid.CountX - 1) * 0.5f * Grid.SpacingCm
		+ Grid.AxisYCm.GetSafeNormal() * (Grid.CountY - 1) * 0.5f * Grid.SpacingCm;
	Panel = FScenoLuxMapper::BuildPanel(Grid, Sources, Panel.SelectedSourceId, Center);
	RefreshPlane();
	if (bDrawFalseColor)
	{
		DrawFalseColor(30.f);
	}
	return true;
}

FScenoLuxStats AScenoLuxSurfaceActor::GetStats(const FVector& PointCm) const
{
	return FScenoLuxMapper::ComputeStats(Grid, PointCm);
}

bool AScenoLuxSurfaceActor::ExportCsv(const FString& FilePath, FString& OutError) const
{
	return FScenoLuxMapper::WriteCsvFile(FilePath, Grid, Panel, OutError);
}

void AScenoLuxSurfaceActor::DrawFalseColor(float DurationSeconds) const
{
	if (Grid.Lux.Num() == 0 || DurationSeconds <= 0.f || GetWorld() == nullptr)
	{
		return;
	}

	const FVector Normal = FVector::CrossProduct(
		Grid.AxisXCm.GetSafeNormal(), Grid.AxisYCm.GetSafeNormal()).GetSafeNormal();
	const float MaxLux = FMath::Max(Panel.Stats.MaxLux, 1.f);
	for (int32 Y = 0; Y < Grid.CountY; ++Y)
	{
		for (int32 X = 0; X < Grid.CountX; ++X)
		{
			const FVector Point = Grid.SamplePositionCm(X, Y) + Normal * 0.5f;
			DrawDebugPoint(GetWorld(), Point, 4.f,
				FScenoLuxMapper::FalseColor(Grid.SampleLux(X, Y), MaxLux).ToFColor(true), false,
				DurationSeconds);
		}
	}
}

void AScenoLuxSurfaceActor::RefreshPlane()
{
	if (Plane == nullptr || Grid.CountX < 1 || Grid.CountY < 1)
	{
		return;
	}

	FVector AxisX = Grid.AxisXCm.GetSafeNormal();
	FVector AxisY = Grid.AxisYCm.GetSafeNormal();
	if (AxisX.IsNearlyZero()) { AxisX = FVector::ForwardVector; }
	if (AxisY.IsNearlyZero()) { AxisY = FVector::RightVector; }
	if (FMath::Abs(FVector::DotProduct(AxisX, AxisY)) > 0.999f)
	{
		AxisY = FVector::CrossProduct(FVector::CrossProduct(AxisX, FVector::UpVector), AxisX).GetSafeNormal();
	}
	const FVector AxisZ = FVector::CrossProduct(AxisX, AxisY).GetSafeNormal();

	const float WidthCm = (Grid.CountX - 1) * Grid.SpacingCm;
	const float HeightCm = (Grid.CountY - 1) * Grid.SpacingCm;
	const FVector Center = Grid.OriginCm + AxisX * (WidthCm * 0.5f) + AxisY * (HeightCm * 0.5f);

	const FRotator Rotation = FRotationMatrix::MakeFromXZ(AxisX, AxisZ).Rotator();
	SetActorLocationAndRotation(Center, Rotation);
	// L'echelle du plan se deduit de sa taille metier (m) : le mesh fait 1 m.
	Plane->SetWorldScale3D(FVector(
		ScenoUnits::FromUe(FMath::Max(WidthCm, 1.f)),
		ScenoUnits::FromUe(FMath::Max(HeightCm, 1.f)),
		1.f));
}
