// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoPlacementMenu.h"

#include "Dom/JsonObject.h"
#include "Dom/JsonValue.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace
{
	const TCHAR* FavoritesFormat = TEXT("sceno.placement.favorites");

	/** Texte comparable : minuscules, sans accent de casse, champs separes par une espace. */
	FString SearchableText(const FScenoFixtureTypeRow& Type)
	{
		return FString::Printf(TEXT("%s %s %s %s"), *Type.Name, *Type.Manufacturer, *Type.Category,
			*Type.Connectors).ToLower();
	}

	void CollectDistinct(const TArray<FString>& Values, TArray<FString>& OutValues)
	{
		OutValues.Reset();
		for (const FString& Value : Values)
		{
			const FString Trimmed = Value.TrimStartAndEnd();
			if (Trimmed.IsEmpty())
			{
				continue;
			}
			bool bKnown = false;
			for (const FString& Existing : OutValues)
			{
				if (Existing.Equals(Trimmed, ESearchCase::IgnoreCase))
				{
					bKnown = true;
					break;
				}
			}
			if (!bKnown)
			{
				OutValues.Add(Trimmed);
			}
		}
		OutValues.Sort([](const FString& A, const FString& B)
		{
			return A.Compare(B, ESearchCase::IgnoreCase) < 0;
		});
	}

	FString CmOrUnknown(double Value)
	{
		return Value > 0.0 ? FString::SanitizeFloat(Value) : FString(TEXT("?"));
	}
}

bool ScenoPlacementMenu::IsSearchableCharacter(TCHAR Character)
{
	return FChar::IsAlnum(Character) || Character == TEXT(' ') || Character == TEXT('-')
		|| Character == TEXT('.') || Character == TEXT('_');
}

bool ScenoPlacementMenu::Matches(const FScenoFixtureTypeRow& Type,
	const FScenoPlacementFilter& Filter)
{
	if (Filter.bFavoritesOnly && !Filter.Favorites.Contains(Type.Id))
	{
		return false;
	}
	if (!Filter.Manufacturer.IsEmpty()
		&& !Type.Manufacturer.Equals(Filter.Manufacturer, ESearchCase::IgnoreCase))
	{
		return false;
	}
	if (!Filter.Category.IsEmpty() && !Type.Category.Equals(Filter.Category, ESearchCase::IgnoreCase))
	{
		return false;
	}

	const FString Query = Filter.Query.TrimStartAndEnd();
	if (Query.IsEmpty())
	{
		return true;
	}

	const FString Haystack = SearchableText(Type);
	TArray<FString> Tokens;
	Query.ParseIntoArrayWS(Tokens);
	for (const FString& Token : Tokens)
	{
		if (!Haystack.Contains(Token.ToLower()))
		{
			return false;
		}
	}
	return true;
}

int32 ScenoPlacementMenu::CollectMatches(const TArray<FScenoFixtureTypeRow>& Types,
	const FScenoPlacementFilter& Filter, TArray<int32>& OutIndices)
{
	OutIndices.Reset();
	for (int32 Index = 0; Index < Types.Num(); ++Index)
	{
		if (Matches(Types[Index], Filter))
		{
			OutIndices.Add(Index);
		}
	}

	OutIndices.Sort([&Types, &Filter](const int32 A, const int32 B)
	{
		const FScenoFixtureTypeRow& Left = Types[A];
		const FScenoFixtureTypeRow& Right = Types[B];
		const bool bLeftFavorite = Filter.Favorites.Contains(Left.Id);
		const bool bRightFavorite = Filter.Favorites.Contains(Right.Id);
		if (bLeftFavorite != bRightFavorite)
		{
			// Les favoris restent en tete de liste : c'est ce qui rend le menu utile au quotidien.
			return bLeftFavorite;
		}
		const int32 ByName = Left.Name.Compare(Right.Name, ESearchCase::IgnoreCase);
		if (ByName != 0)
		{
			return ByName < 0;
		}
		return Left.Id < Right.Id;
	});
	return OutIndices.Num();
}

void ScenoPlacementMenu::CollectManufacturers(const TArray<FScenoFixtureTypeRow>& Types,
	TArray<FString>& OutValues)
{
	TArray<FString> Values;
	Values.Reserve(Types.Num());
	for (const FScenoFixtureTypeRow& Type : Types)
	{
		Values.Add(Type.Manufacturer);
	}
	CollectDistinct(Values, OutValues);
}

void ScenoPlacementMenu::CollectCategories(const TArray<FScenoFixtureTypeRow>& Types,
	TArray<FString>& OutValues)
{
	TArray<FString> Values;
	Values.Reserve(Types.Num());
	for (const FScenoFixtureTypeRow& Type : Types)
	{
		Values.Add(Type.Category);
	}
	CollectDistinct(Values, OutValues);
}

FString ScenoPlacementMenu::CycleFacet(const TArray<FString>& Values, const FString& Current)
{
	if (Values.Num() == 0)
	{
		return FString();
	}
	if (Current.IsEmpty())
	{
		return Values[0];
	}
	for (int32 Index = 0; Index < Values.Num(); ++Index)
	{
		if (Values[Index].Equals(Current, ESearchCase::IgnoreCase))
		{
			const int32 Next = Index + 1;
			return Next < Values.Num() ? Values[Next] : FString();
		}
	}
	// Valeur absente de la liste (type supprime) : on repart du debut.
	return Values[0];
}

FString ScenoPlacementMenu::DescribeFacet(const TCHAR* Label, const FString& Value)
{
	return FString::Printf(TEXT("%s : %s"), Label, Value.IsEmpty() ? TEXT("tous") : *Value);
}

FString ScenoPlacementMenu::DescribeCount(int32 Matches, int32 Total)
{
	if (Total <= 0)
	{
		return TEXT("aucun modele dans la bibliotheque");
	}
	return FString::Printf(TEXT("%d / %d modeles"), Matches, Total);
}

void ScenoPlacementMenu::DescribeType(const FScenoFixtureTypeRow& Type, TArray<FString>& OutLines)
{
	OutLines.Reset();
	OutLines.Add(FString::Printf(TEXT("Classe : %s  ·  Fabricant : %s"),
		Type.Category.IsEmpty() ? TEXT("non renseignee") : *Type.Category,
		Type.Manufacturer.IsEmpty() ? TEXT("inconnu") : *Type.Manufacturer));
	OutLines.Add(FString::Printf(TEXT("Dimensions : %s x %s x %s cm  ·  Poids : %s"), *CmOrUnknown(Type.WidthCm),
		*CmOrUnknown(Type.HeightCm), *CmOrUnknown(Type.DepthCm),
		Type.WeightKg > 0.0
			? *FString::Printf(TEXT("%s kg"), *FString::SanitizeFloat(Type.WeightKg))
			: TEXT("?")));
	OutLines.Add(FString::Printf(TEXT("Puissance : %s  ·  Canaux DMX : %s"),
		Type.PowerWatts > 0.0
			? *FString::Printf(TEXT("%s W"), *FString::SanitizeFloat(Type.PowerWatts))
			: TEXT("?"),
		Type.Footprint > 0 ? *FString::FromInt(Type.Footprint) : TEXT("?")));
	OutLines.Add(FString::Printf(TEXT("Connecteurs : %s"),
		Type.Connectors.IsEmpty() ? TEXT("non renseignes") : *Type.Connectors));
}

FString ScenoPlacementMenu::GetFavoritesPath()
{
	return FPaths::ProjectSavedDir() / TEXT("ScenoPlacementFavorites.json");
}

bool ScenoPlacementMenu::LoadFavorites(const FString& Path, TSet<FString>& OutFavorites,
	FString& OutError)
{
	OutFavorites.Reset();
	OutError.Empty();

	if (!IFileManager::Get().FileExists(*Path))
	{
		// Premier lancement : aucun favori, ce n'est pas une anomalie.
		return true;
	}

	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *Path))
	{
		OutError = FString::Printf(TEXT("lecture des favoris impossible : %s"), *Path);
		return false;
	}

	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid())
	{
		OutError = TEXT("fichier de favoris illisible");
		return false;
	}

	FString Format;
	Root->TryGetStringField(TEXT("format"), Format);
	if (Format != FavoritesFormat)
	{
		OutError = TEXT("fichier de favoris d'un autre format");
		return false;
	}

	int32 Version = 0;
	Root->TryGetNumberField(TEXT("version"), Version);
	if (Version != 1)
	{
		OutError = TEXT("version de favoris non prise en charge");
		return false;
	}

	const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
	if (Root->TryGetArrayField(TEXT("favorites"), Values) && Values != nullptr)
	{
		for (const TSharedPtr<FJsonValue>& Value : *Values)
		{
			FString TypeId;
			if (Value.IsValid() && Value->TryGetString(TypeId) && !TypeId.IsEmpty())
			{
				OutFavorites.Add(TypeId);
			}
		}
	}
	return true;
}

bool ScenoPlacementMenu::SaveFavorites(const FString& Path, const TSet<FString>& Favorites,
	FString& OutError)
{
	OutError.Empty();

	TArray<FString> Sorted = Favorites.Array();
	Sorted.Sort();

	TSharedRef<FJsonObject> Root = MakeShared<FJsonObject>();
	Root->SetStringField(TEXT("format"), FavoritesFormat);
	Root->SetNumberField(TEXT("version"), 1);
	TArray<TSharedPtr<FJsonValue>> Values;
	Values.Reserve(Sorted.Num());
	for (const FString& TypeId : Sorted)
	{
		Values.Add(MakeShared<FJsonValueString>(TypeId));
	}
	Root->SetArrayField(TEXT("favorites"), Values);

	FString Json;
	const TSharedRef<TJsonWriter<>> Writer = TJsonWriterFactory<>::Create(&Json);
	if (!FJsonSerializer::Serialize(Root, Writer))
	{
		OutError = TEXT("favoris non serialises");
		return false;
	}

	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
	const FString Temporary = Path + TEXT(".tmp");
	if (!FFileHelper::SaveStringToFile(Json, *Temporary))
	{
		OutError = FString::Printf(TEXT("ecriture des favoris impossible : %s"), *Temporary);
		return false;
	}
	if (!IFileManager::Get().Move(*Path, *Temporary, true, true))
	{
		IFileManager::Get().Delete(*Temporary);
		OutError = FString::Printf(TEXT("fichier de favoris non renomme : %s"), *Path);
		return false;
	}
	return true;
}

FScenoPlacementLayout ScenoPlacementMenu::BuildLayout(int32 RowCount, int32 DetailCount,
	int32 HintCount)
{
	FScenoPlacementLayout Layout;
	const int32 Rows = FMath::Max(0, RowCount);
	const int32 Details = FMath::Max(0, DetailCount);
	const int32 Hints = FMath::Max(0, HintCount);
	// Une liste vide affiche quand meme une ligne (« aucun modele »), d'ou la ligne en plus.
	const int32 ListRows = Rows > 0 ? Rows : 1;

	Layout.RowPositions.Reserve(ListRows);
	Layout.StarPositions.Reserve(ListRows);
	for (int32 Index = 0; Index < Rows; ++Index)
	{
		const FVector2D Row(Layout.PanelX, Layout.RowsTop + Index * Layout.RowHeight);
		Layout.RowPositions.Add(Row);
		// L'etoile occupe le debut de la ligne, la ou le texte commence.
		Layout.StarPositions.Add(FVector2D(Row.X + 5.0f, Row.Y));
	}

	Layout.FacetPositions.Add(FVector2D(Layout.PanelX, Layout.ManufacturerY));
	Layout.FacetPositions.Add(FVector2D(Layout.PanelX, Layout.CategoryY));

	Layout.DetailsTop = Layout.RowsTop + ListRows * Layout.RowHeight + 4.0f;
	Layout.HintsTop = Layout.DetailsTop + Details * Layout.DetailHeight + 6.0f;
	Layout.PanelHeight = Layout.HintsTop + Hints * Layout.HintHeight + 12.0f;
	return Layout;
}

int32 ScenoPlacementMenu::HitTestRow(const FScenoPlacementLayout& Layout, const FVector2D& Position)
{
	for (int32 Index = 0; Index < Layout.RowPositions.Num(); ++Index)
	{
		const FVector2D& Row = Layout.RowPositions[Index];
		if (Position.X >= Row.X && Position.X <= Row.X + Layout.RowWidth
			&& Position.Y >= Row.Y && Position.Y <= Row.Y + Layout.RowHitHeight)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

int32 ScenoPlacementMenu::HitTestFacet(const FScenoPlacementLayout& Layout, const FVector2D& Position)
{
	for (int32 Index = 0; Index < Layout.FacetPositions.Num(); ++Index)
	{
		const FVector2D& Facet = Layout.FacetPositions[Index];
		if (Position.X >= Facet.X && Position.X <= Facet.X + Layout.FacetWidth
			&& Position.Y >= Facet.Y && Position.Y <= Facet.Y + Layout.RowHitHeight)
		{
			return Index;
		}
	}
	return INDEX_NONE;
}

bool ScenoPlacementMenu::HitTestStar(const FScenoPlacementLayout& Layout, int32 RowIndex,
	const FVector2D& Position)
{
	if (!Layout.StarPositions.IsValidIndex(RowIndex))
	{
		return false;
	}
	const FVector2D& Star = Layout.StarPositions[RowIndex];
	return Position.X >= Star.X && Position.X <= Star.X + Layout.StarWidth
		&& Position.Y >= Star.Y && Position.Y <= Star.Y + Layout.RowHitHeight;
}

bool ScenoPlacementMenu::ToggleFavorite(TSet<FString>& Favorites, const FString& TypeId)
{
	if (TypeId.IsEmpty())
	{
		return false;
	}
	if (Favorites.Contains(TypeId))
	{
		Favorites.Remove(TypeId);
		return false;
	}
	Favorites.Add(TypeId);
	return true;
}
