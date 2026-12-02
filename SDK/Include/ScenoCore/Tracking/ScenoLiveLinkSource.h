// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ILiveLinkSource.h"
#include "LiveLinkTypes.h"
#include "Misc/Guid.h"

class ILiveLinkClient;

/**
 * Source Live Link du tracking ScenoSuite.
 *
 * Chaque tracker devient un sujet Live Link de role Transform, sous le nom de sa cle
 * (« PSN.3 », « RTTRPM.2.1 ») : les poses sont donc visibles dans le panneau Live Link et
 * consommables par le LiveLinkComponentController, une camera ou un Niagara, sans passer par
 * `BindTracker`. Les donnees statiques sont poussees une fois par sujet, puis une frame par
 * pose appliquee.
 *
 * Le client Live Link n'existe que si le plugin Live Link est active dans le projet ; sans lui
 * la source reste absente et le tracking continue de fonctionner par `BindTracker`.
 */
class SCENOCORE_API FScenoLiveLinkSource : public ILiveLinkSource
{
public:
	FScenoLiveLinkSource();

	/** Client Live Link, ou nullptr si le plugin Live Link n'est pas charge. */
	static ILiveLinkClient* GetLiveLinkClient();

	//~ ILiveLinkSource
	virtual void ReceiveClient(ILiveLinkClient* InClient, FGuid InSourceGuid) override;
	virtual bool IsSourceStillValid() const override;
	virtual bool RequestSourceShutdown() override;
	virtual FText GetSourceType() const override;
	virtual FText GetSourceMachineName() const override;
	virtual FText GetSourceStatus() const override;
	//~ Fin ILiveLinkSource

	/** Publie une pose (game thread). @return false si la source n'a pas de client. */
	bool PublishTransform(FName Subject, const FTransform& Transform, double WorldTimeSeconds);

	/** Sujets publies depuis l'ajout de la source. */
	int32 GetPublishedSubjectCount() const { return PublishedSubjects.Num(); }
	uint64 GetPushedFrames() const { return PushedFrames; }

	/** Etat lisible (source presente, sujets, frames) pour les logs et le banc de mesure. */
	FString GetStatusText() const;

private:
	void RemoveSubjects();

	ILiveLinkClient* Client = nullptr;
	FGuid SourceGuid;

	/** Sujets dont les donnees statiques ont deja ete poussees. */
	TSet<FName> PublishedSubjects;
	uint64 PushedFrames = 0;
};
