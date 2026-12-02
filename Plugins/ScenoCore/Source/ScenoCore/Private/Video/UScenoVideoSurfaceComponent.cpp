// Copyright Epic Games, Inc. All Rights Reserved.

#include "Video/UScenoVideoSurfaceComponent.h"

#include "Engine/Texture2D.h"
#include "Misc/ConfigCacheIni.h"
#include "Tracking/ScenoTrackingLog.h"

namespace
{
	const TCHAR* MappingSection = TEXT("ScenoVideoMapping");

	FLinearColor SampleBilinear(const uint8* Bgra, int32 Width, int32 Height, const FVector2D& UV)
	{
		const double X = FMath::Clamp(UV.X, 0.0, 1.0) * (Width - 1);
		const double Y = FMath::Clamp(UV.Y, 0.0, 1.0) * (Height - 1);
		const int32 X0 = FMath::Clamp(static_cast<int32>(X), 0, Width - 1);
		const int32 Y0 = FMath::Clamp(static_cast<int32>(Y), 0, Height - 1);
		const int32 X1 = FMath::Min(X0 + 1, Width - 1);
		const int32 Y1 = FMath::Min(Y0 + 1, Height - 1);
		const double FX = X - X0;
		const double FY = Y - Y0;

		auto Fetch = [Bgra, Width](int32 PX, int32 PY) -> FLinearColor
		{
			const uint8* Pixel = Bgra + (PY * Width + PX) * 4;
			return FLinearColor(Pixel[2] / 255.f, Pixel[1] / 255.f, Pixel[0] / 255.f, Pixel[3] / 255.f);
		};

		const FLinearColor Top = FMath::Lerp(Fetch(X0, Y0), Fetch(X1, Y0), FX);
		const FLinearColor Bottom = FMath::Lerp(Fetch(X0, Y1), Fetch(X1, Y1), FX);
		return FMath::Lerp(Top, Bottom, FY);
	}
}

UScenoVideoSurfaceComponent::UScenoVideoSurfaceComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UScenoVideoSurfaceComponent::SetCorners(const TArray<FVector>& InCorners)
{
	for (int32 Index = 0; Index < InCorners.Num() && Index < FScenoSurfaceQuad::NumCorners; ++Index)
	{
		Quad.SetCorner(Index, InCorners[Index]);
	}
	RebuildWarpedTexture();
}

TArray<FVector> UScenoVideoSurfaceComponent::GetCorners() const
{
	TArray<FVector> Result;
	Result.Reserve(FScenoSurfaceQuad::NumCorners);
	for (int32 Index = 0; Index < FScenoSurfaceQuad::NumCorners; ++Index)
	{
		Result.Add(Quad.GetCorner(Index));
	}
	return Result;
}

void UScenoVideoSurfaceComponent::SetSourceUVCorner(int32 Index, FVector2D UV)
{
	if (Index >= 0 && Index < FScenoSurfaceQuad::NumCorners)
	{
		SourceCorners[Index] = UV;
		RebuildWarpedTexture();
	}
}

FVector2D UScenoVideoSurfaceComponent::GetSourceUVCorner(int32 Index) const
{
	return (Index >= 0 && Index < FScenoSurfaceQuad::NumCorners) ? SourceCorners[Index] : FVector2D::ZeroVector;
}

void UScenoVideoSurfaceComponent::SetSourceFrame(const uint8* Bgra, int32 InWidth, int32 InHeight)
{
	if (Bgra == nullptr || InWidth <= 0 || InHeight <= 0)
	{
		return;
	}

	SourceWidth = InWidth;
	SourceHeight = InHeight;
	SourceFrame.SetNumUninitialized(InWidth * InHeight * 4, EAllowShrinking::No);
	FMemory::Memcpy(SourceFrame.GetData(), Bgra, SourceFrame.Num());
	RebuildWarpedTexture();
}

void UScenoVideoSurfaceComponent::EnsureTexture()
{
	const int32 Width = FMath::Max(1, SurfaceResolution.X);
	const int32 Height = FMath::Max(1, SurfaceResolution.Y);

	if (WarpedTexture != nullptr && WarpedTexture->GetSizeX() == Width && WarpedTexture->GetSizeY() == Height)
	{
		return;
	}

	WarpedTexture = UTexture2D::CreateTransient(Width, Height, PF_B8G8R8A8);
	if (WarpedTexture != nullptr)
	{
		WarpedTexture->SRGB = true;
		WarpedTexture->NeverStream = true;
		WarpedTexture->Filter = TF_Bilinear;
		WarpedTexture->AddressX = TA_Clamp;
		WarpedTexture->AddressY = TA_Clamp;
		WarpedTexture->UpdateResource();
	}
}

void UScenoVideoSurfaceComponent::RebuildWarpedTexture()
{
	if (SourceWidth <= 0 || SourceHeight <= 0 || SourceFrame.Num() < SourceWidth * SourceHeight * 4)
	{
		return;
	}

	const double StartSeconds = FPlatformTime::Seconds();
	const int32 Width = FMath::Max(1, SurfaceResolution.X);
	const int32 Height = FMath::Max(1, SurfaceResolution.Y);
	const float Weight = FMath::Clamp(BlendWeight, 0.f, 1.f);

	WarpedFrame.SetNumUninitialized(Width * Height * 4, EAllowShrinking::No);

	for (int32 Y = 0; Y < Height; ++Y)
	{
		const double V = (Y + 0.5) / Height;
		uint8* Row = WarpedFrame.GetData() + Y * Width * 4;

		for (int32 X = 0; X < Width; ++X)
		{
			const double U = (X + 0.5) / Width;

			// Deformation : interpolation bilineaire des quatre coins source.
			const FVector2D Top = FMath::Lerp(SourceCorners[0], SourceCorners[1], U);
			const FVector2D Bottom = FMath::Lerp(SourceCorners[3], SourceCorners[2], U);
			const FVector2D SourceUV = FMath::Lerp(Top, Bottom, V);

			FLinearColor Color = SampleBilinear(SourceFrame.GetData(), SourceWidth, SourceHeight, SourceUV);

			float Mask = 1.f;
			if (EdgeFeather > 0.f)
			{
				const double Edge = FMath::Min(FMath::Min(U, 1.0 - U), FMath::Min(V, 1.0 - V));
				Mask = FMath::Clamp(static_cast<float>(Edge / EdgeFeather), 0.f, 1.f);
				Mask = Mask * Mask * (3.f - 2.f * Mask);
			}

			Color = FMath::Lerp(BackgroundColor, Color, Mask * Weight);

			Row[X * 4 + 0] = static_cast<uint8>(FMath::Clamp(Color.B * 255.f, 0.f, 255.f));
			Row[X * 4 + 1] = static_cast<uint8>(FMath::Clamp(Color.G * 255.f, 0.f, 255.f));
			Row[X * 4 + 2] = static_cast<uint8>(FMath::Clamp(Color.R * 255.f, 0.f, 255.f));
			Row[X * 4 + 3] = 255;
		}
	}

	EnsureTexture();
	if (WarpedTexture != nullptr)
	{
		uint8* Upload = static_cast<uint8*>(FMemory::Malloc(WarpedFrame.Num()));
		FMemory::Memcpy(Upload, WarpedFrame.GetData(), WarpedFrame.Num());

		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(
			0, 0, 0, 0, static_cast<uint32>(Width), static_cast<uint32>(Height));

		WarpedTexture->UpdateTextureRegions(0, 1, Region, Width * 4, 4, Upload,
			[](uint8* SrcData, const FUpdateTextureRegion2D* Regions)
			{
				FMemory::Free(SrcData);
				delete Regions;
			});
	}

	LastRebuildMs = static_cast<float>((FPlatformTime::Seconds() - StartSeconds) * 1000.0);
	++RebuildCount;
}

FVector2D UScenoVideoSurfaceComponent::WorldToSurfaceUV(FVector WorldPoint) const
{
	const FVector Local = GetComponentTransform().InverseTransformPosition(WorldPoint);

	FVector2D UV;
	if (!Quad.PointToUV(Local, UV))
	{
		return FVector2D::ZeroVector;
	}
	return UV;
}

float UScenoVideoSurfaceComponent::CalibrateToMire(const TArray<FVector>& MireCorners)
{
	if (MireCorners.Num() < FScenoSurfaceQuad::NumCorners)
	{
		return -1.f;
	}

	// Position des coins actuellement affiches, en espace local.
	float MaxError = 0.f;
	for (int32 Index = 0; Index < FScenoSurfaceQuad::NumCorners; ++Index)
	{
		const FVector Displayed = Quad.UVToPoint(SourceCorners[Index]);
		const FVector Target = GetComponentTransform().InverseTransformPosition(MireCorners[Index]);
		MaxError = FMath::Max(MaxError, static_cast<float>(FVector::Dist(Displayed, Target)));
	}

	for (int32 Index = 0; Index < FScenoSurfaceQuad::NumCorners; ++Index)
	{
		const FVector Target = GetComponentTransform().InverseTransformPosition(MireCorners[Index]);
		FVector2D UV;
		if (Quad.PointToUV(Target, UV))
		{
			SourceCorners[Index] = UV;
		}
	}

	LastCalibrationErrorCm = MaxError;
	RebuildWarpedTexture();

	UE_LOG(LogScenoVideo, Log, TEXT("[ScenoVideo] Calibration %s : erreur avant correction %.2f cm, aller-retour %.3f cm."),
		*MappingKey, MaxError, Quad.GetRoundTripErrorCm());
	return MaxError;
}

FString UScenoVideoSurfaceComponent::SerializeMapping() const
{
	FString Corners;
	for (int32 Index = 0; Index < FScenoSurfaceQuad::NumCorners; ++Index)
	{
		Corners.Append(FString::Printf(TEXT("%s%.6f,%.6f"), Index > 0 ? TEXT(";") : TEXT(""),
			SourceCorners[Index].X, SourceCorners[Index].Y));
	}

	return FString::Printf(TEXT("%s|%s|%.4f|%.4f"), *Quad.Serialize(), *Corners, EdgeFeather, BlendWeight);
}

bool UScenoVideoSurfaceComponent::DeserializeMapping(const FString& Value)
{
	TArray<FString> Sections;
	Value.ParseIntoArray(Sections, TEXT("|"), true);
	if (Sections.Num() < 4)
	{
		return false;
	}

	FScenoSurfaceQuad ParsedQuad;
	if (!FScenoSurfaceQuad::Deserialize(Sections[0], ParsedQuad))
	{
		return false;
	}

	TArray<FString> Coins;
	Sections[1].ParseIntoArray(Coins, TEXT(";"), true);
	if (Coins.Num() != FScenoSurfaceQuad::NumCorners)
	{
		return false;
	}

	FVector2D ParsedUVs[FScenoSurfaceQuad::NumCorners];
	for (int32 Index = 0; Index < FScenoSurfaceQuad::NumCorners; ++Index)
	{
		TArray<FString> Components;
		Coins[Index].ParseIntoArray(Components, TEXT(","), true);
		if (Components.Num() != 2)
		{
			return false;
		}
		ParsedUVs[Index] = FVector2D(FCString::Atod(*Components[0]), FCString::Atod(*Components[1]));
	}

	Quad = ParsedQuad;
	for (int32 Index = 0; Index < FScenoSurfaceQuad::NumCorners; ++Index)
	{
		SourceCorners[Index] = ParsedUVs[Index];
	}
	EdgeFeather = FCString::Atof(*Sections[2]);
	BlendWeight = FCString::Atof(*Sections[3]);
	return true;
}

bool UScenoVideoSurfaceComponent::SaveMapping()
{
	GConfig->SetString(MappingSection, *MappingKey, *SerializeMapping(), GGameIni);
	GConfig->Flush(false, GGameIni);
	UE_LOG(LogScenoVideo, Log, TEXT("[ScenoVideo] Mapping %s enregistre dans %s."), *MappingKey, *GGameIni);
	return true;
}

bool UScenoVideoSurfaceComponent::LoadMapping()
{
	FString Value;
	if (!GConfig->GetString(MappingSection, *MappingKey, Value, GGameIni))
	{
		UE_LOG(LogScenoVideo, Warning, TEXT("[ScenoVideo] Aucun mapping enregistre pour %s."), *MappingKey);
		return false;
	}

	if (!DeserializeMapping(Value))
	{
		UE_LOG(LogScenoVideo, Warning, TEXT("[ScenoVideo] Mapping %s illisible."), *MappingKey);
		return false;
	}

	RebuildWarpedTexture();
	UE_LOG(LogScenoVideo, Log, TEXT("[ScenoVideo] Mapping %s recharge (aller-retour %.3f cm)."),
		*MappingKey, Quad.GetRoundTripErrorCm());
	return true;
}
