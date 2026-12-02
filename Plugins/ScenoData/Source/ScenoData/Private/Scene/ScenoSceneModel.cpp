// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoSceneModel.h"

#include "Db/ScenoDatabase.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"

namespace
{
	/** Garde-fou commun : un calque verrouille refuse les modifications. */
	bool EnsureUnlocked(FScenoLayerRepo& Layers, const FString& LayerId, const TCHAR* Action,
		FString& OutError)
	{
		FScenoLayer Layer;
		if (!Layers.GetById(LayerId, Layer))
		{
			OutError = FString::Printf(TEXT("calque introuvable : %s"), *LayerId);
			return false;
		}
		if (Layer.bLocked)
		{
			OutError = FString::Printf(TEXT("calque verrouille, %s refuse : %s"), Action, *Layer.Name);
			return false;
		}
		return true;
	}
}

TArray<FScenoLayer> FScenoSceneModel::GetLayers(const FString& ProjectId)
{
	FScenoLayerRepo Layers(Database);
	return Layers.ListByProject(ProjectId);
}

bool FScenoSceneModel::CreateLayer(FScenoLayer& InOutLayer)
{
	FScenoLayerRepo Layers(Database);
	if (!IsValidColor(InOutLayer.Color))
	{
		InOutLayer.Color = TEXT("#808080");
	}
	return Layers.Create(InOutLayer);
}

bool FScenoSceneModel::GetLayer(const FString& LayerId, FScenoLayer& OutLayer)
{
	FScenoLayerRepo Layers(Database);
	return Layers.GetById(LayerId, OutLayer);
}

bool FScenoSceneModel::RenameLayer(const FString& LayerId, const FString& Name, FString& OutError)
{
	OutError.Reset();
	if (Name.TrimStartAndEnd().IsEmpty())
	{
		OutError = TEXT("nom de calque vide");
		return false;
	}

	FScenoLayerRepo Layers(Database);
	if (!EnsureUnlocked(Layers, LayerId, TEXT("renommage"), OutError))
	{
		return false;
	}

	FScenoLayer Layer;
	Layers.GetById(LayerId, Layer);
	Layer.Name = Name.TrimStartAndEnd();
	return Layers.Update(Layer);
}

bool FScenoSceneModel::SetLayerVisible(const FString& LayerId, bool bVisible, FString& OutError)
{
	OutError.Reset();
	FScenoLayerRepo Layers(Database);
	FScenoLayer Layer;
	if (!Layers.GetById(LayerId, Layer))
	{
		OutError = FString::Printf(TEXT("calque introuvable : %s"), *LayerId);
		return false;
	}

	// Masquer un calque verrouille reste permis : verrouiller protege le contenu, pas la vue.
	Layer.bVisible = bVisible;
	return Layers.Update(Layer);
}

bool FScenoSceneModel::SetLayerLocked(const FString& LayerId, bool bLocked, FString& OutError)
{
	OutError.Reset();
	FScenoLayerRepo Layers(Database);
	FScenoLayer Layer;
	if (!Layers.GetById(LayerId, Layer))
	{
		OutError = FString::Printf(TEXT("calque introuvable : %s"), *LayerId);
		return false;
	}

	Layer.bLocked = bLocked;
	return Layers.Update(Layer);
}

bool FScenoSceneModel::SetLayerOrder(const FString& LayerId, int32 SortOrder, FString& OutError)
{
	OutError.Reset();
	FScenoLayerRepo Layers(Database);
	FScenoLayer Layer;
	if (!Layers.GetById(LayerId, Layer))
	{
		OutError = FString::Printf(TEXT("calque introuvable : %s"), *LayerId);
		return false;
	}

	Layer.SortOrder = SortOrder;
	return Layers.Update(Layer);
}

bool FScenoSceneModel::IsValidColor(const FString& Color)
{
	if (Color.Len() != 7 || !Color.StartsWith(TEXT("#")))
	{
		return false;
	}
	for (int32 Index = 1; Index < Color.Len(); ++Index)
	{
		if (!FChar::IsHexDigit(Color[Index]))
		{
			return false;
		}
	}
	return true;
}

bool FScenoSceneModel::SetLayerColor(const FString& LayerId, const FString& Color, FString& OutError)
{
	OutError.Reset();
	if (!IsValidColor(Color))
	{
		OutError = FString::Printf(TEXT("couleur invalide (%s) : format #RRGGBB attendu"), *Color);
		return false;
	}

	FScenoLayerRepo Layers(Database);
	if (!EnsureUnlocked(Layers, LayerId, TEXT("changement de couleur"), OutError))
	{
		return false;
	}

	FScenoLayer Layer;
	Layers.GetById(LayerId, Layer);
	Layer.Color = Color.ToUpper();
	return Layers.Update(Layer);
}

bool FScenoSceneModel::DeleteLayer(const FString& LayerId, FString& OutError)
{
	OutError.Reset();
	FScenoLayerRepo Layers(Database);
	FScenoLayer Layer;
	if (!Layers.GetById(LayerId, Layer))
	{
		OutError = FString::Printf(TEXT("calque introuvable : %s"), *LayerId);
		return false;
	}

	if (Layer.bLocked)
	{
		OutError = FString::Printf(TEXT("calque verrouille, suppression refusee : %s"), *Layer.Name);
		return false;
	}

	FScenoFixtureRepo Fixtures(Database);
	TArray<FScenoFixture> InLayer;
	const int32 Attached = Fixtures.ListByLayer(LayerId, InLayer);
	if (Attached > 0)
	{
		OutError = FString::Printf(
			TEXT("calque non vide (%d fixture(s)) : deplacer les fixtures avant de supprimer"), Attached);
		return false;
	}

	return Layers.Delete(LayerId);
}

int32 FScenoSceneModel::AssignFixtures(const TArray<FString>& FixtureIds, const FString& LayerId,
	FString& OutError)
{
	OutError.Reset();
	FScenoLayerRepo Layers(Database);
	if (!EnsureUnlocked(Layers, LayerId, TEXT("affectation de fixtures"), OutError))
	{
		return 0;
	}

	FScenoFixtureRepo Fixtures(Database);
	int32 Moved = 0;
	for (const FString& FixtureId : FixtureIds)
	{
		FScenoFixture Fixture;
		if (!Fixtures.GetById(FixtureId, Fixture))
		{
			continue;
		}
		if (Fixture.LayerId == LayerId)
		{
			++Moved;
			continue;
		}
		Fixture.LayerId = LayerId;
		if (Fixtures.Update(Fixture))
		{
			++Moved;
		}
	}
	return Moved;
}

bool FScenoSceneModel::IsFixtureVisible(const FScenoFixture& Fixture,
	const TMap<FString, FScenoLayer>& Layers)
{
	if (Fixture.LayerId.IsEmpty())
	{
		return true;
	}
	const FScenoLayer* Layer = Layers.Find(Fixture.LayerId);
	// Une fixture dont le calque a disparu reste visible : la cacher rendrait le probleme
	// invisible au lieu de le montrer.
	return Layer == nullptr || Layer->bVisible;
}

TArray<FScenoFixture> FScenoSceneModel::VisibleFixtures(const FString& ProjectId)
{
	TMap<FString, FScenoLayer> ById;
	for (const FScenoLayer& Layer : GetLayers(ProjectId))
	{
		ById.Add(Layer.Id, Layer);
	}

	FScenoFixtureRepo Fixtures(Database);
	TArray<FScenoFixture> All;
	Fixtures.ListByProject(ProjectId, All);

	TArray<FScenoFixture> Visible;
	Visible.Reserve(All.Num());
	for (const FScenoFixture& Fixture : All)
	{
		if (IsFixtureVisible(Fixture, ById))
		{
			Visible.Add(Fixture);
		}
	}
	return Visible;
}
