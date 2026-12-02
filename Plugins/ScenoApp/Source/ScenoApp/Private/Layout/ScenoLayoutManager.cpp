// Copyright Epic Games, Inc. All Rights Reserved.

#include "Layout/ScenoLayoutManager.h"

const FName FScenoLayoutManager::SceneExplorerPanelId(TEXT("Sceno.Panel.SceneExplorer"));
const FName FScenoLayoutManager::ViewportPanelId(TEXT("Sceno.Panel.Viewport"));
const FName FScenoLayoutManager::InspectorPanelId(TEXT("Sceno.Panel.Inspector"));
const FName FScenoLayoutManager::TimelinePanelId(TEXT("Sceno.Panel.Timeline"));
const FName FScenoLayoutManager::LayoutName(TEXT("ScenoApp_Main_v1"));

namespace
{
	int32 AreaToIndex(EScenoPanelArea Area)
	{
		return static_cast<int32>(Area);
	}

	bool IndexToArea(int32 Index, EScenoPanelArea& OutArea)
	{
		if (Index < 0 || Index >= FScenoLayoutManager::NumAreas())
		{
			return false;
		}
		OutArea = static_cast<EScenoPanelArea>(Index);
		return true;
	}

	FText TitleFor(FName PanelId)
	{
		if (PanelId == FScenoLayoutManager::SceneExplorerPanelId)
		{
			return NSLOCTEXT("ScenoApp", "PanelSceneExplorer", "Explorateur de scene");
		}
		if (PanelId == FScenoLayoutManager::ViewportPanelId)
		{
			return NSLOCTEXT("ScenoApp", "PanelViewport", "Viewport");
		}
		if (PanelId == FScenoLayoutManager::InspectorPanelId)
		{
			return NSLOCTEXT("ScenoApp", "PanelInspector", "Inspecteur");
		}
		return NSLOCTEXT("ScenoApp", "PanelTimeline", "Timeline / console");
	}
}

int32 FScenoLayoutManager::NumAreas()
{
	return 4;
}

const TArray<FName>& FScenoLayoutManager::CanonicalPanelOrder()
{
	static const TArray<FName> Order = {
		FScenoLayoutManager::SceneExplorerPanelId,
		FScenoLayoutManager::ViewportPanelId,
		FScenoLayoutManager::InspectorPanelId,
		FScenoLayoutManager::TimelinePanelId
	};
	return Order;
}

FScenoLayoutManager::FScenoLayoutManager()
{
	Panels.Add(FScenoPanelDescriptor(SceneExplorerPanelId, TitleFor(SceneExplorerPanelId), EScenoPanelArea::Left));
	Panels.Add(FScenoPanelDescriptor(ViewportPanelId, TitleFor(ViewportPanelId), EScenoPanelArea::Center));
	Panels.Add(FScenoPanelDescriptor(InspectorPanelId, TitleFor(InspectorPanelId), EScenoPanelArea::Right));
	Panels.Add(FScenoPanelDescriptor(TimelinePanelId, TitleFor(TimelinePanelId), EScenoPanelArea::Bottom));
}

TSharedRef<FTabManager::FLayout> FScenoLayoutManager::BuildLayout() const
{
	// Disposition de reference : explorateur a gauche, inspecteur a droite,
	// viewport au centre, timeline sous le viewport (E04).
	return FTabManager::NewLayout(LayoutName)
		->AddArea
		(
			FTabManager::NewPrimaryArea()
			->SetOrientation(Orient_Horizontal)
			->Split
			(
				FTabManager::NewStack()
				->SetSizeCoefficient(0.22f)
				->AddTab(SceneExplorerPanelId, ETabState::OpenedTab)
			)
			->Split
			(
				FTabManager::NewSplitter()
				->SetOrientation(Orient_Vertical)
				->SetSizeCoefficient(0.52f)
				->Split
				(
					FTabManager::NewStack()
					->SetSizeCoefficient(0.72f)
					->AddTab(ViewportPanelId, ETabState::OpenedTab)
				)
				->Split
				(
					FTabManager::NewStack()
					->SetSizeCoefficient(0.28f)
					->AddTab(TimelinePanelId, ETabState::OpenedTab)
				)
			)
			->Split
			(
				FTabManager::NewStack()
				->SetSizeCoefficient(0.26f)
				->AddTab(InspectorPanelId, ETabState::OpenedTab)
			)
		);
}

FString FScenoLayoutManager::SerializePanels() const
{
	TArray<FString> Entries;
	Entries.Reserve(Panels.Num());
	for (const FScenoPanelDescriptor& Panel : Panels)
	{
		Entries.Add(FString::Printf(TEXT("%s@%d"), *Panel.Id.ToString(), AreaToIndex(Panel.Area)));
	}
	return FString::Join(Entries, TEXT(";"));
}

bool FScenoLayoutManager::DeserializePanels(const FString& Serialized, FString& OutError)
{
	OutError.Reset();

	if (Serialized.IsEmpty())
	{
		OutError = TEXT("disposition vide");
		return false;
	}

	TArray<FString> Entries;
	Serialized.ParseIntoArray(Entries, TEXT(";"), true);

	if (Entries.Num() != Panels.Num())
	{
		OutError = FString::Printf(TEXT("attendu %d panneaux, lu %d"), Panels.Num(), Entries.Num());
		return false;
	}

	TMap<FName, EScenoPanelArea> ReadAreas;
	for (const FString& Entry : Entries)
	{
		FString IdPart;
		FString AreaPart;
		if (!Entry.Split(TEXT("@"), &IdPart, &AreaPart))
		{
			OutError = FString::Printf(TEXT("entree sans zone : '%s'"), *Entry);
			return false;
		}

		const FName PanelId(*IdPart);
		if (!CanonicalPanelOrder().Contains(PanelId))
		{
			OutError = FString::Printf(TEXT("panneau inconnu : '%s'"), *IdPart);
			return false;
		}
		if (ReadAreas.Contains(PanelId))
		{
			OutError = FString::Printf(TEXT("panneau duplique : '%s'"), *IdPart);
			return false;
		}

		const int32 AreaIndex = FCString::Atoi(*AreaPart);
		EScenoPanelArea Area = EScenoPanelArea::Center;
		if (!IndexToArea(AreaIndex, Area))
		{
			OutError = FString::Printf(TEXT("zone inconnue : %d"), AreaIndex);
			return false;
		}

		ReadAreas.Add(PanelId, Area);
	}

	// Toutes les paires sont valides : on reconstruit dans l'ordre de reference.
	TArray<FScenoPanelDescriptor> Rebuilt;
	for (const FName& PanelId : CanonicalPanelOrder())
	{
		Rebuilt.Add(FScenoPanelDescriptor(PanelId, TitleFor(PanelId), ReadAreas.FindChecked(PanelId)));
	}
	Panels = MoveTemp(Rebuilt);
	return true;
}


