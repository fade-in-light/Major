// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Binding/ScenoChangeSet.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "ScenoChangeBus.generated.h"

DECLARE_MULTICAST_DELEGATE_OneParam(FScenoChangeDelegate, const FScenoChangeSet&);

/**
 * Bus de modifications.
 *
 * Trois garanties :
 *  - diffusion typée et ordonnee : un change set est livre d'un bloc, jamais partiellement ;
 *  - canaux filtres : `All` puis `Fixture.<id>` (ou `Layer.<id>`...) pour qu'une vue ne
 *    rafraichisse que ce qui la concerne ;
 *  - regle anti-boucle : un `TransactionId` deja publie est ignore. Un abonne qui republie le
 *    change set qu'il vient de recevoir ne declenche donc aucune recursion.
 *
 * La classe est un objet C++ simple (testable sans monde). Le sous-systeme
 * `UScenoChangeBus` l'expose au jeu.
 */
class SCENODATA_API FScenoChangeBus
{
public:
	/** Canal de tout le projet (une publication = une diffusion sur ce canal). */
	static const FName AllChannel;

	/** Canal d'une entite : « Fixture.<id> ». */
	static FName MakeChannel(EScenoEntityKind Kind, const FString& EntityId);

	FDelegateHandle Subscribe(FName Channel, FScenoChangeDelegate::FDelegate Delegate);
	void Unsubscribe(FName Channel, FDelegateHandle Handle);

	/** @return false si le change set est un echo (TransactionId deja vue) ou invalide. */
	bool Publish(const FScenoChangeSet& ChangeSet);

	bool HasTransaction(const FGuid& TransactionId) const { return SeenTransactions.Contains(TransactionId); }

	int32 GetPublishedCount() const { return PublishedCount; }
	int32 GetEchoSuppressedCount() const { return EchoSuppressedCount; }
	/** Nombre total de diffusions livrees aux abonnes (un abonne = une diffusion). */
	int32 GetDeliveryCount() const { return DeliveryCount; }

	void ResetStats();
	void ClearSubscriptions();

private:
	void DispatchTo(FName Channel, const FScenoChangeSet& ChangeSet);

	/** Un canal par entite ; la memoire des transactions est bornee. */
	TMap<FName, FScenoChangeDelegate> Channels;
	/** Abonnes par canal : permet de compter les diffusions reellement livrees. */
	TMap<FName, int32> SubscriberCounts;
	TSet<FGuid> SeenTransactions;
	TArray<FGuid> SeenOrder;
	static constexpr int32 MaxSeenTransactions = 4096;

	int32 PublishedCount = 0;
	int32 EchoSuppressedCount = 0;
	int32 DeliveryCount = 0;
};

/** Sous-systeme de jeu : un bus par partie, accessible depuis n'importe quel acteur. */
UCLASS()
class SCENODATA_API UScenoChangeBus : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** Bus de la partie courante, ou nullptr hors partie. */
	static UScenoChangeBus* Get(const UObject* WorldContextObject);

	FScenoChangeBus& GetBus() { return Bus; }
	const FScenoChangeBus& GetBus() const { return Bus; }

	void Publish(const FScenoChangeSet& ChangeSet) { Bus.Publish(ChangeSet); }

	FDelegateHandle Subscribe(FName Channel, FScenoChangeDelegate::FDelegate Delegate)
	{
		return Bus.Subscribe(Channel, MoveTemp(Delegate));
	}

	void Unsubscribe(FName Channel, FDelegateHandle Handle) { Bus.Unsubscribe(Channel, Handle); }

private:
	FScenoChangeBus Bus;
};
