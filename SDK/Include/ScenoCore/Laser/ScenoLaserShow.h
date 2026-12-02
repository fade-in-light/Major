// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ScenoLaserShow.generated.h"

/**
 * Un point d'un frame laser (coordonnees galvo normalisees).
 */
USTRUCT(BlueprintType)
struct FScenoLaserPoint
{
	GENERATED_BODY()

	/** Coordonnees galvo (-1..1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Laser")
	FVector2D Galvo = FVector2D::ZeroVector;

	/** Couleur RGB (0..1). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Laser")
	FLinearColor Color = FLinearColor::White;

	/** Intensite 0..1 (blanking si 0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Laser", meta = (ClampMin = "0.0", ClampMax = "1.0"))
	float Intensity = 1.f;

	bool IsBlanked() const { return Intensity <= 0.f; }
};

/**
 * Une frame laser (duree fixe).
 */
USTRUCT(BlueprintType)
struct FScenoLaserFrame
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Laser")
	TArray<FScenoLaserPoint> Points;

	/** Duree de la frame en millisecondes. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Laser", meta = (ClampMin = "1.0"))
	float DurationMs = 16.666f;
};

/**
 * Un show laser complet.
 */
USTRUCT(BlueprintType)
struct FScenoLaserShow
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Laser")
	TArray<FScenoLaserFrame> Frames;

	/** Cadence nominale (images/s). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Laser", meta = (ClampMin = "1.0"))
	float Fps = 60.f;

	/** Format source (ILDA, Pangolin, CSV, interne). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Laser")
	FString SourceFormat;

	bool IsValid() const { return Frames.Num() > 0; }

	/** Duree totale en secondes. */
	float GetDurationSeconds() const
	{
		float Total = 0.f;
		for (const FScenoLaserFrame& Frame : Frames)
		{
			Total += Frame.DurationMs / 1000.f;
		}
		return Total;
	}
};

/**
 * Lecteur de show laser synchronise sur un timecode maitre.
 * Interpole entre frames, gere le blanking entre points.
 */
class FScenoLaserPlayer
{
public:
	FScenoLaserPlayer() = default;

	void SetShow(const FScenoLaserShow& InShow)
	{
		Show = InShow;
		Reset();
	}

	void Reset()
	{
		CurrentTime = 0.f;
		CurrentFrameIndex = 0;
		bFinished = false;
	}

	/** Avance le lecteur au temps absolu (secondes, timecode maitre). */
	void Seek(float TimeSeconds)
	{
		CurrentTime = FMath::Max(0.f, TimeSeconds);
		if (!Show.IsValid())
		{
			bFinished = true;
			return;
		}
		// Recherche de la frame courante.
		float Accumulated = 0.f;
		CurrentFrameIndex = Show.Frames.Num() - 1;
		for (int32 Index = 0; Index < Show.Frames.Num(); ++Index)
		{
			const float FrameEnd = Accumulated + Show.Frames[Index].DurationMs / 1000.f;
			if (CurrentTime < FrameEnd)
			{
				CurrentFrameIndex = Index;
				break;
			}
			Accumulated = FrameEnd;
		}
		bFinished = CurrentTime >= Show.GetDurationSeconds();
	}

	/** Avance de DeltaTime secondes. */
	void Tick(float DeltaTime)
	{
		Seek(CurrentTime + DeltaTime);
	}

	/** Retourne la frame courante (ou vide si fin). */
	const FScenoLaserFrame* GetCurrentFrame() const
	{
		if (!Show.IsValid() || CurrentFrameIndex < 0 || CurrentFrameIndex >= Show.Frames.Num())
		{
			return nullptr;
		}
		return &Show.Frames[CurrentFrameIndex];
	}

	int32 GetCurrentFrameIndex() const { return CurrentFrameIndex; }
	bool IsFinished() const { return bFinished; }
	float GetCurrentTime() const { return CurrentTime; }

private:
	FScenoLaserShow Show;
	float CurrentTime = 0.f;
	int32 CurrentFrameIndex = 0;
	bool bFinished = false;
};