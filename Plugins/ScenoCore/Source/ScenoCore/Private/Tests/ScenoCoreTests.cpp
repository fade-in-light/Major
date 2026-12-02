// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "FScenoExtensionManager.h"
#include "FScenoServiceRegistry.h"
#include "ScenoDependencyGraph.h"
#include "FScenoEntityRegistry.h"
#include "FScenoOctree.h"
#include "FScenoOptics.h"
#include "Laser/ScenoLaserShow.h"
#include "Safety/ScenoSafetyZone.h"
#include "Laser/IldaParser.h"

namespace ScenoCoreTest
{
	static const FName NodeA(TEXT("ScenoTest.A"));
	static const FName NodeB(TEXT("ScenoTest.B"));
	static const FName NodeC(TEXT("ScenoTest.C"));
	static const FName NodeMissing(TEXT("ScenoTest.Missing"));

	static const FName HelloExtensionId(TEXT("ScenoHelloExtension"));
	static const FName HelloServiceId(TEXT("ScenoHelloService"));

	static const FName ServiceOwner(TEXT("ScenoTest.Owner"));

	/** Service C++ de test (type non-UObject). */
	struct FTestService
	{
		int32 Value = 42;
	};

	/** Autre type, pour verifier le refus de resolution croisee. */
	struct FOtherTestService
	{
		float Value = 1.0f;
	};

	static const FName TestServiceId(TEXT("ScenoTest.Service"));
}

/** Le tri topologique place les dependances avant leurs dependantes. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoTopologicalSortTest,
	"Sceno.Core.DependencyGraph.TopologicalSort",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoTopologicalSortTest::RunTest(const FString& Parameters)
{
	using namespace ScenoCoreTest;

	// A depend de B, B depend de C.
	TMap<FName, TArray<FName>> Graph;
	Graph.Add(NodeA, { NodeB });
	Graph.Add(NodeB, { NodeC });
	Graph.Add(NodeC, {});

	TArray<FName> Order;
	FString Error;
	TestTrue(TEXT("Un graphe acyclique produit un ordre"), FScenoDependencyGraphUtils::ComputeActivationOrder(Graph, Order, Error));
	TestEqual(TEXT("Trois noeuds ordonnes"), Order.Num(), 3);
	TestEqual(TEXT("Message d'erreur vide"), Error, FString());

	if (Order.Num() == 3)
	{
		TestTrue(TEXT("B avant A"), Order.IndexOfByKey(NodeB) < Order.IndexOfByKey(NodeA));
		TestTrue(TEXT("C avant B"), Order.IndexOfByKey(NodeC) < Order.IndexOfByKey(NodeB));
	}

	// L'ordre est deterministe : deux calculs successifs donnent le meme resultat.
	TArray<FName> SecondOrder;
	FString SecondError;
	FScenoDependencyGraphUtils::ComputeActivationOrder(Graph, SecondOrder, SecondError);
	TestTrue(TEXT("Ordre deterministe"), Order == SecondOrder);

	return true;
}

/** Un cycle A -> B -> A est detecte et rejete avec un message explicite. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoCycleDetectionTest,
	"Sceno.Core.DependencyGraph.CycleDetected",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoCycleDetectionTest::RunTest(const FString& Parameters)
{
	using namespace ScenoCoreTest;

	TMap<FName, TArray<FName>> Graph;
	Graph.Add(NodeA, { NodeB });
	Graph.Add(NodeB, { NodeA });

	TArray<FName> Order;
	FString Error;
	TestFalse(TEXT("Le cycle est rejete"), FScenoDependencyGraphUtils::ComputeActivationOrder(Graph, Order, Error));
	TestEqual(TEXT("Aucun ordre produit"), Order.Num(), 0);
	TestTrue(TEXT("Le message mentionne un cycle"), Error.Contains(TEXT("Cycle")));
	TestTrue(TEXT("Le message cite le noeud A"), Error.Contains(NodeA.ToString()));
	TestTrue(TEXT("Le message cite le noeud B"), Error.Contains(NodeB.ToString()));

	TArray<FName> Cycle;
	TestTrue(TEXT("Le cycle est localise"), FScenoDependencyGraphUtils::FindCycle(Graph, Cycle));
	TestTrue(TEXT("Le cycle contient au moins deux noeuds"), Cycle.Num() >= 2);

	return true;
}

/** Une dependance declaree mais absente du graphe est signalee explicitement. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoMissingDependencyTest,
	"Sceno.Core.DependencyGraph.MissingDependency",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoMissingDependencyTest::RunTest(const FString& Parameters)
{
	using namespace ScenoCoreTest;

	TMap<FName, TArray<FName>> Graph;
	Graph.Add(NodeA, { NodeMissing });

	TArray<FName> Order;
	FString Error;
	TestFalse(TEXT("Dependance manquante : ordre refuse"), FScenoDependencyGraphUtils::ComputeActivationOrder(Graph, Order, Error));
	TestEqual(TEXT("Aucun ordre produit"), Order.Num(), 0);
	TestTrue(TEXT("Le message cite la dependance absente"), Error.Contains(NodeMissing.ToString()));
	TestTrue(TEXT("Le message cite la dependante"), Error.Contains(NodeA.ToString()));

	return true;
}

/** Registre : unicite, resolution typee, refus de type croise, nettoyage par proprietaire. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoServiceRegistryTest,
	"Sceno.Core.ServiceRegistry.Lifecycle",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoServiceRegistryTest::RunTest(const FString& Parameters)
{
	using namespace ScenoCoreTest;

	FScenoServiceRegistry Registry;
	Registry.Reset();

	// Les refus ci-dessous sont volontaires : le framework d'automation doit les attendre,
	// sinon ils sont comptes comme des echecs du test.
	AddExpectedErrorPlain(TEXT("remplacement interdit"), EAutomationExpectedErrorFlags::Contains, 1);
	AddExpectedErrorPlain(TEXT("type incompatible"), EAutomationExpectedErrorFlags::Contains, 1);
	AddExpectedMessagePlain(TEXT("Retrait impossible"), EAutomationExpectedMessageFlags::Contains, 1);

	TSharedRef<FTestService> Service = MakeShared<FTestService>();
	Service->Value = 7;

	Registry.SetCurrentOwner(ServiceOwner);
	TestTrue(TEXT("Enregistrement du service"), Registry.RegisterService(TestServiceId, Service));
	TestTrue(TEXT("Le service est present"), Registry.Contains(TestServiceId));
	TestEqual(TEXT("Un seul service"), Registry.Num(), 1);
	TestEqual(TEXT("Un service pour le proprietaire"), Registry.NumServicesOwnedBy(ServiceOwner), 1);

	TestFalse(TEXT("Remplacement implicite interdit"), Registry.RegisterService(TestServiceId, MakeShared<FTestService>()));

	TSharedPtr<FTestService> Resolved = Registry.ResolveService<FTestService>(TestServiceId);
	TestTrue(TEXT("Le service se resout"), Resolved.IsValid());
	if (Resolved.IsValid())
	{
		TestEqual(TEXT("La valeur transportee est conservee"), Resolved->Value, 7);
	}

	TestFalse(TEXT("Resolution avec un type incompatible refusee"), Registry.ResolveService<FOtherTestService>(TestServiceId).IsValid());
	TestFalse(TEXT("Service inconnu absent"), Registry.ResolveService<FTestService>(NAME_None).IsValid());

	Registry.SetCurrentOwner(NAME_None);
	TestEqual(TEXT("Retrait des services du proprietaire"), Registry.UnregisterServicesOwnedBy(ServiceOwner), 1);
	TestEqual(TEXT("Registre vide"), Registry.Num(), 0);
	TestFalse(TEXT("Retrait d'un service absent"), Registry.UnregisterService(TestServiceId));

	return true;
}

/** Cycle de vie complet d'une extension reelle : chargement, service, dechargement, rechargement. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoHotLoadTest,
	"Sceno.Core.Extension.HotLoadUnload",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoHotLoadTest::RunTest(const FString& Parameters)
{
	using namespace ScenoCoreTest;

	FScenoExtensionManager& Manager = FScenoExtensionManager::Get();

	FString Error;
	Manager.Initialize(&Error);

	if (!Manager.GetDiscoveredExtensions().Contains(HelloExtensionId))
	{
		AddWarning(TEXT("ScenoHelloExtension non decouverte (plugin non compile) : test ignore."));
		return true;
	}

	TestTrue(TEXT("Graphe sans erreur"), Manager.GetLastGraphError().IsEmpty());

	TestTrue(TEXT("Premier chargement"), Manager.LoadExtension(HelloExtensionId, &Error));
	TestTrue(TEXT("Extension active"), Manager.IsExtensionActive(HelloExtensionId));
	TestTrue(TEXT("Service publie"), Manager.GetServiceRegistry().Contains(HelloServiceId));
	TestTrue(TEXT("Version declaree"), Manager.GetExtensionVersion(HelloExtensionId, Error));

	TestTrue(TEXT("Dechargement"), Manager.UnloadExtension(HelloExtensionId, &Error));
	TestFalse(TEXT("Extension inactive"), Manager.IsExtensionActive(HelloExtensionId));
	TestFalse(TEXT("Service retire"), Manager.GetServiceRegistry().Contains(HelloServiceId));

	TestTrue(TEXT("Rechargement a chaud"), Manager.LoadExtension(HelloExtensionId, &Error));
	TestTrue(TEXT("Extension reactive"), Manager.IsExtensionActive(HelloExtensionId));
	TestTrue(TEXT("Service re-publie"), Manager.GetServiceRegistry().Contains(HelloServiceId));

	return true;
}

/** Registre d'entites : creation, hierarchie, transform, cycle refuse. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoEntityRegistryTest,
	"Sceno.Scene.EntityRegistry.Lifecycle",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoEntityRegistryTest::RunTest(const FString& Parameters)
{
	FScenoEntityRegistry Registry;

	AddExpectedErrorPlain(TEXT("Cycle parent/enfant refuse"), EAutomationExpectedErrorFlags::Contains, 1);

	FScenoTransform RootT;
	RootT.Location = FVector(100.f, 0.f, 0.f);
	const FScenoEntityId Root = Registry.Create(RootT);
	TestTrue(TEXT("Entite racine valide"), Root.IsValid());
	TestEqual(TEXT("Une entite"), Registry.Num(), 1);

	FScenoTransform ChildT;
	ChildT.Location = FVector(0.f, 50.f, 0.f);
	const FScenoEntityId Child = Registry.Create(ChildT, Root);
	TestTrue(TEXT("Enfant cree"), Child.IsValid());

	const FTransform WorldChild = Registry.GetWorldTransform(Child);
	TestTrue(TEXT("Transform monde cumule X"), FMath::IsNearlyEqual(WorldChild.GetLocation().X, 100.f));
	TestTrue(TEXT("Transform monde cumule Y"), FMath::IsNearlyEqual(WorldChild.GetLocation().Y, 50.f));

	// Cycle refuse.
	TestFalse(TEXT("Cycle parent/enfant refuse"), Registry.SetParent(Root, Child));

	// Suppression recursive.
	Registry.Destroy(Root);
	TestEqual(TEXT("Tout supprime"), Registry.Num(), 0);
	TestFalse(TEXT("Enfant invalide apres suppression"), Registry.IsValid(Child));

	return true;
}

/** Octree : insertion et requete sphere. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoOctreeTest,
	"Sceno.Scene.Octree.Query",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoOctreeTest::RunTest(const FString& Parameters)
{
	FScenoOctree Tree(FBox(FVector(-1000.f), FVector(1000.f)));

	const FScenoEntityId A{ 1 }, B{ 2 }, C{ 3 };
	Tree.Insert(A, FVector(0.f, 0.f, 0.f));
	Tree.Insert(B, FVector(10.f, 0.f, 0.f));
	Tree.Insert(C, FVector(500.f, 0.f, 0.f));
	TestEqual(TEXT("3 items"), Tree.Num(), 3);

	TArray<FScenoEntityId> Result;
	Tree.QuerySphere(FVector::ZeroVector, 20.f, Result);
	TestEqual(TEXT("2 dans la sphere"), Result.Num(), 2);

	Tree.Remove(B);
	TestEqual(TEXT("2 apres retrait"), Tree.Num(), 2);

	return true;
}

/** Parseur CSV laser : conservation des points et de la couleur. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoLaserCsvParseTest,
	"Sceno.Laser.CsvParse",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoLaserCsvParseTest::RunTest(const FString& Parameters)
{
	FScenoLaserShow Show;
	FString Error;
	const FString Csv = TEXT("0.1,0.2,1,0,0\n0.3,0.4,0,1,0,0.5\n");
	TestTrue(TEXT("CSV parse OK"), FScenoIldaParser::ParseCsv(Csv, Show, &Error));
	TestEqual(TEXT("Une frame"), Show.Frames.Num(), 1);
	if (Show.Frames.Num() == 1)
	{
		TestEqual(TEXT("2 points"), Show.Frames[0].Points.Num(), 2);
		TestTrue(TEXT("Couleur rouge"), FMath::IsNearlyEqual(Show.Frames[0].Points[0].Color.R, 1.f));
		TestTrue(TEXT("Intensite 0.5"), FMath::IsNearlyEqual(Show.Frames[0].Points[1].Intensity, 0.5f));
	}
	return true;
}

/** Lecteur laser : seek et frame courante. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoLaserPlayerTest,
	"Sceno.Laser.Player.Seek",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoLaserPlayerTest::RunTest(const FString& Parameters)
{
	FScenoLaserShow Show;
	FScenoLaserFrame Frame;
	FScenoLaserPoint P; P.Galvo = FVector2D(0.5f, -0.5f);
	Frame.Points.Add(P);
	Frame.DurationMs = 16.666f;
	Show.Frames.Add(Frame);
	Show.Fps = 60.f;

	FScenoLaserPlayer Player;
	Player.SetShow(Show);
	Player.Seek(0.f);
	TestTrue(TEXT("Frame courante valide"), Player.GetCurrentFrame() != nullptr);
	TestEqual(TEXT("Index 0"), Player.GetCurrentFrameIndex(), 0);
	Player.Seek(10.f);
	TestTrue(TEXT("Termine apres la duree"), Player.IsFinished());
	return true;
}

/** Interlock de securite : effet en zone publique bloque. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoSafetyInterlockTest,
	"Sceno.Safety.Interlock",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoSafetyInterlockTest::RunTest(const FString& Parameters)
{
	TArray<FScenoSafetyZone> Zones;
	FScenoSafetyZone PublicZone;
	PublicZone.Name = TEXT("Public");
	PublicZone.Type = EScenoSafetyZoneType::Public;
	PublicZone.Center = FVector::ZeroVector;
	PublicZone.HalfExtents = FVector(500.f);
	Zones.Add(PublicZone);

	FString Reason;
	TestFalse(TEXT("Effet dans la zone publique bloque"), ScenoCheckSafetyInterlock(Zones, FVector(10.f, 10.f, 10.f), 50.f, &Reason));
	TestTrue(TEXT("Raison non vide"), !Reason.IsEmpty());
	TestTrue(TEXT("Effet loin autorise"), ScenoCheckSafetyInterlock(Zones, FVector(2000.f, 0.f, 0.f), 50.f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoOpticsMappingTest,
	"Sceno.Optics.GdtfMapping",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoOpticsMappingTest::RunTest(const FString& Parameters)
{
	FScenoOptics O;
	TestTrue(TEXT("zoom reconnu"), O.SetFromGdtfAttribute(FName(TEXT("Zoom")), 0.5f));
	TestTrue(TEXT("zoom applique"), FMath::IsNearlyEqual(O.Zoom, 0.5f));
	TestTrue(TEXT("frost reconnu"), O.SetFromGdtfAttribute(FName(TEXT("Frost")), 0.75f));
	TestTrue(TEXT("iris reconnu"), O.SetFromGdtfAttribute(FName(TEXT("Iris")), 0.25f));
	TestTrue(TEXT("gobo nom reconnu"), O.SetFromGdtfAttribute(FName(TEXT("Gobo1")), FName(TEXT("Rotating"))));
	TestFalse(TEXT("inconnu refuse"), O.SetFromGdtfAttribute(FName(TEXT("FooBar")), 1.f));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
