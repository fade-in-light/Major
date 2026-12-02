// Copyright Epic Games, Inc. All Rights Reserved.

#include "ScenoDependencyGraph.h"

namespace ScenoDependencyGraphPrivate
{
	/** Graphe canonique : chaque noeud -> ensemble de ses dependances uniques. */
	using FCanonicalGraph = TMap<FName, TSet<FName>>;

	FCanonicalGraph BuildCanonicalGraph(const TMap<FName, TArray<FName>>& InDependencies)
	{
		FCanonicalGraph Graph;
		Graph.Reserve(InDependencies.Num());

		for (const TPair<FName, TArray<FName>>& Pair : InDependencies)
		{
			TSet<FName>& Dependencies = Graph.Add(Pair.Key);
			for (const FName& Dependency : Pair.Value)
			{
				// Une auto-dependance est conservee : la detection de cycle doit la signaler.
				if (!Dependency.IsNone())
				{
					Dependencies.Add(Dependency);
				}
			}
		}
		return Graph;
	}

	FString JoinNames(const TArray<FName>& Names)
	{
		TArray<FString> Parts;
		Parts.Reserve(Names.Num());
		for (const FName& Name : Names)
		{
			Parts.Add(Name.ToString());
		}
		return FString::Join(Parts, TEXT(", "));
	}

	bool FindCycleRecursive(
		const FCanonicalGraph& Graph,
		FName Node,
		TSet<FName>& Visiting,
		TSet<FName>& Visited,
		TArray<FName>& Path,
		TArray<FName>& OutCycle)
	{
		const TSet<FName>* Dependencies = Graph.Find(Node);
		if (Dependencies == nullptr)
		{
			return false;
		}

		Visiting.Add(Node);
		Path.Add(Node);

		for (const FName& Dependency : *Dependencies)
		{
			if (Visited.Contains(Dependency))
			{
				continue;
			}

			if (Visiting.Contains(Dependency))
			{
				// Cycle : on extrait la boucle depuis la premiere occurrence de la dependance.
				const int32 StartIndex = Path.IndexOfByKey(Dependency);
				OutCycle.Reset();
				for (int32 Index = FMath::Max(0, StartIndex); Index < Path.Num(); ++Index)
				{
					OutCycle.Add(Path[Index]);
				}
				OutCycle.Add(Dependency);
				return true;
			}

			if (FindCycleRecursive(Graph, Dependency, Visiting, Visited, Path, OutCycle))
			{
				return true;
			}
		}

		Path.Pop();
		Visiting.Remove(Node);
		Visited.Add(Node);
		return false;
	}
}

bool FScenoDependencyGraphUtils::ComputeActivationOrder(const TMap<FName, TArray<FName>>& InDependencies, TArray<FName>& OutOrder, FString& OutError)
{
	using namespace ScenoDependencyGraphPrivate;

	OutOrder.Reset();
	OutError.Reset();

	if (InDependencies.Num() == 0)
	{
		return true;
	}

	const FCanonicalGraph Graph = BuildCanonicalGraph(InDependencies);

	// Noeuds tries : la selection des noeuds "prets" reste deterministe.
	TArray<FName> Nodes;
	Graph.GetKeys(Nodes);
	Nodes.Sort(FNameLexicalLess());

	// 1. Verification des dependances declarees.
	TArray<FString> Missing;
	for (const FName& Node : Nodes)
	{
		for (const FName& Dependency : Graph.FindChecked(Node))
		{
			if (!Graph.Contains(Dependency))
			{
				Missing.Add(FString::Printf(TEXT("%s (requise par %s)"), *Dependency.ToString(), *Node.ToString()));
			}
		}
	}

	if (Missing.Num() > 0)
	{
		OutError = FString::Printf(
			TEXT("Dependance(s) manquante(s) : %s. Verifier que les plugins correspondants sont installes et compiles."),
			*FString::Join(Missing, TEXT(", ")));
		return false;
	}

	// 2. Tri topologique (Kahn).
	TMap<FName, int32> InDegree;
	InDegree.Reserve(Nodes.Num());

	TMap<FName, TArray<FName>> Dependents;
	Dependents.Reserve(Nodes.Num());

	for (const FName& Node : Nodes)
	{
		InDegree.Add(Node, Graph.FindChecked(Node).Num());
	}

	for (const FName& Node : Nodes)
	{
		for (const FName& Dependency : Graph.FindChecked(Node))
		{
			Dependents.FindOrAdd(Dependency).Add(Node);
		}
	}

	TSet<FName> Emitted;
	Emitted.Reserve(Nodes.Num());
	OutOrder.Reserve(Nodes.Num());

	while (OutOrder.Num() < Nodes.Num())
	{
		// Le plus petit nom parmi les noeuds sans dependance restante.
		FName Next = NAME_None;
		for (const FName& Node : Nodes)
		{
			if (!Emitted.Contains(Node) && InDegree.FindChecked(Node) == 0)
			{
				Next = Node;
				break;
			}
		}

		if (Next.IsNone())
		{
			TArray<FName> Cycle;
			const bool bHasCycle = FindCycle(InDependencies, Cycle);
			OutError = bHasCycle
				? FString::Printf(TEXT("Cycle de dependances detecte : %s. Le graphe est rejete."), *DescribeOrder(Cycle))
				: FString(TEXT("Graphe de dependances incoherent : aucun ordre d'activation possible."));
			OutOrder.Reset();
			return false;
		}

		Emitted.Add(Next);
		OutOrder.Add(Next);

		if (const TArray<FName>* DependentNodes = Dependents.Find(Next))
		{
			for (const FName& Dependent : *DependentNodes)
			{
				InDegree.FindChecked(Dependent) = FMath::Max(0, InDegree.FindChecked(Dependent) - 1);
			}
		}
	}

	return true;
}

bool FScenoDependencyGraphUtils::FindCycle(const TMap<FName, TArray<FName>>& InDependencies, TArray<FName>& OutCycle)
{
	using namespace ScenoDependencyGraphPrivate;

	OutCycle.Reset();

	if (InDependencies.Num() == 0)
	{
		return false;
	}

	const FCanonicalGraph Graph = BuildCanonicalGraph(InDependencies);

	TArray<FName> Nodes;
	Graph.GetKeys(Nodes);
	Nodes.Sort(FNameLexicalLess());

	TSet<FName> Visiting;
	TSet<FName> Visited;
	TArray<FName> Path;

	for (const FName& Node : Nodes)
	{
		if (Visited.Contains(Node))
		{
			continue;
		}

		if (FindCycleRecursive(Graph, Node, Visiting, Visited, Path, OutCycle))
		{
			return true;
		}
	}

	return false;
}

FString FScenoDependencyGraphUtils::DescribeOrder(const TArray<FName>& Order)
{
	if (Order.Num() == 0)
	{
		return FString(TEXT("(aucun)"));
	}

	return ScenoDependencyGraphPrivate::JoinNames(Order);
}
