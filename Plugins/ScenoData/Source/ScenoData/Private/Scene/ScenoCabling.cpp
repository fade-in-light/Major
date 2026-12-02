// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoCabling.h"

EScenoConnectorKind ScenoCabling::ConnectorKind(const FString& Connector)
{
	const FString Key = Connector.ToLower();

	if (Key.Contains(TEXT("xlr")) || Key.Contains(TEXT("dmx")) || Key.Contains(TEXT("daisy")))
	{
		return EScenoConnectorKind::Dmx;
	}
	if (Key.Contains(TEXT("schuko")) || Key.Contains(TEXT("powercon")) || Key.Contains(TEXT("true1"))
		|| Key.Contains(TEXT("cee")) || Key.Contains(TEXT("16a")) || Key.Contains(TEXT("32a"))
		|| Key.Contains(TEXT("prise")))
	{
		return EScenoConnectorKind::Power;
	}
	if (Key.Contains(TEXT("rj45")) || Key.Contains(TEXT("ethercon")) || Key.Contains(TEXT("sacn"))
		|| Key.Contains(TEXT("artnet")))
	{
		return EScenoConnectorKind::Network;
	}
	return EScenoConnectorKind::Unknown;
}

bool ScenoCabling::IsDmxConnector(const FString& Connector)
{
	return ConnectorKind(Connector) == EScenoConnectorKind::Dmx;
}

bool ScenoCabling::IsPowerConnector(const FString& Connector)
{
	return ConnectorKind(Connector) == EScenoConnectorKind::Power;
}

double ScenoCabling::LengthBetween(const FVector& FromCm, const FVector& ToCm)
{
	// L'acteur travaille en centimetres, le plan en metres.
	const double LengthM = FVector::Dist(FromCm, ToCm) / 100.0;
	return FMath::RoundToDouble(LengthM * 10.0) / 10.0;
}

void ScenoCabling::BuildDmxChains(const TArray<FScenoCable>& Cables,
	const TArray<FScenoFixture>& Fixtures, TArray<FScenoDmxChain>& OutChains)
{
	OutChains.Reset();

	TMap<FString, const FScenoFixture*> ById;
	for (const FScenoFixture& Fixture : Fixtures)
	{
		ById.Add(Fixture.Id, &Fixture);
	}

	// Seuls les cables DMX portent du signal ; un cable d'alimentation ne cree pas de chaine.
	TMap<FString, FString> Next;
	TSet<FString> HasIncoming;
	for (const FScenoCable& Cable : Cables)
	{
		if (!IsDmxConnector(Cable.Connector) || Cable.FromFixture.IsEmpty() || Cable.ToFixture.IsEmpty())
		{
			continue;
		}
		if (Cable.FromFixture == Cable.ToFixture)
		{
			continue;
		}
		// Une fixture a une seule sortie DMX : la premiere liaison gagne, la suivante est
		// signalee comme branchement multiple sur la chaine deja tracee.
		if (Next.Contains(Cable.FromFixture))
		{
			continue;
		}
		Next.Add(Cable.FromFixture, Cable.ToFixture);
		HasIncoming.Add(Cable.ToFixture);
	}

	TSet<FString> Visited;
	TArray<FString> Heads;

	// Entrees de chaine : appareils qui emettent sans recevoir.
	for (const TPair<FString, FString>& Pair : Next)
	{
		if (!HasIncoming.Contains(Pair.Key))
		{
			Heads.Add(Pair.Key);
		}
	}
	// Boucle pure : tout le monde a une entree, on part du premier cable.
	if (Heads.Num() == 0 && Next.Num() > 0)
	{
		for (const TPair<FString, FString>& Pair : Next)
		{
			Heads.Add(Pair.Key);
			break;
		}
	}

	auto Walk = [&](const FString& Head)
	{
		TArray<FString> Path;
		FString Current = Head;
		bool bLoop = false;

		while (!Current.IsEmpty())
		{
			if (Visited.Contains(Current))
			{
				bLoop = true;
				break;
			}
			Visited.Add(Current);
			Path.Add(Current);

			const FString* Following = Next.Find(Current);
			if (Following == nullptr)
			{
				break;
			}
			if (Path.Contains(*Following))
			{
				bLoop = true;
				break;
			}
			Current = *Following;
		}

		// Une chaine s'arrete a un changement d'univers : le signal ne passe pas d'un
		// univers a l'autre sans console ni passerelle.
		FScenoDmxChain Chain;
		bool bChainOpen = false;
		for (const FString& FixtureId : Path)
		{
			const FScenoFixture* const* Found = ById.Find(FixtureId);
			if (Found == nullptr)
			{
				continue;
			}
			const FScenoFixture& Fixture = **Found;

			if (!bChainOpen)
			{
				Chain = FScenoDmxChain();
				Chain.Universe = Fixture.Universe;
				bChainOpen = true;
			}
			else if (Chain.Universe != Fixture.Universe)
			{
				Chain.bHasBreak = true;
				Chain.BreakReason = FString::Printf(
					TEXT("changement d'univers : %d puis %d"), Chain.Universe, Fixture.Universe);
				Chain.bTooLong = Chain.Fixtures.Num() > MaxDevicesPerChain;
				OutChains.Add(Chain);

				Chain = FScenoDmxChain();
				Chain.Universe = Fixture.Universe;
				Chain.bHasLoop = bLoop;
				bChainOpen = true;
			}

			Chain.Fixtures.Add(FixtureId);
		}

		if (bChainOpen)
		{
			Chain.bHasLoop |= bLoop;
			Chain.bTooLong |= Chain.Fixtures.Num() > MaxDevicesPerChain;
			OutChains.Add(Chain);
		}
	};

	for (const FString& Head : Heads)
	{
		if (!Visited.Contains(Head))
		{
			Walk(Head);
		}
	}
	// Appareils restants (chaines deja parcourues par une tete) : rien a faire.
}
