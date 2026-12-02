// Copyright Epic Games, Inc. All Rights Reserved.

#include "Panels/SScenoPanels.h"

#include "HAL/PlatformTime.h"
#include "MVR/ScenoMvrImporter.h"
#include "MVR/ScenoMvrPreview.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

DEFINE_LOG_CATEGORY_STATIC(LogScenoPanels, Log, All);

namespace
{
	const FLinearColor TextColor(0.86f, 0.87f, 0.89f);
	const FLinearColor MutedColor(0.62f, 0.64f, 0.68f);
	const FLinearColor AccentColor(0.42f, 0.72f, 0.95f);

	TSharedRef<SWidget> Label(const FString& Text, const FLinearColor& Color, int32 Size = 11)
	{
		return SNew(STextBlock)
			.Text(FText::FromString(Text))
			.ColorAndOpacity(FSlateColor(Color))
			.Font(FCoreStyle::GetDefaultFontStyle("Regular", Size));
	}

	TSharedRef<SWidget> Action(const FString& Text, FOnClicked OnClicked, bool bPrimary = false)
	{
		return SNew(SButton)
			.ContentPadding(FMargin(10.0, 5.0))
			.OnClicked(OnClicked)
			[
				Label(Text, bPrimary ? FLinearColor(0.08f, 0.10f, 0.12f) : TextColor, 11)
			];
	}
}

void SSCenoPanels::Construct(const FArguments& InArgs)
{
	Workspace = InArgs._Workspace;
	MvrPath = InArgs._InitialMvrPath;
	RefreshFromWorkspace();

	ChildSlot
	[
		SNew(SBorder)
		.Padding(16.0f)
		.BorderImage(FCoreStyle::Get().GetBrush("ToolPanel.GroupBorder"))
		[
			SNew(SVerticalBox)

			+ SVerticalBox::Slot().AutoHeight().Padding(0.0, 0.0, 0.0, 2.0)
			[
				Label(TEXT("ScenoSuite — Accessoires (E15) et import MVR (E13)"), TextColor, 15)
			]

			+ SVerticalBox::Slot().AutoHeight().Padding(0.0, 0.0, 0.0, 10.0)
			[
				Label(TEXT("Bibliothèque du projet, affectation par emplacement, aperçu avant import."),
					MutedColor, 10)
			]

			+ SVerticalBox::Slot().AutoHeight().Padding(0.0, 0.0, 0.0, 10.0)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().Padding(0.0, 0.0, 6.0, 0.0)
				[
					SNew(SButton)
					.ContentPadding(FMargin(12.0, 6.0))
					.OnClicked(FOnClicked::CreateSP(this, &SSCenoPanels::OnSelectAccessoryTab))
					[ Label(TEXT("Accessoires"), AccentColor) ]
				]
				+ SHorizontalBox::Slot().AutoWidth()
				[
					SNew(SButton)
					.ContentPadding(FMargin(12.0, 6.0))
					.OnClicked(FOnClicked::CreateSP(this, &SSCenoPanels::OnSelectMvrTab))
					[ Label(TEXT("Import MVR"), AccentColor) ]
				]
			]

			+ SVerticalBox::Slot().FillHeight(1.0f)
			[
				SAssignNew(Tabs, SWidgetSwitcher)

				// --- onglet accessoires ------------------------------------------------
				+ SWidgetSwitcher::Slot()
				[
					SNew(SVerticalBox)

					+ SVerticalBox::Slot().AutoHeight().Padding(0.0, 0.0, 0.0, 8.0)
					[
						SAssignNew(AccessorySummary, STextBlock)
						.ColorAndOpacity(FSlateColor(MutedColor))
					]

					+ SVerticalBox::Slot().AutoHeight().Padding(0.0, 0.0, 0.0, 8.0)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0.0, 0.0, 6.0, 0.0)
						[
							Action(TEXT("+ Gobo breakup"), FOnClicked::CreateSP(this, &SSCenoPanels::OnCreateGobo), true)
						]
						+ SHorizontalBox::Slot().AutoWidth().Padding(0.0, 0.0, 6.0, 0.0)
						[
							Action(TEXT("+ Gélatine 1/2 CTB"), FOnClicked::CreateSP(this, &SSCenoPanels::OnCreateGel), true)
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							Action(TEXT("+ Diffuseur 40°"), FOnClicked::CreateSP(this, &SSCenoPanels::OnCreateDiffuser), true)
						]
					]

					+ SVerticalBox::Slot().FillHeight(1.0f)
					[
						SNew(SHorizontalBox)

						+ SHorizontalBox::Slot().FillWidth(0.55f).Padding(0.0, 0.0, 10.0, 0.0)
						[
							SNew(SBorder)
							.Padding(8.0f)
							.BorderImage(FCoreStyle::Get().GetBrush("ToolPanel.DarkGroupBorder"))
							[
								SNew(SScrollBox)
								+ SScrollBox::Slot()
								[
									SAssignNew(AccessoryList, SVerticalBox)
								]
							]
						]

						+ SHorizontalBox::Slot().FillWidth(0.45f)
						[
							SNew(SVerticalBox)
							+ SVerticalBox::Slot().AutoHeight()
							[
								SAssignNew(AccessoryDetails, STextBlock)
								.ColorAndOpacity(FSlateColor(TextColor))
								.AutoWrapText(true)
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.0, 10.0)
							[
								SNew(SSeparator)
							]
							+ SVerticalBox::Slot().AutoHeight()
							[
								Label(TEXT("Poser sur la fixture sélectionnée"), MutedColor, 10)
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.0, 4.0)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().Padding(0.0, 0.0, 6.0, 0.0)
								[
									SNew(SButton)
									.ContentPadding(FMargin(8.0, 4.0))
									.OnClicked(FOnClicked::CreateSP(this, &SSCenoPanels::OnSelectFixture, 0))
									[ Label(TEXT("Fixture 1"), TextColor, 10) ]
								]
								+ SHorizontalBox::Slot().AutoWidth().Padding(0.0, 0.0, 6.0, 0.0)
								[
									SNew(SButton)
									.ContentPadding(FMargin(8.0, 4.0))
									.OnClicked(FOnClicked::CreateSP(this, &SSCenoPanels::OnSelectFixture, 1))
									[ Label(TEXT("Fixture 2"), TextColor, 10) ]
								]
								+ SHorizontalBox::Slot().AutoWidth()
								[
									SNew(SButton)
									.ContentPadding(FMargin(8.0, 4.0))
									.OnClicked(FOnClicked::CreateSP(this, &SSCenoPanels::OnSelectFixture, 2))
									[ Label(TEXT("Fixture 3"), TextColor, 10) ]
								]
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.0, 8.0, 0.0, 4.0)
							[
								Label(TEXT("Emplacement"), MutedColor, 10)
							]
							+ SVerticalBox::Slot().AutoHeight()
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().Padding(0.0, 0.0, 6.0, 0.0)
								[
									SNew(SButton)
									.ContentPadding(FMargin(8.0, 4.0))
									.OnClicked(FOnClicked::CreateSP(this, &SSCenoPanels::OnSelectSlot, 1))
									[ Label(TEXT("1"), TextColor, 10) ]
								]
								+ SHorizontalBox::Slot().AutoWidth().Padding(0.0, 0.0, 6.0, 0.0)
								[
									SNew(SButton)
									.ContentPadding(FMargin(8.0, 4.0))
									.OnClicked(FOnClicked::CreateSP(this, &SSCenoPanels::OnSelectSlot, 2))
									[ Label(TEXT("2"), TextColor, 10) ]
								]
								+ SHorizontalBox::Slot().AutoWidth().Padding(0.0, 0.0, 6.0, 0.0)
								[
									SNew(SButton)
									.ContentPadding(FMargin(8.0, 4.0))
									.OnClicked(FOnClicked::CreateSP(this, &SSCenoPanels::OnSelectSlot, 3))
									[ Label(TEXT("3"), TextColor, 10) ]
								]
								+ SHorizontalBox::Slot().AutoWidth()
								[
									SNew(SButton)
									.ContentPadding(FMargin(8.0, 4.0))
									.OnClicked(FOnClicked::CreateSP(this, &SSCenoPanels::OnSelectSlot, 4))
									[ Label(TEXT("4"), TextColor, 10) ]
								]
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.0, 10.0, 0.0, 0.0)
							[
								SNew(SHorizontalBox)
								+ SHorizontalBox::Slot().AutoWidth().Padding(0.0, 0.0, 6.0, 0.0)
								[
									Action(TEXT("Poser"), FOnClicked::CreateSP(this, &SSCenoPanels::OnAssign), true)
								]
								+ SHorizontalBox::Slot().AutoWidth()
								[
									Action(TEXT("Vider l'emplacement"), FOnClicked::CreateSP(this, &SSCenoPanels::OnClearSlot))
								]
							]
							+ SVerticalBox::Slot().AutoHeight().Padding(0.0, 6.0, 0.0, 0.0)
							[
								Action(TEXT("Supprimer la fiche"), FOnClicked::CreateSP(this, &SSCenoPanels::OnDeleteAccessory))
							]
						]
					]

					+ SVerticalBox::Slot().AutoHeight().Padding(0.0, 8.0, 0.0, 0.0)
					[
						SAssignNew(StatusLine, STextBlock)
						.ColorAndOpacity(FSlateColor(AccentColor))
						.Text_Lambda([this]()
						{
							return FText::FromString(Workspace.IsValid()
								? Workspace->GetStatus()
								: FString(TEXT("Aucun projet ouvert.")));
						})
					]
				]

				// --- onglet import MVR -------------------------------------------------
				+ SWidgetSwitcher::Slot()
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0, 0.0, 0.0, 6.0)
					[
						Label(TEXT("Fichier .mvr à lire"), MutedColor, 10)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0, 0.0, 0.0, 6.0)
					[
						SNew(SEditableTextBox)
						.Text(FText::FromString(MvrPath))
						.OnTextCommitted(this, &SSCenoPanels::OnMvrPathCommitted)
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.0, 0.0, 0.0, 10.0)
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot().AutoWidth().Padding(0.0, 0.0, 6.0, 0.0)
						[
							Action(TEXT("Analyser"), FOnClicked::CreateSP(this, &SSCenoPanels::OnAnalyzeMvr), true)
						]
						+ SHorizontalBox::Slot().AutoWidth()
						[
							Action(TEXT("Importer"), FOnClicked::CreateSP(this, &SSCenoPanels::OnImportMvr))
						]
					]
					+ SVerticalBox::Slot().FillHeight(1.0f)
					[
						SNew(SBorder)
						.Padding(8.0f)
						.BorderImage(FCoreStyle::Get().GetBrush("ToolPanel.DarkGroupBorder"))
						[
							SNew(SScrollBox)
							+ SScrollBox::Slot()
							[
								SAssignNew(MvrResultText, STextBlock)
								.ColorAndOpacity(FSlateColor(TextColor))
								.Font(FCoreStyle::GetDefaultFontStyle("Mono", 10))
								.AutoWrapText(true)
							]
						]
					]
				]
			]
		]
	];

	// Les widgets viennent d'exister : premier remplissage de la liste et des resumes.
	RefreshFromWorkspace();
}

void SSCenoPanels::RefreshFromWorkspace()
{
	if (AccessoryList.IsValid())
	{
		AccessoryList->ClearChildren();
	}

	if (!Workspace.IsValid() || !Workspace->IsOpen())
	{
		if (AccessoryList.IsValid())
		{
			AccessoryList->AddSlot().AutoHeight()
			[
				Label(TEXT("Aucun projet ouvert : base de démonstration indisponible."), MutedColor)
			];
		}
		return;
	}

	Data = Workspace->GetData();

	if (SelectedAccessoryId.IsEmpty() && Data.Rows.Num() > 0)
	{
		SelectedAccessoryId = Data.Rows[0].Id;
	}
	if (!Data.Fixtures.IsValidIndex(SelectedFixtureIndex) && Data.Fixtures.Num() > 0)
	{
		SelectedFixtureIndex = 0;
	}

	if (AccessoryList.IsValid())
	{
		for (const FScenoAccessoryPanelRow& Row : Data.Rows)
		{
			AccessoryList->AddSlot().AutoHeight().Padding(0.0, 1.0)
			[
				MakeAccessoryRow(Row)
			];
		}
	}

	if (AccessorySummary.IsValid())
	{
		AccessorySummary->SetText(FText::FromString(FString::Printf(
			TEXT("%d fiches · %d emplacement(s) occupé(s) sur %d fixture(s) · %d portent un accessoire"),
			Data.AccessoryCount, Data.AssignedSlots, Data.Fixtures.Num(), Data.FixturesWithAccessory)));
	}

	if (AccessoryDetails.IsValid())
	{
		const FScenoAccessoryPanelRow* Row = Data.Rows.FindByPredicate(
			[this](const FScenoAccessoryPanelRow& Candidate) { return Candidate.Id == SelectedAccessoryId; });

		if (Row == nullptr)
		{
			AccessoryDetails->SetText(FText::FromString(TEXT("Sélectionnez une fiche dans la bibliothèque.")));
		}
		else
		{
			const FString FixtureLabel = Data.Fixtures.IsValidIndex(SelectedFixtureIndex)
				? Data.Fixtures[SelectedFixtureIndex].Label
				: FString(TEXT("(aucune fixture)"));

			AccessoryDetails->SetText(FText::FromString(FString::Printf(
				TEXT("%s\n%s · %s\n%s\n%d fixture(s) la portent\n\nFixture %d : %s\nEmplacement %d"),
				*Row->Name, *Row->Kind, *Row->Reference, *Row->Details, Row->Uses,
				SelectedFixtureIndex + 1, *FixtureLabel, SelectedSlot)));
		}
	}
}

TSharedRef<SWidget> SSCenoPanels::MakeAccessoryRow(const FScenoAccessoryPanelRow& Row)
{
	const bool bSelected = Row.Id == SelectedAccessoryId;
	return SNew(SButton)
		.ContentPadding(FMargin(8.0, 5.0))
		.OnClicked(FOnClicked::CreateSP(this, &SSCenoPanels::OnSelectAccessory, Row.Id))
		[
			Label(FString::Printf(TEXT("%s%s  —  %s · %s · %s"),
				bSelected ? TEXT("▶ ") : TEXT("   "), *Row.Name, *Row.Kind, *Row.Reference, *Row.Details),
				bSelected ? AccentColor : TextColor, 10)
		];
}

void SSCenoPanels::ShowMvrTab()
{
	OnSelectMvrTab();
}

void SSCenoPanels::AnalyzeCurrentMvr()
{
	Analyze(MvrPath, false);
}

FReply SSCenoPanels::OnSelectAccessoryTab()
{
	if (Tabs.IsValid())
	{
		Tabs->SetActiveWidgetIndex(0);
	}
	return FReply::Handled();
}

FReply SSCenoPanels::OnSelectMvrTab()
{
	if (Tabs.IsValid())
	{
		Tabs->SetActiveWidgetIndex(1);
	}
	return FReply::Handled();
}

FReply SSCenoPanels::OnSelectAccessory(FString AccessoryId)
{
	SelectedAccessoryId = MoveTemp(AccessoryId);
	RefreshFromWorkspace();
	return FReply::Handled();
}

FReply SSCenoPanels::OnSelectFixture(int32 FixtureIndex)
{
	SelectedFixtureIndex = FixtureIndex;
	RefreshFromWorkspace();
	return FReply::Handled();
}

FReply SSCenoPanels::OnSelectSlot(int32 Slot)
{
	SelectedSlot = Slot;
	RefreshFromWorkspace();
	return FReply::Handled();
}

FReply SSCenoPanels::OnCreateGobo()
{
	FString Error;
	if (Workspace.IsValid())
	{
		Workspace->CreateAccessory(EScenoAccessoryKind::Gobo,
			FString::Printf(TEXT("Breakup %d"), Data.Rows.Num() + 1), TEXT("R311"),
			0.7, 0.0, 0.0, Error);
	}
	RefreshFromWorkspace();
	return FReply::Handled();
}

FReply SSCenoPanels::OnCreateGel()
{
	FString Error;
	if (Workspace.IsValid())
	{
		Workspace->CreateAccessory(EScenoAccessoryKind::Gel,
			FString::Printf(TEXT("Gélatine %d"), Data.Rows.Num() + 1), TEXT("L201"),
			0.5, -68.0, 0.0, Error);
	}
	RefreshFromWorkspace();
	return FReply::Handled();
}

FReply SSCenoPanels::OnCreateDiffuser()
{
	FString Error;
	if (Workspace.IsValid())
	{
		Workspace->CreateAccessory(EScenoAccessoryKind::Diffuser,
			FString::Printf(TEXT("Diffuseur %d"), Data.Rows.Num() + 1), TEXT("D40"),
			0.85, 0.0, 40.0, Error);
	}
	RefreshFromWorkspace();
	return FReply::Handled();
}

FReply SSCenoPanels::OnAssign()
{
	FString Error;
	if (Workspace.IsValid() && Data.Fixtures.IsValidIndex(SelectedFixtureIndex))
	{
		Workspace->Assign(SelectedAccessoryId, SelectedSlot,
			Data.Fixtures[SelectedFixtureIndex].Id, Error);
	}
	RefreshFromWorkspace();
	return FReply::Handled();
}

FReply SSCenoPanels::OnClearSlot()
{
	FString Error;
	if (Workspace.IsValid() && Data.Fixtures.IsValidIndex(SelectedFixtureIndex))
	{
		Workspace->ClearSlot(SelectedSlot, Data.Fixtures[SelectedFixtureIndex].Id, Error);
	}
	RefreshFromWorkspace();
	return FReply::Handled();
}

FReply SSCenoPanels::OnDeleteAccessory()
{
	FString Error;
	if (Workspace.IsValid() && !SelectedAccessoryId.IsEmpty())
	{
		Workspace->DeleteAccessory(SelectedAccessoryId, Error);
		SelectedAccessoryId.Reset();
	}
	RefreshFromWorkspace();
	return FReply::Handled();
}

void SSCenoPanels::OnMvrPathCommitted(const FText& Text, ETextCommit::Type CommitType)
{
	MvrPath = Text.ToString();
}

FReply SSCenoPanels::OnAnalyzeMvr()
{
	Analyze(MvrPath, false);
	return FReply::Handled();
}

FReply SSCenoPanels::OnImportMvr()
{
	Analyze(MvrPath, true);
	RefreshFromWorkspace();
	return FReply::Handled();
}

void SSCenoPanels::Analyze(const FString& Path, bool bAlsoImport)
{
	if (MvrResultText.IsValid())
	{
		MvrResultText->SetText(FText::FromString(TEXT("Lecture…")));
	}

	if (!Workspace.IsValid() || !Workspace->IsOpen())
	{
		MvrResult = TEXT("Aucun projet ouvert.");
		return;
	}

	FScenoDatabase* Database = Workspace->GetDatabase();
	TArray<FScenoFixtureTypeRow> Types;
	FScenoFixtureRepo(*Database).ListTypes(Types);

	TArray<FString> KnownNames;
	for (const FScenoFixtureTypeRow& Type : Types)
	{
		KnownNames.Add(Type.Name);
	}

	const FScenoMvrPreview Preview = ScenoMvrPreview::Analyze(Path, KnownNames);
	if (!Preview.bSucceeded)
	{
		MvrResult = Preview.Summary();
	}
	else
	{
		FString Text = FString::Printf(TEXT("%s\n\n"), *Preview.Summary());
		for (const FScenoMvrPreviewSpec& Spec : Preview.Specs)
		{
			Text += FString::Printf(TEXT("%s × %d%s\n"),
				*Spec.Spec, Spec.Count, Spec.bKnown ? TEXT("") : TEXT("   (type absent de la bibliothèque)"));
		}

		if (bAlsoImport && Workspace->GetChangeBus() != nullptr)
		{
			FScenoMvrImporter Importer(*Database, *Workspace->GetChangeBus());
			Importer.SetUndoStack(Workspace->GetUndoStack());

			FScenoMvrImportOptions Options;
			Options.ProjectId = Workspace->GetProjectId();
			const FScenoMvrImportResult Result = Importer.ImportFile(Path, Options);

			Text += FString::Printf(TEXT("\n\nImport : %s"), *Result.Summary());
			UE_LOG(LogScenoPanels, Display, TEXT("[ScenoImport] %s"), *Result.Summary());
		}

		MvrResult = Text;
	}

	if (MvrResultText.IsValid())
	{
		MvrResultText->SetText(FText::FromString(MvrResult));
	}
}
