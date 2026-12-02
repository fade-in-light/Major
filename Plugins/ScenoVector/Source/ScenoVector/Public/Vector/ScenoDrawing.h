// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Binding/ScenoChangeSet.h"
#include "Vector/ScenoProjection.h"
#include "Vector/ScenoScene.h"
#include "Vector/ScenoSymbolLibrary.h"
#include "Vector/ScenoVecTypes.h"

class FScenoDatabase;

/**
 * Document de plans : scene + bibliotheque de symboles + cache des vues.
 *
 * `GetView` projette, insere les symboles et les cotations, puis memorise la vue. Une vue n'est
 * reconstruite qu'apres `Invalidate` (appelee depuis le bus de l'etape 12 : un change set sur une
 * fixture ou un cable vide le cache).
 */
class SCENOVECTOR_API FScenoDrawing
{
public:
	double Scale = 0.02;

	FScenoSymbolLibrary Symbols;

	bool LoadSceneFromDatabase(FScenoDatabase& Database, const FString& ProjectId, FString& OutError);
	void SetScene(const FScenoScene& InScene);
	const FScenoScene& GetScene() const { return Scene; }

	/** Vue construite (ou relue du cache). @return nullptr en cas d'erreur. */
	const FScenoDrawingView* GetView(const FScenoProjectionSettings& Settings, FString& OutError);

	bool ExportSvg(const FScenoProjectionSettings& Settings, const FString& Path, FString& OutError);
	bool ExportPdf(const FScenoProjectionSettings& Settings, const FString& Path, FString& OutError);

	/** Invalidation sur change set : toute fixture ou cable modifie reconstruit les vues. */
	void Invalidate(const FScenoChangeSet& ChangeSet);
	void InvalidateAll();

	int32 NumBuilds() const { return Builds; }
	int32 NumCacheHits() const { return CacheHits; }
	int32 NumInvalidations() const { return Invalidations; }

private:
	static FString MakeCacheKey(const FScenoProjectionSettings& Settings);

	FScenoScene Scene;
	TMap<FString, FScenoDrawingView> Cache;

	int32 Builds = 0;
	int32 CacheHits = 0;
	int32 Invalidations = 0;
};
