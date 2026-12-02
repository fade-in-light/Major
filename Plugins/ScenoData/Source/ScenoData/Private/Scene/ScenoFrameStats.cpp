// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoFrameStats.h"

void FScenoFrameStats::Reset()
{
	bStarted = false;
	FirstSeconds = 0.0;
	LastSeconds = 0.0;
	WorstFrameSeconds = 0.0;
	Fps = 0.0;
	FrameCount = 0;
}

void FScenoFrameStats::AddFrame(double AbsoluteSeconds)
{
	if (!bStarted)
	{
		bStarted = true;
		FirstSeconds = AbsoluteSeconds;
		LastSeconds = AbsoluteSeconds;
		FrameCount = 1;
		return;
	}

	const double Delta = AbsoluteSeconds - LastSeconds;
	if (Delta > 0.0)
	{
		WorstFrameSeconds = FMath::Max(WorstFrameSeconds, Delta);
	}

	LastSeconds = AbsoluteSeconds;
	++FrameCount;

	// N-1 intervalles pour N images.
	const double Elapsed = LastSeconds - FirstSeconds;
	Fps = Elapsed > 0.0 ? static_cast<double>(FrameCount - 1) / Elapsed : 0.0;
}

FString FScenoFrameStats::Describe() const
{
	if (!IsReady())
	{
		return FrameCount == 0
			? FString(TEXT("aucune image mesuree"))
			: FString(TEXT("premiere image, fps pas encore mesurable"));
	}

	return FString::Printf(TEXT("%.1f fps sur %d images (%.2f s, pire %.1f ms)"),
		Fps, FrameCount, GetElapsedSeconds(), WorstFrameSeconds * 1000.0);
}
