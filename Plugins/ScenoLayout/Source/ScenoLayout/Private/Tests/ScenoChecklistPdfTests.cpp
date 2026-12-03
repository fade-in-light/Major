// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Checklist/ScenoChecklist.h"
#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "Layout/ScenoLayoutExport.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Repo/ScenoChecklistRepo.h"
#include "Repo/ScenoProjectRepo.h"

namespace
{
	FString MakeChecklistPdfDirectory(const TCHAR* Name)
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoLayout/Tests") /
			FString::Printf(TEXT("%s-%s"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return Directory;
	}
}

/**
 * Feuille de checklist : ce que le document dit de lui-meme (aide a la decision, pas une
 * certification), l'etat « pret / non pret », la signature nominative et les blocages.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoChecklistPdfTest,
	"Sceno.Checklist.Pdf",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoChecklistPdfTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeChecklistPdfDirectory(TEXT("checklist"));

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("checklist.db"), Error)))
	{
		AddError(Error);
		return false;
	}

	FScenoProjectRepo Projects(Database);
	FScenoProject Project;
	Project.Name = TEXT("Salle des fetes");
	if (!TestTrue(TEXT("projet cree"), Projects.Create(Project)))
	{
		Database.Close();
		return false;
	}

	FScenoChecklistRepo Checklists(Database);

	// 1. Revision signee et prete : le PDF doit le dire, avec le nom et la date.
	FScenoChecklistRun Sealed = ScenoChecklist::MakeRun(Project.Id, TEXT("Montage"), TEXT("Camille"), 5000);
	TestTrue(TEXT("item manuel"), ScenoChecklist::AddManualItem(Sealed, TEXT("Sorties"),
		TEXT("Extincteurs verifies"), true, Error));
	TestTrue(TEXT("item manuel conforme"), ScenoChecklist::SetItemState(Sealed,
		Sealed.Items.Last().Id, EScenoChecklistItemState::Pass, TEXT("Camille"),
		TEXT("deux RTO 2A au poste"), 5001, Error));
	TestTrue(TEXT("signature"), ScenoChecklist::Seal(Sealed, {}, TEXT("Camille"), 5002, Error));
	TestTrue(TEXT("revision ecrite"), Checklists.Create(Sealed));

	const FString SealedPath = Directory / TEXT("checklist-signee.pdf");
	ScenoLayoutExport::FScenoChecklistPdfSummary SealedSummary;
	TestTrue(TEXT("PDF signe ecrit"), ScenoLayoutExport::WriteChecklistPdf(Database, Sealed.Id,
		SealedPath, SealedSummary, Error));

	FString SealedPdf;
	TestTrue(TEXT("PDF signe relu"), FFileHelper::LoadFileToString(SealedPdf, *SealedPath));
	TestEqual(TEXT("une page"), SealedSummary.PageCount, 1);
	TestEqual(TEXT("items imprimes"), SealedSummary.ItemCount, 6);
	TestEqual(TEXT("aucun bloquant ouvert"), SealedSummary.BlockingOpen, 0);
	TestTrue(TEXT("pret a l'impression"), SealedSummary.bReady);
	TestTrue(TEXT("signature dans le PDF"), SealedSummary.bSealed);

	TestTrue(TEXT("titre"), SealedPdf.Contains(TEXT("CHECKLIST DE CONFORMITE")));
	TestTrue(TEXT("projet"), SealedPdf.Contains(TEXT("Salle des fetes")));
	TestTrue(TEXT("revision"), SealedPdf.Contains(TEXT("Revision R01")));
	TestTrue(TEXT("etat pret"), SealedPdf.Contains(TEXT("ETAT : PRET A OUVRIR")));
	TestTrue(TEXT("signataire"), SealedPdf.Contains(TEXT("Signee par Camille")));
	TestTrue(TEXT("avertissement"), SealedPdf.Contains(TEXT("pas une certification")));
	TestTrue(TEXT("preuve imprimee"), SealedPdf.Contains(TEXT("deux RTO 2A au poste")));
	TestTrue(TEXT("feuille A4"), SealedPdf.Contains(TEXT("/MediaBox [0 0 595.276 841.890]")));

	// 2. Brouillon avec une alerte : l'etat et les blocages doivent apparaitre.
	FScenoChecklistRun Draft = ScenoChecklist::MakeRun(Project.Id, TEXT("Montage"), TEXT("Noe"), 6000);
	FScenoValidationIssue Issue;
	Issue.RuleId = ScenoValidationRuleIds::DmxOverlap;
	Issue.Severity = EScenoValidationSeverity::Error;
	Issue.Message = TEXT("deux fixtures a l'adresse 12");
	ScenoChecklist::ApplyValidation(Draft, { Issue }, TEXT("Noe"), 6001);
	TestTrue(TEXT("brouillon ecrit"), Checklists.Create(Draft));

	const FString DraftPath = Directory / TEXT("checklist-brouillon.pdf");
	ScenoLayoutExport::FScenoChecklistPdfSummary DraftSummary;
	TestTrue(TEXT("PDF brouillon ecrit"), ScenoLayoutExport::WriteChecklistPdf(Database, Draft.Id,
		DraftPath, DraftSummary, Error));

	FString DraftPdf;
	TestTrue(TEXT("PDF brouillon relu"), FFileHelper::LoadFileToString(DraftPdf, *DraftPath));
	TestFalse(TEXT("non pret"), DraftSummary.bReady);
	TestFalse(TEXT("non signe"), DraftSummary.bSealed);
	TestTrue(TEXT("bloquant ouvert"), DraftSummary.BlockingOpen >= 1);
	TestTrue(TEXT("etat non pret imprime"), DraftPdf.Contains(TEXT("ETAT : NON PRET")));
	TestTrue(TEXT("mention brouillon"), DraftPdf.Contains(TEXT("Non signee")));
	TestTrue(TEXT("blocages imprimes"), DraftPdf.Contains(TEXT("Blocages :")));

	// 3. Checklist inconnue : erreur explicite, pas de fichier muet.
	const FString MissingPath = Directory / TEXT("absente.pdf");
	ScenoLayoutExport::FScenoChecklistPdfSummary MissingSummary;
	TestFalse(TEXT("checklist inconnue refusee"), ScenoLayoutExport::WriteChecklistPdf(Database,
		TEXT("inexistant"), MissingPath, MissingSummary, Error));
	TestTrue(TEXT("motif du refus"), Error.Contains(TEXT("introuvable")));
	TestFalse(TEXT("aucun fichier ecrit"), IFileManager::Get().FileExists(*MissingPath));

	AddInfo(FString::Printf(TEXT("Checklist PDF : %d page(s), etat %s, blocages %d"),
		SealedSummary.PageCount, SealedSummary.bReady ? TEXT("pret") : TEXT("non pret"),
		DraftSummary.BlockingOpen));

	Database.Close();
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
