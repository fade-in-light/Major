// Copyright Epic Games, Inc. All Rights Reserved.

#include "Vector/HiddenLineRemoval.h"

namespace
{
	bool IsHidden(const FScenoVec2& Point, double Depth, const TArray<FScenoProjectedRect>& Occluders)
	{
		for (const FScenoProjectedRect& Occluder : Occluders)
		{
			// Meme profondeur = pas d'occultation (deux boites cote a cote).
			if (Occluder.Depth > Depth + 0.01 && Occluder.Contains(Point))
			{
				return true;
			}
		}
		return false;
	}
}

void ScenoHiddenLine::AddRectEdges(const FScenoProjectedRect& Rect, TArray<TPair<FScenoVec2, FScenoVec2>>& OutSegments)
{
	const FScenoVec2 BottomLeft(Rect.MinU, Rect.MinV);
	const FScenoVec2 BottomRight(Rect.MaxU, Rect.MinV);
	const FScenoVec2 TopRight(Rect.MaxU, Rect.MaxV);
	const FScenoVec2 TopLeft(Rect.MinU, Rect.MaxV);

	OutSegments.Emplace(BottomLeft, BottomRight);
	OutSegments.Emplace(BottomRight, TopRight);
	OutSegments.Emplace(TopRight, TopLeft);
	OutSegments.Emplace(TopLeft, BottomLeft);
}

void ScenoHiddenLine::AddVisibleEdges(const FScenoProjectedRect& Rect, const TArray<FScenoProjectedRect>& Occluders,
	int32 Samples, TArray<TPair<FScenoVec2, FScenoVec2>>& OutSegments)
{
	TArray<TPair<FScenoVec2, FScenoVec2>> Edges;
	AddRectEdges(Rect, Edges);

	const int32 Steps = FMath::Max(1, Samples);
	for (const TPair<FScenoVec2, FScenoVec2>& Edge : Edges)
	{
		const FScenoVec2 Delta = Edge.Value - Edge.Key;

		FScenoVec2 RunStart = Edge.Key;
		FScenoVec2 RunEnd = Edge.Key;
		bool bInRun = false;

		for (int32 Step = 0; Step < Steps; ++Step)
		{
			const double T0 = static_cast<double>(Step) / Steps;
			const double T1 = static_cast<double>(Step + 1) / Steps;
			const FScenoVec2 A = Edge.Key + Delta * T0;
			const FScenoVec2 B = Edge.Key + Delta * T1;
			const FScenoVec2 Mid = (A + B) * 0.5;

			if (!IsHidden(Mid, Rect.Depth, Occluders))
			{
				if (!bInRun)
				{
					RunStart = A;
					bInRun = true;
				}
				RunEnd = B;
			}
			else if (bInRun)
			{
				OutSegments.Emplace(RunStart, RunEnd);
				bInRun = false;
			}
		}

		if (bInRun)
		{
			OutSegments.Emplace(RunStart, RunEnd);
		}
	}
}
