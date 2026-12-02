// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Modele de la barre de statut (E04). Pur : aucune dependance Slate, donc testable
 * sans fenetre. La fenetre ecoute `OnChanged` pour rafraichir son texte.
 */
class SCENOAPP_API FScenoAppStatusModel
{
public:
	DECLARE_MULTICAST_DELEGATE(FOnChanged);

	void SetMessage(const FText& InMessage);
	const FText& GetMessage() const { return Message; }

	void SetBusy(bool bInBusy);
	bool IsBusy() const { return bBusy; }

	/** Message efface et indicateur d'occupation retombe : etat de repos. */
	void Clear();

	FOnChanged& OnChanged() { return Changed; }

private:
	FText Message;
	bool bBusy = false;
	FOnChanged Changed;
};
