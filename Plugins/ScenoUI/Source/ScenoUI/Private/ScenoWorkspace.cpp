// Copyright Epic Games, Inc. All Rights Reserved.

#include "ScenoUI/ScenoWorkspace.h"
#include "ScenoLogs.h"

#include "Binding/ScenoChangeBus.h"
#include "Binding/ScenoChangeSet.h"
#include "Binding/ScenoFixtureCache.h"
#include "Calc/ScenoRiggingPersistence.h"
#include "Calc/ScenoRiggingReport.h"
#include "Calc/ScenoRiggingScene.h"
#include "Calc/TrussSolver.h"
#include "Db/ScenoDatabase.h"
#include "Export/ScenoSceneJson.h"
#include "HAL/FileManager.h"
#include "Repo/ScenoFixtureNaming.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"
#include "Repo/ScenoCableRepo.h"
#include "Repo/ScenoTypeModes.h"
#include "Patch/ScenoPatchAllocator.h"
#include "Scene/ScenoCableCommands.h"
#include "Validation/ScenoValidation.h"
#include "Vector/ScenoDrawing.h"
#include "Vector/ScenoProjection.h"
#include "Editor.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformProcess.h"
#include "Layout/ScenoSheetEditor.h"
#include "Layout/ScenoLayoutExport.h"
#include "Market/ScenoPluginInstaller.h"
#include "Misc/Paths.h"
#include "Misc/DateTime.h"
#include "Photo/ScenoLuxSurfaceActor.h"
#include "Photo/ScenoPhotometryComponent.h"
#include "Repo/ScenoDataTypes.h"
#include "Scene/ScenoRoom.h"
#include "Collab/ScenoCollaboration.h"
#include "Export/ScenoSnapshot.h"
#include "Scene/ScenoRoomPersistence.h"
#include "ScenoViewportBridge.h"
#include "Styling/AppStyle.h"
#include "Scene/AScenoFixtureActor.h"
#include "UScenoBeamComponent.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SEditableTextBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSeparator.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

#define LOCTEXT_NAMESPACE "ScenoUI"

/** Resultat du dernier calcul de rigging affiche dans l'onglet T8. */
struct FScenoRiggingViewState
{
	FScenoStructure Structure;
	FScenoStructureResult Result;
	TArray<FString> Warnings;
	FString StructureId;
};


namespace
{
	/** Types proposes par la palette : identifiant stocke en base, libelle, empreinte DMX et mode. */
	struct FScenoPaletteType
	{
		const TCHAR* Id;
		const TCHAR* Name;
		int32 Footprint;
		const TCHAR* DmxMode;
		/** Masse de demonstration (kg) : a remplacer par la fiche constructeur. */
		double WeightKg;
	};

	const FScenoPaletteType PaletteTypes[] =
	{
		{ TEXT("moving-head"), TEXT("Moving head"), 16, TEXT("Basic"), 22.0 },
		{ TEXT("par-led"), TEXT("PAR LED"), 8, TEXT("Basic"), 3.0 },
		{ TEXT("profile"), TEXT("Profile"), 8, TEXT("Basic"), 7.0 },
		{ TEXT("strobe"), TEXT("Strobe"), 4, TEXT("Basic"), 6.0 },
	};

	const FScenoPaletteType* FindPaletteType(const FString& TypeId)
	{
		for (const FScenoPaletteType& Entry : PaletteTypes)
		{
			if (TypeId == Entry.Id)
			{
				return &Entry;
			}
		}
		return nullptr;
	}

	TSharedRef<SWidget> Label(const FText& Text, bool bHeading = false)
	{
		return SNew(STextBlock)
			.Text(Text)
			.Font(bHeading ? FAppStyle::GetFontStyle("HeadingExtraSmall") : FAppStyle::GetFontStyle("NormalFont"));
	}
}

void SScenoFixturePaletteItem::Construct(const FArguments& InArgs)
{
	TypeId = InArgs._TypeId;
	Label = InArgs._Label;

	ChildSlot
	[
		SNew(SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
		.Padding(FMargin(8.f, 5.f))
		[
			SNew(STextBlock)
			.Text(FText::FromString(Label.IsEmpty() ? TypeId : Label))
			.ToolTipText(LOCTEXT("DragFixtureHint", "Glisser dans la zone de depot pour creer le projecteur"))
		]
	];
}

FReply SScenoFixturePaletteItem::OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event)
{
	return FReply::Handled().DetectDrag(SharedThis(this), EKeys::LeftMouseButton);
}

FReply SScenoFixturePaletteItem::OnDragDetected(const FGeometry& Geometry, const FPointerEvent& Event)
{
	return FReply::Handled().BeginDragDrop(FScenoFixtureDragDrop::New(TypeId, Label));
}

void SScenoDropZone::Construct(const FArguments& InArgs)
{
	OnFixtureDropped = InArgs._OnFixtureDropped;
	ChildSlot
	[
		SAssignNew(Border, SBorder)
		.BorderImage(FAppStyle::GetBrush("ToolPanel.DarkGroupBorder"))
		.Padding(20.f)
		[
			SNew(STextBlock)
			.Text(InArgs._Hint)
			.ColorAndOpacity(FSlateColor(FLinearColor(0.55f, 0.75f, 0.95f)))
		]
	];
}

FReply SScenoDropZone::OnDrop(const FGeometry& Geometry, const FDragDropEvent& Event)
{
	const TSharedPtr<FScenoFixtureDragDrop> Operation =
		Event.GetOperationAs<FScenoFixtureDragDrop>();
	if (!Operation.IsValid())
	{
		return FReply::Unhandled();
	}
	OnFixtureDropped.ExecuteIfBound(Operation->TypeId);
	return FReply::Handled();
}

FReply SScenoDropZone::OnDragOver(const FGeometry& Geometry, const FDragDropEvent& Event)
{
	return Event.GetOperationAs<FScenoFixtureDragDrop>().IsValid()
		? FReply::Handled() : FReply::Unhandled();
}

void SScenoDropZone::OnDragLeave(const FDragDropEvent& Event)
{
}

SScenoWorkspace::SScenoWorkspace() = default;

void SScenoWorkspace::Construct(const FArguments& InArgs)
{
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(6.f)
		[
			MakeToolbar()
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(6.f)
		[
			SAssignNew(Switcher, SWidgetSwitcher)
			+ SWidgetSwitcher::Slot()[MakePhotometryPanel()]
			+ SWidgetSwitcher::Slot()[MakeLayoutPanel()]
			+ SWidgetSwitcher::Slot()[MakeRiggingPanel()]
			+ SWidgetSwitcher::Slot()[MakeFixturesPanel()]
			+ SWidgetSwitcher::Slot()[MakeTypesPanel()]
			+ SWidgetSwitcher::Slot()[MakeCablesPanel()]
			+ SWidgetSwitcher::Slot()[MakeValidationPanel()]
			+ SWidgetSwitcher::Slot()[MakeExportPanel()]
			+ SWidgetSwitcher::Slot()[MakeMarketPanel()]
			+ SWidgetSwitcher::Slot()[MakeRoomPanel()]
			+ SWidgetSwitcher::Slot()[MakeVersionsPanel()]
			+ SWidgetSwitcher::Slot()[MakeTeamPanel()]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(6.f)
		[
			SAssignNew(StatusText, STextBlock)
			.Text(LOCTEXT("Ready", "ScenoSuite pret."))
			.AutoWrapText(true)
		]
	];

	// La fenetre est la vue reelle : elle ouvre la base, charge le cache et recree les
	// projecteurs deja enregistres avant tout depot.
	EnsureDataSession();
}

SScenoWorkspace::~SScenoWorkspace()
{
	// Le cache garde une reference a la base : il est detruit avant elle.
	if (FixtureCache.IsValid())
	{
		FixtureCache->DetachFromBus();
	}
	// Quitter la scene libere les verrous : un poste ferme ne bloque aucune entite.
	// (Pas de Database->IsOpen() ici : la verification inline tire SQLiteCore dans ScenoUI.)
	if (bDataSessionOpen && Database.IsValid() && !TeamPeerId.IsEmpty())
	{
		FString LeaveError;
		ScenoCollaboration::LeavePeer(*Database, TeamPeerId, LeaveError);
		TeamPeerId.Empty();
	}
	FixtureCache.Reset();
	ChangeBus.Reset();
	if (Database.IsValid())
	{
		Database->Close();
	}
	bDataSessionOpen = false;
	Database.Reset();
}

TSharedRef<SWidget> SScenoWorkspace::MakeToolbar()
{
	auto Button = [this](const FText& Text, int32 Index)
	{
		return SNew(SButton)
			.Text(Text)
			.OnClicked_Lambda([this, Index]()
			{
				ShowPanel(Index);
				return FReply::Handled();
			});
	};

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)[Button(LOCTEXT("Photometry", "Photometrie"), 0)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)[Button(LOCTEXT("Layout", "Layout"), 1)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)[Button(LOCTEXT("Rigging", "Rigging"), 2)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)[Button(LOCTEXT("Fixtures", "Fixtures"), 3)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)[Button(LOCTEXT("Types", "Fiches techniques"), 4)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)[Button(LOCTEXT("Cables", "Cables & DMX"), 5)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)[Button(LOCTEXT("Validation", "Validation"), 6)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)[Button(LOCTEXT("Export", "Export"), 7)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)[Button(LOCTEXT("Market", "Marketplace"), 8)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)[Button(LOCTEXT("Room", "Salle"), 9)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)[Button(LOCTEXT("Versions", "Versions"), 10)]
		+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)[Button(LOCTEXT("Team", "Equipe"), 11)];
}

TSharedRef<SWidget> SScenoWorkspace::MakePhotometryPanel()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SNew(SButton)
			.Text(LOCTEXT("ComputeLux", "Calculer la grille des surfaces"))
			.OnClicked_Lambda([this]() { RunPhotometry(); return FReply::Handled(); })
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(4.f)
		[
			SAssignNew(PanelText, STextBlock)
			.Text(LOCTEXT("PhotoHelp", "Branchez des UScenoPhotometryComponent sur des projecteurs et ajoutez une AScenoLuxSurfaceActor, puis calculez."))
			.AutoWrapText(true)
		];
}

TSharedRef<SWidget> SScenoWorkspace::MakeLayoutPanel()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)
			[
				SNew(SButton)
				.Text(LOCTEXT("NewSheet", "Nouvelle feuille A3 + viewport"))
				.OnClicked_Lambda([this]() { AddSheet(); return FReply::Handled(); })
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(4.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("LayoutHelp", "Chaque feuille ajoutee est validee (zone imprimable, cartouche, densite)."))
			.AutoWrapText(true)
		];
}

TSharedRef<SWidget> SScenoWorkspace::MakeRiggingPanel()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(STextBlock).Text(LOCTEXT("RiggingCapacity", "Capacite palan (kg)"))
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SBox).WidthOverride(80.f)
				[
					SAssignNew(RiggingCapacityBox, SEditableTextBox)
					.Text(LOCTEXT("RiggingCapacityValue", "1000"))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SButton)
				.Text(LOCTEXT("SceneRigging", "Calculer depuis la scene"))
				.OnClicked(this, &SScenoWorkspace::OnRunSceneRigging)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton)
				.Text(LOCTEXT("DemoRigging", "Demonstration"))
				.OnClicked_Lambda([this]() { RunRigging(); return FReply::Handled(); })
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 0.f, 4.f, 4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SButton)
				.Text(LOCTEXT("RiggingPdf", "Exporter PDF"))
				.OnClicked(this, &SScenoWorkspace::OnExportRiggingPdf)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton)
				.Text(LOCTEXT("RiggingCsv", "Exporter CSV"))
				.OnClicked(this, &SScenoWorkspace::OnExportRiggingCsv)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(6.f, 2.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("RiggingDisclaimer", "Section d'exemple sx30 et capacite de palan saisie : outil d'aide a la decision, a valider par un bureau d'etudes. Un calque devient un pont ; les charges sont projetees sur son axe le plus long."))
			.AutoWrapText(true)
			.ColorAndOpacity(FLinearColor(0.85f, 0.72f, 0.35f, 1.0f))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(6.f, 2.f)
		[
			SAssignNew(RiggingSummaryText, STextBlock)
			.Text(LOCTEXT("RiggingNoResult", "Aucun calcul. Choisissez une capacite puis Calculer depuis la scene."))
			.AutoWrapText(true)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(6.f, 6.f, 6.f, 2.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("RiggingLoadView", "Vue de charge"))
			.Font(FAppStyle::GetFontStyle("HeadingExtraSmall"))
			.ColorAndOpacity(FLinearColor(0.95f, 0.85f, 0.45f, 1.0f))
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(4.f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				SAssignNew(RiggingResultsBox, SVerticalBox)
			]
		];
}

TSharedRef<SWidget> SScenoWorkspace::MakeFixturesPanel()
{
	auto PaletteItem = [](const TCHAR* Type, const TCHAR* Name)
	{
		return SNew(SScenoFixturePaletteItem).TypeId(Type).Label(Name);
	};

	return SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(0.35f).Padding(4.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().Padding(2.f)[Label(LOCTEXT("Palette", "Palette de fixtures"), true)]
			+ SVerticalBox::Slot().AutoHeight().Padding(2.f)[PaletteItem(TEXT("moving-head"), TEXT("Moving head"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(2.f)[PaletteItem(TEXT("par-led"), TEXT("PAR LED"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(2.f)[PaletteItem(TEXT("profile"), TEXT("Profile"))]
			+ SVerticalBox::Slot().AutoHeight().Padding(2.f)[PaletteItem(TEXT("strobe"), TEXT("Strobe"))]
		]
		+ SHorizontalBox::Slot().FillWidth(0.65f).Padding(4.f)
		[
			SNew(SScenoDropZone)
			.Hint(LOCTEXT("DropHint", "Deposer une fixture ici pour creer un projecteur dans le niveau"))
			.OnFixtureDropped(FOnScenoFixtureDropped::CreateLambda([this](const FString& TypeId)
			{
				DropFixture(TypeId);
			}))
		];
}

TSharedRef<SWidget> SScenoWorkspace::MakeTypesPanel()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			Label(LOCTEXT("TypesTitle", "Fiches techniques des types de fixtures"), true)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("TypesHelp",
				"Dimensions, masse, puissance, canaux DMX et connecteurs. Les valeurs sont enregistrees dans la bibliotheque du projet ; 0 ou vide signifie non renseigne."))
			.AutoWrapText(true)
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.32f).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SAssignNew(TypeListBox, SVerticalBox)
				]
			]
			+ SHorizontalBox::Slot().FillWidth(0.68f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(2.f, 2.f, 2.f, 8.f)
				[
					SAssignNew(MetadataStatus, STextBlock)
					.ColorAndOpacity(FSlateColor(FLinearColor(0.62f, 0.64f, 0.68f)))
				]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()
					[
						SAssignNew(TypeFieldsBox, SVerticalBox)
					]
				]
			]
		];
}

void SScenoWorkspace::RefreshTypesPanel(bool bRebuildFields)
{
	if (!TypeListBox.IsValid() || !TypeFieldsBox.IsValid() || !Database.IsValid())
	{
		return;
	}

	FScenoFixtureRepo Repository(*Database);
	TArray<FScenoFixtureTypeRow> Types;
	Repository.ListTypes(Types);

	const bool bSelectedExists = Types.ContainsByPredicate([this](const FScenoFixtureTypeRow& Type)
	{
		return Type.Id == MetadataTypeId;
	});
	if (!bSelectedExists)
	{
		MetadataTypeId = Types.Num() > 0 ? Types[0].Id : FString();
	}

	TypeListBox->ClearChildren();
	if (Types.Num() == 0)
	{
		TypeListBox->AddSlot().AutoHeight().Padding(2.f)
		[
			Label(LOCTEXT("NoTypes", "Aucun type dans la bibliotheque."))
		];
	}
	else
	{
		for (const FScenoFixtureTypeRow& Type : Types)
		{
			const bool bSelected = Type.Id == MetadataTypeId;
			const FString TypeId = Type.Id;
			const FString ButtonLabel = FString::Printf(TEXT("%s%s — %s"),
				bSelected ? TEXT("▶ ") : TEXT("   "), *Type.Manufacturer, *Type.Name);
			TypeListBox->AddSlot().AutoHeight().Padding(1.f)
			[
				SNew(SButton)
				.ContentPadding(FMargin(6.f, 4.f))
				.OnClicked_Lambda([this, TypeId]()
				{
					SelectMetadataType(TypeId);
					return FReply::Handled();
				})
				[
					Label(FText::FromString(ButtonLabel), bSelected)
				]
			];
		}
	}

	const FScenoFixtureTypeRow* Selected = Types.FindByPredicate([this](const FScenoFixtureTypeRow& Type)
	{
		return Type.Id == MetadataTypeId;
	});
	if (Selected == nullptr)
	{
		if (bRebuildFields)
		{
			TypeFieldsBox->ClearChildren();
			TypeFieldsBox->AddSlot().AutoHeight().Padding(2.f)
			[
				Label(LOCTEXT("NoTypeSelected", "Selectionnez un type pour afficher sa fiche."))
			];
		}
		if (MetadataStatus.IsValid())
		{
			MetadataStatus->SetText(FText::FromString(TEXT("Aucun type selectionne.")));
		}
		return;
	}

	if (!bRebuildFields)
	{
		if (MetadataStatus.IsValid())
		{
			MetadataStatus->SetText(FText::FromString(FString::Printf(
				TEXT("Fiche de %s — %s."), *Selected->Manufacturer, *Selected->Name)));
		}
		return;
	}

	TypeFieldsBox->ClearChildren();

	auto AddField = [this](const FString& FieldLabel, const FString& Value, const FString& Field)
	{
		TypeFieldsBox->AddSlot().AutoHeight().Padding(2.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SBox).WidthOverride(150.f)
				[
					Label(FText::FromString(FieldLabel))
				]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SEditableTextBox)
				.Text(FText::FromString(Value))
				.SelectAllTextWhenFocused(true)
				.OnTextCommitted_Lambda([this, Field](const FText& NewText, ETextCommit::Type)
				{
					ApplyMetadataField(Field, NewText);
				})
			]
		];
	};

	AddField(TEXT("Nom"), Selected->Name, TEXT("name"));
	AddField(TEXT("Fabricant"), Selected->Manufacturer, TEXT("manufacturer"));
	AddField(TEXT("Categorie"), Selected->Category, TEXT("category"));
	AddField(TEXT("Largeur (cm)"), FString::SanitizeFloat(Selected->WidthCm), TEXT("width"));
	AddField(TEXT("Hauteur (cm)"), FString::SanitizeFloat(Selected->HeightCm), TEXT("height"));
	AddField(TEXT("Profondeur (cm)"), FString::SanitizeFloat(Selected->DepthCm), TEXT("depth"));
	AddField(TEXT("Poids (kg)"), FString::SanitizeFloat(Selected->WeightKg), TEXT("weight"));
	AddField(TEXT("Puissance (W)"), FString::SanitizeFloat(Selected->PowerWatts), TEXT("power"));
	AddField(TEXT("Canaux DMX"), FString::FromInt(Selected->Footprint), TEXT("footprint"));
	AddField(TEXT("Connecteurs"), Selected->Connectors, TEXT("connectors"));

	if (MetadataStatus.IsValid())
	{
		MetadataStatus->SetText(FText::FromString(FString::Printf(
			TEXT("Fiche de %s — %s. Entree ou perte de focus pour enregistrer un champ."),
			*Selected->Manufacturer, *Selected->Name)));
	}
}

void SScenoWorkspace::SelectMetadataType(const FString& TypeId)
{
	MetadataTypeId = TypeId;
	RefreshTypesPanel();
}

void SScenoWorkspace::ApplyMetadataField(const FString& Field, const FText& Text)
{
	if (!Database.IsValid() || MetadataTypeId.IsEmpty())
	{
		return;
	}

	FScenoFixtureRepo Repository(*Database);
	FScenoFixtureTypeRow Type;
	if (!Repository.GetType(MetadataTypeId, Type))
	{
		return;
	}

	const FString Value = Text.ToString().TrimStartAndEnd();
	if (Field == TEXT("name"))
	{
		Type.Name = Value;
	}
	else if (Field == TEXT("manufacturer"))
	{
		Type.Manufacturer = Value;
	}
	else if (Field == TEXT("category"))
	{
		Type.Category = Value;
	}
	else if (Field == TEXT("width"))
	{
		Type.WidthCm = FMath::Max(0.0, FCString::Atod(*Value));
	}
	else if (Field == TEXT("height"))
	{
		Type.HeightCm = FMath::Max(0.0, FCString::Atod(*Value));
	}
	else if (Field == TEXT("depth"))
	{
		Type.DepthCm = FMath::Max(0.0, FCString::Atod(*Value));
	}
	else if (Field == TEXT("weight"))
	{
		Type.WeightKg = FMath::Max(0.0, FCString::Atod(*Value));
	}
	else if (Field == TEXT("power"))
	{
		Type.PowerWatts = FMath::Max(0.0, FCString::Atod(*Value));
	}
	else if (Field == TEXT("footprint"))
	{
		Type.Footprint = FMath::Clamp(FCString::Atoi(*Value), 0, 512);
	}
	else if (Field == TEXT("connectors"))
	{
		Type.Connectors = Value;
	}

	const bool bSaved = Repository.UpsertType(Type);
	// Ne pas reconstruire le formulaire depuis son propre callback de validation : on
	// rafraichit seulement la liste, le champ en cours garde le focus.
	RefreshTypesPanel(false);
	if (MetadataStatus.IsValid())
	{
		MetadataStatus->SetText(FText::FromString(bSaved
			? FString::Printf(TEXT("Fiche enregistree : %s — %s."), *Type.Manufacturer, *Type.Name)
			: FString(TEXT("Ecriture de la fiche refusee."))));
	}
}

TSharedRef<SWidget> SScenoWorkspace::MakeCablesPanel()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			Label(LOCTEXT("CablesTitle", "Cables et patch DMX"), true)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("CablesHelp",
				"Creation dans le viewport : selectionnez une fixture, K, puis cliquez la destination. La longueur est mesuree ; le patch signale les chevauchements."))
			.AutoWrapText(true)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SEditableTextBox)
				.HintText(LOCTEXT("CableFilterHint", "Filtrer : connecteur, notes, fixture..."))
				.OnTextChanged_Lambda([this](const FText& Text)
				{
					OnCableFilterChanged(Text);
				})
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)
			[
				SNew(SButton)
				.Text(LOCTEXT("CableSort", "Tri : longueur"))
				.OnClicked(FOnClicked::CreateSP(this, &SScenoWorkspace::OnToggleCableSort))
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)
			[
				SNew(SButton)
				.Text(LOCTEXT("AutoPatch", "Patch auto 1..8"))
				.OnClicked(FOnClicked::CreateSP(this, &SScenoWorkspace::OnAutoPatch))
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)
			[
				SNew(SButton)
				.Text(LOCTEXT("DeleteCable", "Supprimer le cable"))
				.OnClicked(FOnClicked::CreateSP(this, &SScenoWorkspace::OnDeleteSelectedCable))
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SAssignNew(CablesStatus, STextBlock)
			.ColorAndOpacity(FSlateColor(FLinearColor(0.62f, 0.64f, 0.68f)))
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.60f).Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(2.f)[Label(LOCTEXT("CableList", "Cables"), true)]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()[SAssignNew(CableListBox, SVerticalBox)]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(2.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
					[ Label(LOCTEXT("CableLengthLabel", "Longueur (m)")) ]
					+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 4.f, 0.f)
					[
						SAssignNew(CableLengthBox, SEditableTextBox)
						.Text(FText::FromString(TEXT("0.0")))
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SButton)
						.Text(LOCTEXT("ApplyCableLength", "Appliquer"))
						.OnClicked(FOnClicked::CreateSP(this, &SScenoWorkspace::OnApplyCableLength))
					]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(0.40f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(2.f)[Label(LOCTEXT("PatchList", "Patch DMX"), true)]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()[SAssignNew(PatchListBox, SVerticalBox)]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(2.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
					[ Label(LOCTEXT("PatchUniverse", "U")) ]
					+ SHorizontalBox::Slot().FillWidth(0.35f).Padding(0.f, 0.f, 4.f, 0.f)
					[
						SAssignNew(PatchUniverseBox, SEditableTextBox)
						.Text(FText::FromString(TEXT("1")))
					]
					+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
					[ Label(LOCTEXT("PatchAddress", "Adresse")) ]
					+ SHorizontalBox::Slot().FillWidth(0.45f).Padding(0.f, 0.f, 4.f, 0.f)
					[
						SAssignNew(PatchAddressBox, SEditableTextBox)
						.Text(FText::FromString(TEXT("1")))
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SButton)
						.Text(LOCTEXT("ApplyPatch", "Appliquer"))
						.OnClicked(FOnClicked::CreateSP(this, &SScenoWorkspace::OnApplyPatchAddress))
					]
				]
			]
		];
}

void SScenoWorkspace::RefreshCablesPanel()
{
	if (!Database.IsValid() || !CableListBox.IsValid() || !PatchListBox.IsValid())
	{
		return;
	}

	FScenoFixtureRepo FixtureRepo(*Database);
	FScenoCableRepo CableRepo(*Database);
	TArray<FScenoFixture> Fixtures;
	TArray<FScenoCable> Cables;
	FixtureRepo.ListByProject(DataProjectId, Fixtures);
	CableRepo.ListByProject(DataProjectId, Cables);

	TArray<FScenoFixtureTypeRow> Types;
	FixtureRepo.ListTypes(Types);
	TMap<FString, FScenoFixtureTypeRow> TypeById;
	for (const FScenoFixtureTypeRow& Type : Types)
	{
		TypeById.Add(Type.Id, Type);
	}

	TMap<FString, FString> FixtureLabelById;
	TArray<FScenoPatchSlot> Slots;
	for (const FScenoFixture& Fixture : Fixtures)
	{
		const FScenoFixtureTypeRow* Type = TypeById.Find(Fixture.TypeId);
		const FString TypeName = Type != nullptr && !Type->Name.IsEmpty() ? Type->Name : Fixture.TypeId;
		FixtureLabelById.Add(Fixture.Id, FString::Printf(TEXT("%s [%s]"), *TypeName, *Fixture.Id.Left(6)));

		int32 Footprint = 0;
		if (Type != nullptr)
		{
			Footprint = ScenoTypeModes::ResolveFootprint(Type->ModesJson, Fixture.DmxMode, Type->Footprint);
		}
		FScenoPatchSlot Slot;
		Slot.FixtureId = Fixture.Id;
		Slot.Universe = Fixture.Universe;
		Slot.Address = Fixture.Address;
		Slot.Footprint = Footprint > 0 ? Footprint : 1;
		Slots.Add(Slot);
	}

	const TArray<FString> ConflictIds = FScenoPatchAllocator::Conflicts(Slots);
	TSet<FString> Conflicts;
	for (const FString& Id : ConflictIds)
	{
		Conflicts.Add(Id);
	}

	PatchListBox->ClearChildren();
	for (int32 FixtureIndex = 0; FixtureIndex < Fixtures.Num(); ++FixtureIndex)
	{
		const FScenoFixture& Fixture = Fixtures[FixtureIndex];
		const FString* LabelText = FixtureLabelById.Find(Fixture.Id);
		const int32 Footprint = Slots[FixtureIndex].Footprint;
		const bool bConflict = Conflicts.Contains(Fixture.Id);
		const bool bSelected = Fixture.Id == SelectedPatchFixtureId;
		const FString Patch = FString::Printf(TEXT("U%d.%03d-%03d"), Fixture.Universe,
			Fixture.Address, Fixture.Address + Footprint - 1);
		const FString FixtureId = Fixture.Id;
		PatchListBox->AddSlot().AutoHeight().Padding(1.f)
		[
			SNew(SButton)
			.ContentPadding(FMargin(4.f, 2.f))
			.OnClicked_Lambda([this, FixtureId]()
			{
				SelectPatchFixture(FixtureId);
				return FReply::Handled();
			})
			[
				SNew(STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("%s%s%s  %s"),
					bSelected ? TEXT("▶ ") : TEXT(""),
					bConflict ? TEXT("CONFLIT  ") : TEXT(""),
					LabelText != nullptr ? **LabelText : *Fixture.Id,
					*Patch)))
				.ColorAndOpacity(FSlateColor(bConflict
					? FLinearColor(1.0f, 0.35f, 0.30f)
					: bSelected ? FLinearColor(1.0f, 0.90f, 0.45f) : FLinearColor(0.86f, 0.87f, 0.89f)))
				.AutoWrapText(true)
			]
		];
	}
	if (Fixtures.Num() == 0)
	{
		PatchListBox->AddSlot().AutoHeight().Padding(2.f)[Label(LOCTEXT("NoFixtures", "Aucune fixture."))];
	}

	const FString Filter = CableFilter.TrimStartAndEnd().ToLower();
	TArray<FScenoCable> Visible;
	for (const FScenoCable& Cable : Cables)
	{
		const FString Haystack = FString::Printf(TEXT("%s %s %s %s"),
			*Cable.FromFixture, *Cable.ToFixture, *Cable.Connector, *Cable.Notes).ToLower();
		if (Filter.IsEmpty() || Haystack.Contains(Filter))
		{
			Visible.Add(Cable);
		}
	}
	if (bSortCablesByLength)
	{
		Visible.Sort([](const FScenoCable& A, const FScenoCable& B)
		{
			if (!FMath::IsNearlyEqual(A.LengthM, B.LengthM, 1e-4))
			{
				return A.LengthM > B.LengthM;
			}
			return A.Id < B.Id;
		});
	}
	else
	{
		Visible.Sort([](const FScenoCable& A, const FScenoCable& B)
		{
			if (A.FromFixture != B.FromFixture)
			{
				return A.FromFixture < B.FromFixture;
			}
			return A.ToFixture < B.ToFixture;
		});
	}

	CableListBox->ClearChildren();
	for (const FScenoCable& Cable : Visible)
	{
		const FString* FromLabel = FixtureLabelById.Find(Cable.FromFixture);
		const FString* ToLabel = FixtureLabelById.Find(Cable.ToFixture);
		const bool bSelected = Cable.Id == SelectedCableId;
		FString Row = FString::Printf(TEXT("%s%s  ->  %s  ·  %s  ·  %.1f m"),
			bSelected ? TEXT("▶ ") : TEXT(""),
			FromLabel != nullptr ? **FromLabel : *Cable.FromFixture.Left(8),
			ToLabel != nullptr ? **ToLabel : *Cable.ToFixture.Left(8),
			Cable.Connector.IsEmpty() ? TEXT("?") : *Cable.Connector,
			Cable.LengthM);
		if (!Cable.Notes.IsEmpty())
		{
			Row += FString::Printf(TEXT("  ·  %s"), *Cable.Notes);
		}
		const FString CableId = Cable.Id;
		CableListBox->AddSlot().AutoHeight().Padding(1.f)
		[
			SNew(SButton)
			.ContentPadding(FMargin(6.f, 4.f))
			.OnClicked_Lambda([this, CableId]()
			{
				SelectCableRow(CableId);
				return FReply::Handled();
			})
			[
				Label(FText::FromString(Row), bSelected)
			]
		];
	}
	if (Visible.Num() == 0)
	{
		CableListBox->AddSlot().AutoHeight().Padding(2.f)
		[
			Label(LOCTEXT("NoCables", "Aucun cable ne correspond au filtre."))
		];
	}

	if (CablesStatus.IsValid())
	{
		CablesStatus->SetText(FText::FromString(FString::Printf(
			TEXT("%d cable(s) · %d fixture(s) · %d conflit(s) DMX · tri : %s"),
			Visible.Num(), Fixtures.Num(), Conflicts.Num(),
			bSortCablesByLength ? TEXT("longueur") : TEXT("extremites"))));
	}
}

void SScenoWorkspace::OnCableFilterChanged(const FText& Text)
{
	CableFilter = Text.ToString();
	RefreshCablesPanel();
}

FReply SScenoWorkspace::OnToggleCableSort()
{
	bSortCablesByLength = !bSortCablesByLength;
	RefreshCablesPanel();
	return FReply::Handled();
}

FReply SScenoWorkspace::OnAutoPatch()
{
	if (!Database.IsValid() || !ChangeBus.IsValid())
	{
		return FReply::Handled();
	}
	FScenoFixtureCommands Commands(*Database, *ChangeBus);
	FString Error;
	const EScenoCommandStatus Status = Commands.AutoPatch(DataProjectId, 1, 8,
		EScenoChangeOrigin::Patch, Error);
	SetStatus(Status == EScenoCommandStatus::Applied
		? FString(TEXT("Patch auto applique."))
		: FString::Printf(TEXT("Patch auto refuse : %s"), *Error));
	RefreshCablesPanel();
	return FReply::Handled();
}

FReply SScenoWorkspace::OnDeleteSelectedCable()
{
	if (!Database.IsValid() || !ChangeBus.IsValid() || SelectedCableId.IsEmpty())
	{
		SetStatus(TEXT("Selectionnez un cable dans la liste avant de le supprimer."));
		return FReply::Handled();
	}
	FScenoCableCommands Commands(*Database, *ChangeBus);
	FString Error;
	const EScenoCommandStatus Status = Commands.DeleteCable(SelectedCableId,
		EScenoChangeOrigin::Listing, Error);
	if (Status == EScenoCommandStatus::Applied)
	{
		SelectedCableId.Empty();
		SetStatus(TEXT("Cable supprime."));
	}
	else
	{
		SetStatus(FString::Printf(TEXT("Suppression refusee : %s"), *Error));
	}
	RefreshCablesPanel();
	return FReply::Handled();
}

void SScenoWorkspace::SelectCableRow(const FString& CableId)
{
	SelectedCableId = CableId;
	if (Database.IsValid() && CableLengthBox.IsValid())
	{
		FScenoCableRepo Repository(*Database);
		FScenoCable Cable;
		if (Repository.GetById(CableId, Cable))
		{
			CableLengthBox->SetText(FText::FromString(FString::Printf(TEXT("%.2f"), Cable.LengthM)));
		}
	}
	RefreshCablesPanel();
}

FReply SScenoWorkspace::OnApplyCableLength()
{
	if (!Database.IsValid() || !ChangeBus.IsValid() || SelectedCableId.IsEmpty())
	{
		SetStatus(TEXT("Selectionnez un cable dans la liste."));
		return FReply::Handled();
	}
	const double LengthM = CableLengthBox.IsValid()
		? FCString::Atod(*CableLengthBox->GetText().ToString()) : 0.0;
	if (LengthM <= 0.0)
	{
		SetStatus(TEXT("La longueur doit etre superieure a 0 m."));
		return FReply::Handled();
	}

	FScenoCableCommands Commands(*Database, *ChangeBus);
	FString Error;
	const EScenoCommandStatus Status = Commands.SetLength(SelectedCableId, LengthM,
		EScenoChangeOrigin::Listing, Error);
	SetStatus(Status == EScenoCommandStatus::Applied
		? FString::Printf(TEXT("Longueur appliquee : %.2f m."), LengthM)
		: FString::Printf(TEXT("Longueur refusee : %s"), *Error));
	RefreshCablesPanel();
	return FReply::Handled();
}

void SScenoWorkspace::SelectPatchFixture(const FString& FixtureId)
{
	SelectedPatchFixtureId = FixtureId;
	if (Database.IsValid())
	{
		FScenoFixtureRepo Repository(*Database);
		FScenoFixture Fixture;
		if (Repository.GetById(FixtureId, Fixture))
		{
			PatchUniverse = Fixture.Universe;
			PatchAddress = Fixture.Address;
			if (PatchUniverseBox.IsValid())
			{
				PatchUniverseBox->SetText(FText::AsNumber(PatchUniverse));
			}
			if (PatchAddressBox.IsValid())
			{
				PatchAddressBox->SetText(FText::AsNumber(PatchAddress));
			}
		}
	}
	RefreshCablesPanel();
}

FReply SScenoWorkspace::OnApplyPatchAddress()
{
	if (!Database.IsValid() || !ChangeBus.IsValid() || SelectedPatchFixtureId.IsEmpty())
	{
		SetStatus(TEXT("Selectionnez une fixture dans le patch DMX."));
		return FReply::Handled();
	}
	const int32 Universe = FCString::Atoi(PatchUniverseBox.IsValid()
		? *PatchUniverseBox->GetText().ToString() : TEXT("0"));
	const int32 Address = FCString::Atoi(PatchAddressBox.IsValid()
		? *PatchAddressBox->GetText().ToString() : TEXT("0"));
	if (Universe < 1 || Address < 1 || Address > 512)
	{
		SetStatus(TEXT("Univers >= 1 et adresse entre 1 et 512."));
		return FReply::Handled();
	}

	FScenoFixtureCommands Commands(*Database, *ChangeBus);
	FString Error;
	const EScenoCommandStatus Status = Commands.SetAddress(SelectedPatchFixtureId,
		Universe, Address, EScenoChangeOrigin::Patch, Error);
	SetStatus(Status == EScenoCommandStatus::Applied
		? FString::Printf(TEXT("Patch applique : U%d.%03d."), Universe, Address)
		: FString::Printf(TEXT("Patch refuse : %s"), *Error));
	if (Status == EScenoCommandStatus::Applied)
	{
		PatchUniverse = Universe;
		PatchAddress = Address;
	}
	RefreshCablesPanel();
	return FReply::Handled();
}

TSharedRef<SWidget> SScenoWorkspace::MakeValidationPanel()
{
	TSharedRef<SVerticalBox> Root = SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			Label(LOCTEXT("ValidationTitle", "Validation automatique de la scene"), true)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("ValidationHelp",
				"Controle non bloquant : collisions 2D, plage et chevauchements DMX, budgets electriques, circuits manquants. La validation lit la scene sans la modifier."))
			.AutoWrapText(true)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)
			[
				SNew(SButton)
				.Text(LOCTEXT("RunValidation", "Valider la scene"))
				.OnClicked(FOnClicked::CreateSP(this, &SScenoWorkspace::OnRunValidation))
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)
			[
				SNew(SButton)
				.Text(LOCTEXT("EnableAllRules", "Tout activer"))
				.OnClicked(FOnClicked::CreateSP(this, &SScenoWorkspace::OnEnableAllValidationRules))
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SAssignNew(ValidationSummary, STextBlock)
			.Text(LOCTEXT("ValidationNotRun", "Aucune validation lancee."))
			.ColorAndOpacity(FSlateColor(FLinearColor(0.62f, 0.64f, 0.68f)))
			.AutoWrapText(true)
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(0.42f).Padding(0.f, 0.f, 10.f, 0.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(2.f)
				[ Label(LOCTEXT("ValidationRules", "Regles"), true) ]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()[SAssignNew(ValidationRuleList, SVerticalBox)]
				]
			]
			+ SHorizontalBox::Slot().FillWidth(0.58f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(2.f)
				[ Label(LOCTEXT("ValidationResults", "Resultats"), true) ]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SScrollBox)
					+ SScrollBox::Slot()[SAssignNew(ValidationIssueList, SVerticalBox)]
				]
			]
		];

	ValidationRuleInfos = FScenoValidationEngine::DescribeRules(FScenoValidationEngine::DefaultRules());
	RefreshValidationRules();
	return Root;
}

void SScenoWorkspace::RefreshValidationRules()
{
	if (!ValidationRuleList.IsValid())
	{
		return;
	}

	ValidationRuleList->ClearChildren();
	for (const FScenoValidationRuleInfo& Info : ValidationRuleInfos)
	{
		const FString RuleId = Info.Id;
		const FString SeverityLabel = FString::Printf(TEXT("%s · %s"), *Info.Label,
			ScenoValidationSeverityToString(Info.Severity));
		ValidationRuleList->AddSlot().AutoHeight().Padding(2.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SCheckBox)
				.IsChecked_Lambda([this, RuleId]()
				{
					return DisabledValidationRules.Contains(RuleId)
						? ECheckBoxState::Unchecked : ECheckBoxState::Checked;
				})
				.OnCheckStateChanged_Lambda([this, RuleId](ECheckBoxState State)
				{
					SetValidationRuleEnabled(RuleId, State == ECheckBoxState::Checked);
				})
			]
			+ SHorizontalBox::Slot().FillWidth(1.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(SeverityLabel))
					.ColorAndOpacity(FSlateColor(FLinearColor(0.92f, 0.92f, 0.94f)))
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(Info.Description))
					.AutoWrapText(true)
					.ColorAndOpacity(FSlateColor(FLinearColor(0.62f, 0.66f, 0.72f)))
				]
			]
		];
	}
	if (ValidationRuleInfos.Num() == 0)
	{
		ValidationRuleList->AddSlot().AutoHeight().Padding(2.f)
		[ Label(LOCTEXT("NoValidationRules", "Aucune regle disponible.")) ];
	}
}

void SScenoWorkspace::RunValidation()
{
	if (!EnsureDataSession() || !Database.IsValid())
	{
		if (ValidationSummary.IsValid())
		{
			ValidationSummary->SetText(FText::FromString(TEXT("Validation impossible : base indisponible.")));
		}
		return;
	}

	FScenoValidationScene Scene;
	FString Error;
	if (!ScenoValidation::LoadScene(*Database, DataProjectId, Scene, Error))
	{
		if (ValidationSummary.IsValid())
		{
			ValidationSummary->SetText(FText::FromString(
				FString::Printf(TEXT("Validation impossible : %s"), *Error)));
		}
		return;
	}

	ValidationIssues = FScenoValidationEngine::RunDefault(Scene, DisabledValidationRules);
	int32 Errors = 0;
	int32 Warnings = 0;
	int32 Infos = 0;
	for (const FScenoValidationIssue& Issue : ValidationIssues)
	{
		switch (Issue.Severity)
		{
		case EScenoValidationSeverity::Error: ++Errors; break;
		case EScenoValidationSeverity::Warning: ++Warnings; break;
		default: ++Infos; break;
		}
	}
	const FString Summary = FString::Printf(
		TEXT("%d erreur(s), %d avertissement(s), %d info(s) · %d fixture(s), %d circuit(s)."),
		Errors, Warnings, Infos, Scene.Fixtures.Num(), Scene.Circuits.Num());
	if (ValidationSummary.IsValid())
	{
		ValidationSummary->SetText(FText::FromString(Summary));
	}
	SetStatus(Summary);

	if (!ValidationIssueList.IsValid())
	{
		return;
	}
	ValidationIssueList->ClearChildren();
	if (ValidationIssues.Num() == 0)
	{
		ValidationIssueList->AddSlot().AutoHeight().Padding(4.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("ValidationClean", "Aucune alerte : la scene respecte les regles actives."))
			.ColorAndOpacity(FSlateColor(FLinearColor(0.45f, 0.90f, 0.55f)))
		];
		return;
	}

	for (const FScenoValidationIssue& Issue : ValidationIssues)
	{
		FLinearColor Color(0.55f, 0.78f, 1.0f);
		if (Issue.Severity == EScenoValidationSeverity::Error)
		{
			Color = FLinearColor(1.0f, 0.35f, 0.30f);
		}
		else if (Issue.Severity == EScenoValidationSeverity::Warning)
		{
			Color = FLinearColor(1.0f, 0.72f, 0.25f);
		}
		FString SeverityText = ScenoValidationSeverityToString(Issue.Severity);
		SeverityText.ToUpperInline();
		const FString Heading = FString::Printf(TEXT("%s  ·  %s  ·  %s"),
			*SeverityText, *Issue.RuleLabel, *Issue.SubjectLabel);
		ValidationIssueList->AddSlot().AutoHeight().Padding(2.f)
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock)
				.Text(FText::FromString(Heading))
				.ColorAndOpacity(FSlateColor(Color))
			]
			+ SVerticalBox::Slot().AutoHeight()
			[
				SNew(STextBlock)
				.Text(FText::FromString(Issue.Message))
				.AutoWrapText(true)
				.ColorAndOpacity(FSlateColor(FLinearColor(0.78f, 0.80f, 0.84f)))
			]
		];
	}
}

FReply SScenoWorkspace::OnRunValidation()
{
	RunValidation();
	return FReply::Handled();
}

FReply SScenoWorkspace::OnEnableAllValidationRules()
{
	DisabledValidationRules.Reset();
	RefreshValidationRules();
	RunValidation();
	return FReply::Handled();
}

void SScenoWorkspace::SetValidationRuleEnabled(const FString& RuleId, bool bEnabled)
{
	if (bEnabled)
	{
		DisabledValidationRules.Remove(RuleId);
	}
	else
	{
		DisabledValidationRules.Add(RuleId);
	}
	RunValidation();
}

TSharedRef<SWidget> SScenoWorkspace::MakeExportPanel()
{
	if (ExportDirectory.IsEmpty())
	{
		ExportDirectory = FPaths::ConvertRelativePathToFull(
			FPaths::ProjectSavedDir() / TEXT("ScenoExports"));
	}

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			Label(LOCTEXT("ExportTitle", "Export PDF, CSV et JSON"), true)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("ExportHelp",
				"Le PDF reprend les feuilles du Layout (une feuille A3 est creee si le document est vide). La planche d'etiquettes imprime le repere et les extremites de chaque cable, deux exemplaires par cable. Le JSON est le format canonique relisible ; les CSV utilisent un separateur configurable et un encodage UTF-8 avec BOM."))
			.AutoWrapText(true)
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
			[ Label(LOCTEXT("ExportDirectoryLabel", "Dossier")) ]
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SAssignNew(ExportDirectoryBox, SEditableTextBox)
				.Text(FText::FromString(ExportDirectory))
				.OnTextChanged_Lambda([this](const FText& Text)
				{
					ExportDirectory = Text.ToString();
				})
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton)
				.Text(LOCTEXT("OpenExportFolder", "Ouvrir"))
				.OnClicked(FOnClicked::CreateSP(this, &SScenoWorkspace::OnOpenExportFolder))
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)
			[
				SNew(SCheckBox)
				.IsChecked_Lambda([this]() { return bExportPdf ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bExportPdf = State == ECheckBoxState::Checked; })
				[ SNew(STextBlock).Text(LOCTEXT("ExportPdf", "PDF plan")) ]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)
			[
				SNew(SCheckBox)
				.IsChecked_Lambda([this]() { return bExportJson ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bExportJson = State == ECheckBoxState::Checked; })
				[ SNew(STextBlock).Text(LOCTEXT("ExportJson", "JSON scene")) ]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)
			[
				SNew(SCheckBox)
				.IsChecked_Lambda([this]() { return bExportEquipment ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bExportEquipment = State == ECheckBoxState::Checked; })
				[ SNew(STextBlock).Text(LOCTEXT("ExportEquipment", "CSV materiel")) ]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)
			[
				SNew(SCheckBox)
				.IsChecked_Lambda([this]() { return bExportPatch ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bExportPatch = State == ECheckBoxState::Checked; })
				[ SNew(STextBlock).Text(LOCTEXT("ExportPatch", "CSV patch")) ]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)
			[
				SNew(SCheckBox)
				.IsChecked_Lambda([this]() { return bExportCabling ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bExportCabling = State == ECheckBoxState::Checked; })
				[ SNew(STextBlock).Text(LOCTEXT("ExportCabling", "CSV cablage")) ]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)
			[
				SNew(SCheckBox)
				.IsChecked_Lambda([this]() { return bExportLabels ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
				.OnCheckStateChanged_Lambda([this](ECheckBoxState State) { bExportLabels = State == ECheckBoxState::Checked; })
				[ SNew(STextBlock).Text(LOCTEXT("ExportLabels", "Planche d'etiquettes")) ]
			]
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center).Padding(4.f, 0.f)
			[
				SNew(STextBlock)
				.Text(LOCTEXT("ExportLabelsHelp", "PDF A4 : repere, depart, arrivee, connecteur et longueur - deux exemplaires par cable."))
				.ColorAndOpacity(FSlateColor(FLinearColor(0.62f, 0.64f, 0.68f)))
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
			[ Label(LOCTEXT("ExportSeparatorLabel", "Separateur CSV")) ]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 6.f, 0.f)
			[
				SAssignNew(ExportSeparatorBox, SEditableTextBox)
				.Text(FText::FromString(ExportSeparator))
				.OnTextChanged_Lambda([this](const FText& Text)
				{
					ExportSeparator = Text.ToString();
				})
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton)
				.Text(LOCTEXT("RunExport", "Exporter"))
				.OnClicked(FOnClicked::CreateSP(this, &SScenoWorkspace::OnExport))
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SAssignNew(ExportStatus, STextBlock)
			.Text(LOCTEXT("ExportNotRun", "Aucun export lance."))
			.AutoWrapText(true)
			.ColorAndOpacity(FSlateColor(FLinearColor(0.62f, 0.64f, 0.68f)))
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(4.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("ExportFormats",
				"PDF : plan des feuilles et cartouches. JSON : projet, calques, types, fixtures, patch, circuits et cables, versionne et relisible. CSV materiel : quantites, puissance totale, poids, dimensions et inventaire."))
			.AutoWrapText(true)
			.ColorAndOpacity(FSlateColor(FLinearColor(0.70f, 0.74f, 0.80f)))
		];
}

void SScenoWorkspace::RunExport()
{
	if (!EnsureDataSession() || !Database.IsValid())
	{
		SetStatus(TEXT("Export impossible : base indisponible."));
		return;
	}

	FString Directory = ExportDirectory.TrimStartAndEnd();
	if (Directory.IsEmpty())
	{
		Directory = FPaths::ProjectSavedDir() / TEXT("ScenoExports");
	}
	Directory = FPaths::ConvertRelativePathToFull(Directory);
	if (!IFileManager::Get().MakeDirectory(*Directory, true))
	{
		SetStatus(FString::Printf(TEXT("Export impossible : dossier %s."), *Directory));
		return;
	}

	const TCHAR Separator = ExportSeparator.IsEmpty() ? TEXT(';') : ExportSeparator[0];
	TArray<FString> Written;
	TArray<FString> Errors;
	TArray<FString> Warnings;
	FString Error;

	if (bExportJson)
	{
		const FString Path = Directory / TEXT("scene.json");
		if (ScenoSceneJson::WriteFile(*Database, DataProjectId, Path, Error))
		{
			Written.Add(Path);
		}
		else
		{
			Errors.Add(FString::Printf(TEXT("JSON : %s"), *Error));
		}
	}
	if (bExportEquipment)
	{
		const FString Path = Directory / TEXT("materiel.csv");
		if (ScenoLayoutExport::WriteCsvEquipment(*Database, DataProjectId, Path, Separator, Error))
		{
			Written.Add(Path);
		}
		else
		{
			Errors.Add(FString::Printf(TEXT("CSV materiel : %s"), *Error));
		}
	}
	if (bExportPatch)
	{
		const FString Path = Directory / TEXT("patch.csv");
		if (ScenoLayoutExport::WriteCsvPatch(*Database, DataProjectId, Path, Separator, Error))
		{
			Written.Add(Path);
		}
		else
		{
			Errors.Add(FString::Printf(TEXT("CSV patch : %s"), *Error));
		}
	}
	if (bExportCabling)
	{
		const FString Path = Directory / TEXT("cablage.csv");
		if (ScenoLayoutExport::WriteCsvCabling(*Database, DataProjectId, Path, Separator, Error))
		{
			Written.Add(Path);
		}
		else
		{
			Errors.Add(FString::Printf(TEXT("CSV cablage : %s"), *Error));
		}
	}
	if (bExportPdf)
	{
		FScenoDrawing Drawing;
		const FScenoDrawingView* DefaultView = nullptr;
		FString DrawingError;
		if (Drawing.LoadSceneFromDatabase(*Database, DataProjectId, DrawingError))
		{
			const FScenoProjectionSettings Settings;
			DefaultView = Drawing.GetView(Settings, DrawingError);
		}

		FScenoSheetDocument ExportDocument = Document;
		if (ExportDocument.NumSheets() == 0)
		{
			FScenoSheet* Sheet = ExportDocument.AddSheet(TEXT("Plan"), EScenoPaperSize::A3, true);
			if (Sheet != nullptr)
			{
				FScenoViewport Viewport;
				ScenoSheetEditor::AddViewport(*Sheet, FGuid::NewGuid(), TEXT("Vue generale"),
					FScenoVec2(20.0, 20.0), FScenoVec2(260.0, 160.0), 5.0, Viewport, Error);
				FScenoTitleBlock TitleBlock;
				const FScenoVec2 Paper = Sheet->PaperSizeMm();
				TitleBlock.RectSizeMm = FScenoVec2(FMath::Min(180.0, Paper.X - 20.0), 70.0);
				TitleBlock.RectMinMm = FScenoVec2(Paper.X - TitleBlock.RectSizeMm.X - 10.0,
					Paper.Y - TitleBlock.RectSizeMm.Y - 10.0);
				Sheet->TitleBlocks.Add(TitleBlock);
			}
		}
		for (FScenoSheet& Sheet : ExportDocument.Sheets())
		{
			if (Sheet.TitleBlocks.Num() == 0)
			{
				const FScenoVec2 Paper = Sheet.PaperSizeMm();
				FScenoTitleBlock TitleBlock;
				TitleBlock.RectSizeMm = FScenoVec2(FMath::Min(180.0, Paper.X - 20.0), 70.0);
				TitleBlock.RectMinMm = FScenoVec2(Paper.X - TitleBlock.RectSizeMm.X - 10.0,
					Paper.Y - TitleBlock.RectSizeMm.Y - 10.0);
				Sheet.TitleBlocks.Add(TitleBlock);
			}
			for (FScenoTitleBlock& TitleBlock : Sheet.TitleBlocks)
			{
				ScenoLayoutExport::FillTitleBlock(*Database, DataProjectId, TEXT("R01"), TitleBlock, Error);
			}
		}

		const FString Path = Directory / TEXT("plan.pdf");
		if (ScenoLayoutExport::WriteDossierPdf(ExportDocument,
			[DefaultView](const FGuid&) -> const FScenoDrawingView* { return DefaultView; }, Path, Error))
		{
			Written.Add(Path);
		}
		else
		{
			Errors.Add(FString::Printf(TEXT("PDF : %s"), *Error));
		}
	}
	if (bExportLabels)
	{
		const FString Path = Directory / TEXT("etiquettes.pdf");
		FScenoLabelSheetSummary LabelSummary;
		if (ScenoLayoutExport::WriteLabelSheetPdf(*Database, DataProjectId, Path,
			FScenoLabelSheetOptions(), LabelSummary, Error))
		{
			Written.Add(FString::Printf(TEXT("%s (%d etiquette(s), %d page(s))"), *Path,
				LabelSummary.LabelCount, LabelSummary.PageCount));
			Warnings.Append(LabelSummary.Warnings);
		}
		else if (LabelSummary.CableCount == LabelSummary.UnlabeledCount)
		{
			// Projet sans repere : ce n'est pas une panne, il faut d'abord cabler.
			Warnings.Add(FString::Printf(TEXT("planche d'etiquettes non ecrite : %s"), *Error));
		}
		else
		{
			Errors.Add(FString::Printf(TEXT("Planche d'etiquettes : %s"), *Error));
		}
	}

	FString Message;
	if (Written.Num() > 0)
	{
		Message = FString::Printf(TEXT("Export termine : %d fichier(s) dans %s.\n%s"),
			Written.Num(), *Directory, *FString::Join(Written, TEXT("\n")));
	}
	if (Errors.Num() > 0)
	{
		if (!Message.IsEmpty())
		{
			Message += TEXT("\n");
		}
		Message += FString::Printf(TEXT("Echecs :\n%s"), *FString::Join(Errors, TEXT("\n")));
	}
	if (Warnings.Num() > 0)
	{
		if (!Message.IsEmpty())
		{
			Message += TEXT("\n");
		}
		Message += FString::Printf(TEXT("Avertissements :\n%s"), *FString::Join(Warnings, TEXT("\n")));
	}
	if (Message.IsEmpty())
	{
		Message = TEXT("Aucun format selectionne.");
	}
	if (ExportStatus.IsValid())
	{
		ExportStatus->SetText(FText::FromString(Message));
	}
	SetStatus(Message);
}

FReply SScenoWorkspace::OnExport()
{
	RunExport();
	return FReply::Handled();
}

FReply SScenoWorkspace::OnOpenExportFolder()
{
	FString Directory = ExportDirectory.TrimStartAndEnd();
	if (Directory.IsEmpty())
	{
		Directory = FPaths::ProjectSavedDir() / TEXT("ScenoExports");
	}
	Directory = FPaths::ConvertRelativePathToFull(Directory);
	IFileManager::Get().MakeDirectory(*Directory, true);
	FPlatformProcess::ExploreFolder(*Directory);
	return FReply::Handled();
}

TSharedRef<SWidget> SScenoWorkspace::MakeRoomPanel()
{
	ActiveRoom = ScenoRoomLibrary::MakeDefault();

	TSharedRef<SVerticalBox> TemplateList = SNew(SVerticalBox);
	for (const FScenoRoom& Template : ScenoRoomLibrary::GetTemplates())
	{
		TemplateList->AddSlot()
			.AutoHeight()
			.Padding(1.f)
		[
			SNew(SButton)
			.Text(FText::FromString(FString::Printf(TEXT("%s - %.0f x %.0f x %.0f cm"),
				*Template.Name, Template.WidthCm, Template.DepthCm, Template.HeightCm)))
			.ToolTipText(FText::FromString(FString::Printf(TEXT("%d obstacle(s), %d zone(s) technique(s)"),
				Template.Obstacles.Num(), Template.CountObstacles(EScenoRoomObstacleKind::TechnicalZone))))
			.OnClicked_Lambda([this, TemplateId = Template.Id]()
			{
				SelectRoomTemplate(TemplateId);
				return FReply::Handled();
			})
		];
	}

	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("RoomLibrary", "Bibliotheque de salles"))
			.Font(FAppStyle::GetFontStyle("HeadingExtraSmall"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 0.f)
		[
			TemplateList
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("RoomCustom", "Dimensions personnalisees (cm)"))
			.Font(FAppStyle::GetFontStyle("HeadingExtraSmall"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(STextBlock).Text(LOCTEXT("RoomWidth", "Largeur"))
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SBox).WidthOverride(70.f)
				[
					SAssignNew(RoomWidthBox, SEditableTextBox)
					.Text(FText::FromString(FString::Printf(TEXT("%.0f"), ActiveRoom.WidthCm)))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(STextBlock).Text(LOCTEXT("RoomDepth", "Profondeur"))
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 8.f, 0.f)
			[
				SNew(SBox).WidthOverride(70.f)
				[
					SAssignNew(RoomDepthBox, SEditableTextBox)
					.Text(FText::FromString(FString::Printf(TEXT("%.0f"), ActiveRoom.DepthCm)))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(STextBlock).Text(LOCTEXT("RoomHeight", "Hauteur"))
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SBox).WidthOverride(70.f)
				[
					SAssignNew(RoomHeightBox, SEditableTextBox)
					.Text(FText::FromString(FString::Printf(TEXT("%.0f"), ActiveRoom.HeightCm)))
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SButton)
				.Text(LOCTEXT("RoomApply", "Appliquer dimensions"))
				.OnClicked(this, &SScenoWorkspace::OnApplyRoomDimensions)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(0.f, 0.f, 4.f, 0.f)
			[
				SNew(SButton)
				.Text(LOCTEXT("RoomShow", "Afficher dans le viewport"))
				.OnClicked(this, &SScenoWorkspace::OnShowRoomInViewport)
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton)
				.Text(LOCTEXT("RoomClear", "Effacer la salle"))
				.OnClicked(this, &SScenoWorkspace::OnClearRoom)
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(4.f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				SAssignNew(RoomStatusText, STextBlock)
				.Text(LOCTEXT("RoomNoSelection", "Aucune salle chargee. Choisissez un modele ou saisissez des dimensions."))
				.AutoWrapText(true)
			]
		];
}

void SScenoWorkspace::RefreshRoomPanel()
{
	if (!EnsureDataSession() || !Database.IsValid())
	{
		if (RoomStatusText.IsValid())
		{
			RoomStatusText->SetText(LOCTEXT("RoomNoSession", "Session de donnees indisponible : impossible de charger la salle du projet."));
		}
		return;
	}

	if (!bRoomLoaded)
	{
		FString Error;
		if (ScenoRoomPersistence::LoadActive(*Database, ProjectId(), ActiveRoom, Error))
		{
			bRoomLoaded = true;
		}
		else
		{
			ActiveRoom = ScenoRoomLibrary::MakeDefault();
			bRoomLoaded = true;
		}
	}

	if (RoomWidthBox.IsValid())
	{
		RoomWidthBox->SetText(FText::FromString(FString::Printf(TEXT("%.0f"), ActiveRoom.WidthCm)));
	}
	if (RoomDepthBox.IsValid())
	{
		RoomDepthBox->SetText(FText::FromString(FString::Printf(TEXT("%.0f"), ActiveRoom.DepthCm)));
	}
	if (RoomHeightBox.IsValid())
	{
		RoomHeightBox->SetText(FText::FromString(FString::Printf(TEXT("%.0f"), ActiveRoom.HeightCm)));
	}

	TArray<FString> Warnings;
	ScenoRoomValidation::Validate(ActiveRoom, Warnings);
	TArray<FString> Lines;
	Lines.Add(FString::Printf(TEXT("%s - %.0f x %.0f x %.0f cm"), *ActiveRoom.Name,
		ActiveRoom.WidthCm, ActiveRoom.DepthCm, ActiveRoom.HeightCm));
	Lines.Add(FString::Printf(TEXT("%d obstacle(s), dont %d zone(s) technique(s)."), ActiveRoom.Obstacles.Num(),
		ActiveRoom.CountObstacles(EScenoRoomObstacleKind::TechnicalZone)));
	for (const FScenoRoomObstacle& Obstacle : ActiveRoom.Obstacles)
	{
		Lines.Add(FString::Printf(TEXT("- %s [%s] centre (%.0f, %.0f) taille %.0f x %.0f x %.0f%s"),
			*Obstacle.Name, ScenoRoomKinds::ToString(Obstacle.Kind), Obstacle.Center.X, Obstacle.Center.Y,
			Obstacle.SizeCm.X, Obstacle.SizeCm.Y, Obstacle.SizeCm.Z,
			Obstacle.bBlocksPlacement ? TEXT(" bloquant") : TEXT("")));
	}
	for (const FString& Warning : Warnings)
	{
		Lines.Add(FString::Printf(TEXT("Attention : %s"), *Warning));
	}
	if (RoomStatusText.IsValid())
	{
		RoomStatusText->SetText(FText::FromString(FString::Join(Lines, TEXT("\n"))));
	}

	ApplyRoomToViewport();
}

void SScenoWorkspace::SelectRoomTemplate(const FString& TemplateId)
{
	if (!EnsureDataSession() || !Database.IsValid())
	{
		return;
	}

	FScenoRoom Selected;
	if (!ScenoRoomLibrary::FindTemplate(TemplateId, Selected))
	{
		SetStatus(FString::Printf(TEXT("Salle inconnue : %s"), *TemplateId));
		return;
	}

	ActiveRoom = MoveTemp(Selected);
	bRoomLoaded = true;
	ApplyRoomToViewport();
	FString Error;
	if (SaveRoom(Error))
	{
		SetStatus(FString::Printf(TEXT("Salle selectionnee et enregistree : %s."), *ActiveRoom.Name));
	}
	else
	{
		SetStatus(FString::Printf(TEXT("Salle affichee mais non enregistree : %s"), *Error));
	}
	RefreshRoomPanel();
}

FReply SScenoWorkspace::OnApplyRoomDimensions()
{
	if (!EnsureDataSession() || !Database.IsValid())
	{
		return FReply::Handled();
	}

	const double Width = FCString::Atod(*RoomWidthBox->GetText().ToString());
	const double Depth = FCString::Atod(*RoomDepthBox->GetText().ToString());
	const double Height = FCString::Atod(*RoomHeightBox->GetText().ToString());
	if (Width <= 0.0 || Depth <= 0.0 || Height <= 0.0 || Width > 100000.0 || Depth > 100000.0
		|| Height > 100000.0)
	{
		SetStatus(TEXT("Salle : largeur, profondeur et hauteur doivent etre comprises entre 0 et 100000 cm."));
		return FReply::Handled();
	}

	ActiveRoom.WidthCm = Width;
	ActiveRoom.DepthCm = Depth;
	ActiveRoom.HeightCm = Height;
	bRoomLoaded = true;

	ApplyRoomToViewport();
	FString Error;
	if (!SaveRoom(Error))
	{
		SetStatus(FString::Printf(TEXT("Salle non enregistree : %s"), *Error));
		RefreshRoomPanel();
		return FReply::Handled();
	}

	TArray<FString> Warnings;
	ScenoRoomValidation::Validate(ActiveRoom, Warnings);
	SetStatus(Warnings.Num() > 0
		? FString::Printf(TEXT("Dimensions appliquees et enregistrees ; %d avertissement(s) de limites."), Warnings.Num())
		: TEXT("Dimensions appliquees et enregistrees."));
	RefreshRoomPanel();
	return FReply::Handled();
}

FReply SScenoWorkspace::OnShowRoomInViewport()
{
	if (!bRoomLoaded)
	{
		RefreshRoomPanel();
	}
	if (ScenoViewportBridge::SetRoom(ActiveRoom))
	{
		SetStatus(FString::Printf(TEXT("Salle affichee dans le viewport : %s."), *ActiveRoom.Name));
	}
	else
	{
		SetStatus(TEXT("Salle chargee, mais aucune fenetre de viewport n'est ouverte."));
	}
	return FReply::Handled();
}

FReply SScenoWorkspace::OnClearRoom()
{
	if (!EnsureDataSession() || !Database.IsValid())
	{
		return FReply::Handled();
	}

	FString Error;
	ScenoRoomPersistence::DeleteActive(*Database, ProjectId(), Error);
	ScenoViewportBridge::ClearRoom();
	ActiveRoom = ScenoRoomLibrary::MakeDefault();
	bRoomLoaded = true;
	SetStatus(TEXT("Salle active effacee du projet."));
	RefreshRoomPanel();
	return FReply::Handled();
}

void SScenoWorkspace::ApplyRoomToViewport()
{
	ScenoViewportBridge::SetRoom(ActiveRoom);
}

bool SScenoWorkspace::SaveRoom(FString& OutError)
{
	if (!Database.IsValid())
	{
		OutError = TEXT("base indisponible");
		return false;
	}
	return ScenoRoomPersistence::SaveActive(*Database, ProjectId(), ActiveRoom, OutError);
}

TSharedRef<SWidget> SScenoWorkspace::MakeVersionsPanel()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("VersionsTitle", "Snapshots nommes de la scene"))
			.Font(FAppStyle::GetFontStyle("HeadingExtraSmall"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SBox).HeightOverride(24.f)
				[
					SAssignNew(SnapshotNameBox, SEditableTextBox)
					.HintText(LOCTEXT("SnapshotNameHint", "Nom de la version"))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth()
			[
				SNew(SButton)
				.Text(LOCTEXT("SnapshotCreate", "Creer un snapshot"))
				.OnClicked(this, &SScenoWorkspace::OnCreateSnapshot)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 2.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("SnapshotHelp", "Chaque snapshot est un fichier JSON versionne dans Saved/ScenoSnapshots. La restauration remplace la scene du projet dans une transaction ; un fichier invalide est refuse sans modifier la base."))
			.AutoWrapText(true)
			.ColorAndOpacity(FLinearColor(0.75f, 0.78f, 0.82f, 1.0f))
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(4.f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				SAssignNew(SnapshotListBox, SVerticalBox)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SAssignNew(SnapshotStatusText, STextBlock)
			.Text(LOCTEXT("SnapshotNoVersions", "Aucun snapshot pour ce projet."))
			.AutoWrapText(true)
		]
		;
}

void SScenoWorkspace::RefreshVersionsPanel()
{
	if (!SnapshotListBox.IsValid())
	{
		return;
	}
	SnapshotListBox->ClearChildren();
	SnapshotInfos.Reset();

	if (!EnsureDataSession() || !Database.IsValid())
	{
		SnapshotListBox->AddSlot().AutoHeight().Padding(4.f)
		[
			SNew(STextBlock).Text(LOCTEXT("SnapshotNoSession", "Session de donnees indisponible."))
		];
		return;
	}

	TArray<FString> Warnings;
	ScenoSnapshots::List(ProjectId(), SnapshotInfos, Warnings);
	for (const FScenoSnapshotInfo& Info : SnapshotInfos)
	{
		const FString Path = Info.Path;
		SnapshotListBox->AddSlot().AutoHeight().Padding(2.f)
		[
			SNew(SBorder).Padding(4.f)
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(Info.Name))
						.Font(FAppStyle::GetFontStyle("NormalFontBold"))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(STextBlock)
						.Text(FText::FromString(FString::Printf(TEXT("%s - %d calque(s), %d fixture(s), %d cable(s)"),
							*Info.GetDateTime().ToString(TEXT("%Y-%m-%d %H:%M")), Info.Layers, Info.Fixtures, Info.Cables)))
						.ColorAndOpacity(FLinearColor(0.72f, 0.76f, 0.82f, 1.0f))
					]
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
				[
					SNew(SButton)
					.Text(LOCTEXT("SnapshotRestore", "Restaurer"))
					.OnClicked_Lambda([this, Path]() { return OnRestoreSnapshot(Path); })
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
				[
					SNew(SButton)
					.Text(LOCTEXT("SnapshotCompare", "Comparer"))
					.OnClicked_Lambda([this, Path]() { return OnCompareSnapshot(Path); })
				]
				+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
				[
					SNew(SButton)
					.Text(LOCTEXT("SnapshotDelete", "Supprimer"))
					.OnClicked_Lambda([this, Path]() { return OnDeleteSnapshot(Path); })
				]
			]
		];
	}

	if (SnapshotInfos.Num() == 0)
	{
		SnapshotListBox->AddSlot().AutoHeight().Padding(4.f)
		[
			SNew(STextBlock).Text(LOCTEXT("SnapshotEmpty", "Aucun snapshot enregistre."))
		];
	}
	if (SnapshotStatusText.IsValid())
	{
		FString Summary = FString::Printf(TEXT("%d snapshot(s) pour le projet."), SnapshotInfos.Num());
		if (Warnings.Num() > 0)
		{
			Summary += FString::Printf(TEXT(" %d fichier(s) ignore(s)."), Warnings.Num());
		}
		SnapshotStatusText->SetText(FText::FromString(Summary));
	}
}

FReply SScenoWorkspace::OnCreateSnapshot()
{
	if (!EnsureDataSession() || !Database.IsValid())
	{
		return FReply::Handled();
	}
	const FString Name = SnapshotNameBox.IsValid() ? SnapshotNameBox->GetText().ToString() : FString();
	FScenoSnapshotInfo Info;
	FString Error;
	if (!ScenoSnapshots::Create(*Database, ProjectId(), Name, Info, Error))
	{
		SetStatus(FString::Printf(TEXT("Snapshot non cree : %s"), *Error));
		if (SnapshotStatusText.IsValid())
		{
			SnapshotStatusText->SetText(FText::FromString(FString::Printf(TEXT("Echec : %s"), *Error)));
		}
		return FReply::Handled();
	}
	RefreshVersionsPanel();
	if (SnapshotStatusText.IsValid())
	{
		SnapshotStatusText->SetText(FText::FromString(FString::Printf(TEXT("Snapshot cree : %s (%d fixture(s))."),
			*Info.Name, Info.Fixtures)));
	}
	SetStatus(FString::Printf(TEXT("Snapshot cree : %s."), *Info.Name));
	return FReply::Handled();
}

FReply SScenoWorkspace::OnRestoreSnapshot(FString Path)
{
	if (!EnsureDataSession() || !Database.IsValid())
	{
		return FReply::Handled();
	}
	FString Error;
	if (!ScenoSnapshots::Restore(*Database, ProjectId(), Path, Error))
	{
		SetStatus(FString::Printf(TEXT("Restauration refusee : %s"), *Error));
		if (SnapshotStatusText.IsValid())
		{
			SnapshotStatusText->SetText(FText::FromString(FString::Printf(TEXT("Restauration refusee : %s"), *Error)));
		}
		return FReply::Handled();
	}

	// Le cache et les acteurs doivent suivre la scene remplacee.
	if (FixtureCache.IsValid())
	{
		FixtureCache->Reload(DataProjectId);
		TSet<FString> Remaining;
		for (const TPair<FString, FScenoFixture>& Pair : FixtureCache->GetAll())
		{
			Remaining.Add(Pair.Key);
		}
		UWorld* World = GEditor != nullptr ? GEditor->GetEditorWorldContext().World() : nullptr;
		if (World != nullptr)
		{
			TArray<AScenoFixtureActor*> Removed;
			for (TActorIterator<AScenoFixtureActor> It(World); It; ++It)
			{
				if (!Remaining.Contains(It->FixtureId))
				{
					Removed.Add(*It);
				}
			}
			for (AScenoFixtureActor* Actor : Removed)
			{
				Actor->Destroy();
			}
		}
		SceneFixtureIds.Reset();
		SyncSceneFromCache();
	}
	ScenoViewportBridge::ReloadScene();
	RefreshTypesPanel();
	RefreshCablesPanel();
	RefreshVersionsPanel();
	const FString Message = TEXT("Snapshot restaure. La scene du projet a ete remplacee.");
	if (SnapshotStatusText.IsValid())
	{
		SnapshotStatusText->SetText(FText::FromString(Message));
	}
	SetStatus(Message);
	return FReply::Handled();
}

FReply SScenoWorkspace::OnCompareSnapshot(FString Path)
{
	if (!EnsureDataSession() || !Database.IsValid())
	{
		return FReply::Handled();
	}
	TArray<FString> Lines;
	FString Error;
	if (!ScenoSnapshots::CompareToCurrent(*Database, ProjectId(), Path, Lines, Error))
	{
		SetStatus(FString::Printf(TEXT("Comparaison impossible : %s"), *Error));
		return FReply::Handled();
	}
	const FString Diff = FString::Join(Lines, TEXT("\n"));
	if (SnapshotStatusText.IsValid())
	{
		SnapshotStatusText->SetText(FText::FromString(Diff));
	}
	SetStatus(TEXT("Comparaison snapshot / scene courante affichee."));
	return FReply::Handled();
}

FReply SScenoWorkspace::OnDeleteSnapshot(FString Path)
{
	FString Error;
	if (!ScenoSnapshots::DeleteFile(Path, Error))
	{
		SetStatus(FString::Printf(TEXT("Suppression impossible : %s"), *Error));
		return FReply::Handled();
	}
	RefreshVersionsPanel();
	if (SnapshotStatusText.IsValid())
	{
		SnapshotStatusText->SetText(LOCTEXT("SnapshotDeleted", "Snapshot supprime."));
	}
	SetStatus(TEXT("Snapshot supprime."));
	return FReply::Handled();
}

TSharedRef<SWidget> SScenoWorkspace::MakeMarketPanel()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)
			[
				SNew(SButton)
				.Text(LOCTEXT("RefreshMarket", "Lister les plugins installes"))
				.OnClicked_Lambda([this]() { RefreshMarket(); return FReply::Handled(); })
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f)
			[
				SNew(SButton)
				.Text(LOCTEXT("OpenMarket", "Ouvrir le dossier"))
				.OnClicked_Lambda([]()
				{
					FPlatformProcess::ExploreFolder(*FScenoPluginInstaller::GetDefaultInstallRoot());
					return FReply::Handled();
				})
			]
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(4.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("MarketHelp", "L'installation depuis le portail exige la cle publique Ed25519 ; elle n'est pas inventee ici."))
			.AutoWrapText(true)
		];
}

void SScenoWorkspace::ShowPanel(int32 Index)
{
	if (Switcher.IsValid())
	{
		Switcher->SetActiveWidgetIndex(Index);
	}
	if (Index == 5)
	{
		RefreshCablesPanel();
	}
	else if (Index == 6)
	{
		RunValidation();
	}
	else if (Index == 9)
	{
		RefreshRoomPanel();
	}
	else if (Index == 10)
	{
		RefreshVersionsPanel();
	}
	else if (Index == 11)
	{
		RefreshTeamPanel();
	}
}

void SScenoWorkspace::SetStatus(const FString& Message)
{
	if (StatusText.IsValid())
	{
		StatusText->SetText(FText::FromString(Message));
	}
}

void SScenoWorkspace::RunPhotometry()
{
	UWorld* World = GEditor != nullptr ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (World == nullptr)
	{
		SetStatus(TEXT("Aucun monde editeur."));
		return;
	}

	TArray<FScenoPhotoSource> Sources;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		if (UScenoPhotometryComponent* Photo = It->FindComponentByClass<UScenoPhotometryComponent>())
		{
			Photo->RefreshFromOptics();
			Sources.Add(Photo->BuildPhotoSource());
		}
	}

	int32 Surfaces = 0;
	FString Last;
	for (TActorIterator<AScenoLuxSurfaceActor> It(World); It; ++It)
	{
		AScenoLuxSurfaceActor* Surface = *It;
		if (Surface->GetGrid().CountX < 1)
		{
			Surface->ConfigureGrid(Surface->GetActorLocation(),
				FVector::ForwardVector, FVector::RightVector, 20, 20, 25.f);
		}
		FString Error;
		if (Surface->ComputeFromSources(Sources, 0.8f, Error))
		{
			++Surfaces;
			const FScenoLuxStats Stats = Surface->GetStats(Surface->GetActorLocation());
			Last = FString::Printf(TEXT("%s : moy %.1f lx, min %.1f, max %.1f, %d points"),
				*Surface->GetName(), Stats.AverageLux, Stats.MinLux, Stats.MaxLux, Stats.SampleCount);
		}
		else
		{
			Last = FString::Printf(TEXT("%s : %s"), *Surface->GetName(), *Error);
		}
	}

	if (!PanelText.IsValid())
	{
		return;
	}
	if (Sources.Num() == 0)
	{
		PanelText->SetText(FText::FromString(TEXT("Aucune source : ajoutez un UScenoPhotometryComponent.")));
	}
	else if (Surfaces == 0)
	{
		PanelText->SetText(FText::FromString(FString::Printf(
			TEXT("%d source(s), aucune surface calculee. %s"), Sources.Num(), *Last)));
	}
	else
	{
		PanelText->SetText(FText::FromString(FString::Printf(
			TEXT("%d source(s), %d surface(s).\n%s"), Sources.Num(), Surfaces, *Last)));
	}
	SetStatus(TEXT("Photometrie calculee."));
}

void SScenoWorkspace::AddSheet()
{
	FScenoSheet* Sheet = Document.AddSheet(
		FString::Printf(TEXT("Plan %d"), Document.NumSheets() + 1), EScenoPaperSize::A3, false);
	if (Sheet == nullptr)
	{
		SetStatus(TEXT("Creation de feuille impossible."));
		return;
	}

	FScenoViewport Viewport;
	FString Error;
	if (!ScenoSheetEditor::AddViewport(*Sheet, FGuid::NewGuid(), TEXT("Vue generale"),
		FScenoVec2(20.0, 20.0), FScenoVec2(180.0, 120.0), 5.0, Viewport, Error))
	{
		SetStatus(Error);
		return;
	}

	TArray<FString> Warnings;
	const bool bValid = ScenoSheetEditor::ValidateSheet(*Sheet, Warnings);
	SetStatus(FString::Printf(TEXT("Feuille %s : %d viewport(s), validation=%s%s"),
		*Sheet->Name, Sheet->Viewports.Num(), bValid ? TEXT("ok") : TEXT("echec"),
		Warnings.Num() > 0 ? *FString::Printf(TEXT(" ; %s"), *FString::Join(Warnings, TEXT(" | "))) : TEXT("")));
}

void SScenoWorkspace::RunRigging()
{
	FScenoTrussSection Section;
	Section.Id = TEXT("demo-sx30");
	Section.Name = TEXT("Pont exemple 30");
	Section.YoungModulusMPa = 70000.0;
	Section.InertiaCm4 = 1150.0;
	Section.SectionModulusCm3 = 235.0;
	Section.AllowableStressMPa = 120.0;
	Section.SelfWeightKgPerM = 8.5;
	Section.DeflectionLimitRatio = 200.0;

	FScenoHoistPoint HoistA;
	HoistA.Id = TEXT("A");
	HoistA.Name = TEXT("Palan A");
	HoistA.CapacityKg = 500.0;
	FScenoHoistPoint HoistB = HoistA;
	HoistB.Id = TEXT("B");
	HoistB.Name = TEXT("Palan B");

	FScenoLoad Load;
	Load.Id = TEXT("charge");
	Load.MassKg = 120.0;
	Load.PositionM = 6.0;

	FScenoTrussSpan Span;
	Span.Id = TEXT("travee");
	Span.SectionId = Section.Id;
	Span.LengthM = 12.0;
	Span.SelfWeightKgPerM = 8.5;
	Span.HoistAId = HoistA.Id;
	Span.HoistBId = HoistB.Id;
	Span.Loads.Add(Load);

	FScenoStructure Structure;
	Structure.Name = TEXT("Demonstration ScenoUI");
	Structure.Sections.Add(Section);
	Structure.Hoists.Add(HoistA);
	Structure.Hoists.Add(HoistB);
	Structure.Spans.Add(Span);

	FScenoStructureResult Result;
	FString Error;
	if (!ScenoTrussSolver::Solve(Structure, Result, Error))
	{
		SetStatus(FString::Printf(TEXT("Rigging : %s"), *Error));
		return;
	}

	TArray<FString> Warnings;
	ApplyRigging(Structure, Result, Warnings, TEXT("demo"));

	FScenoDatabase RigDatabase;
	FString Persistence = TEXT("non sauvegarde");
	if (RigDatabase.Open(DatabasePath(), Error))
	{
		Persistence = ScenoRiggingPersistence::SaveStructure(
			RigDatabase, ProjectId(), TEXT("demo"), Structure, Error)
			? TEXT("sauvegarde dans sceno_state") : FString::Printf(TEXT("echec : %s"), *Error);
	}
	else
	{
		Persistence = FString::Printf(TEXT("base : %s"), *Error);
	}

	SetStatus(FString::Printf(
		TEXT("Rigging : charge %.1f kg, utilisation %.2f, alertes %d/%d ; %s."),
		Result.TotalLoadKg, Result.MaxUtilization, Result.NumWarnings, Result.NumCritical, *Persistence));
}

FReply SScenoWorkspace::OnRunSceneRigging()
{
	if (!EnsureDataSession() || !Database.IsValid())
	{
		return FReply::Handled();
	}

	const double CapacityKg = RiggingCapacityBox.IsValid()
		? FCString::Atod(*RiggingCapacityBox->GetText().ToString()) : 0.0;
	if (CapacityKg <= 0.0)
	{
		SetStatus(TEXT("Rigging : capacite de palan invalide (kg > 0 attendu)."));
		return FReply::Handled();
	}

	FScenoRiggingSceneSettings Settings;
	Settings.Section = ScenoRiggingScene::MakeExampleSection();
	Settings.HoistCapacityKg = CapacityKg;

	FScenoStructure Structure;
	TArray<FString> Warnings;
	FString Error;
	if (!ScenoRiggingScene::BuildFromProject(*Database, ProjectId(), Settings, Structure, Warnings, Error))
	{
		RiggingState.Reset();
		RefreshRiggingResults();
		SetStatus(FString::Printf(TEXT("Rigging scene : %s"), *Error));
		if (RiggingSummaryText.IsValid())
		{
			RiggingSummaryText->SetText(FText::FromString(FString::Printf(TEXT("Calcul impossible : %s"), *Error)));
			RiggingSummaryText->SetColorAndOpacity(FSlateColor(ScenoSafetyFactors::StatusColor(EScenoRiggingStatus::Critical)));
		}
		return FReply::Handled();
	}

	FScenoStructureResult Result;
	if (!ScenoTrussSolver::Solve(Structure, Result, Error))
	{
		RiggingState.Reset();
		RefreshRiggingResults();
		SetStatus(FString::Printf(TEXT("Rigging scene : %s"), *Error));
		return FReply::Handled();
	}

	ApplyRigging(Structure, Result, Warnings, Settings.StructureId);
	ScenoRiggingPersistence::SaveStructure(*Database, ProjectId(), Settings.StructureId, Structure, Error);

	SetStatus(FString::Printf(
		TEXT("Rigging scene : %d pont(s), charge %.1f kg, utilisation max %.0f %%, alertes %d/%d."),
		Result.Spans.Num(), Result.TotalLoadKg, Result.MaxUtilization * 100.0,
		Result.NumWarnings, Result.NumCritical));
	return FReply::Handled();
}

void SScenoWorkspace::ApplyRigging(const FScenoStructure& Structure, const FScenoStructureResult& Result,
	const TArray<FString>& Warnings, const FString& StructureId)
{
	RiggingState = MakeShared<FScenoRiggingViewState>();
	RiggingState->Structure = Structure;
	RiggingState->Result = Result;
	RiggingState->Warnings = Warnings;
	RiggingState->StructureId = StructureId;
	RefreshRiggingResults();
}

void SScenoWorkspace::RefreshRiggingResults()
{
	if (!RiggingResultsBox.IsValid())
	{
		return;
	}
	RiggingResultsBox->ClearChildren();

	if (!RiggingState.IsValid())
	{
		if (RiggingSummaryText.IsValid())
		{
			RiggingSummaryText->SetText(LOCTEXT("RiggingNoResult", "Aucun calcul. Choisissez une capacite puis Calculer depuis la scene."));
			RiggingSummaryText->SetColorAndOpacity(FSlateColor(FLinearColor::White));
		}
		return;
	}

	const FScenoStructureResult& Result = RiggingState->Result;
	const FLinearColor SummaryColor = Result.HasCriticalAlerts()
		? ScenoSafetyFactors::StatusColor(EScenoRiggingStatus::Critical)
		: Result.NumWarnings > 0 ? ScenoSafetyFactors::StatusColor(EScenoRiggingStatus::Warning)
		: ScenoSafetyFactors::StatusColor(EScenoRiggingStatus::Ok);
	if (RiggingSummaryText.IsValid())
	{
		RiggingSummaryText->SetText(FText::FromString(FString::Printf(
			TEXT("%s : %d pont(s), charge totale %.1f kg, utilisation max %.0f %% · %d alerte(s) rouge, %d orange."),
			RiggingState->Structure.Name.IsEmpty() ? TEXT("Structure") : *RiggingState->Structure.Name,
			Result.Spans.Num(), Result.TotalLoadKg, Result.MaxUtilization * 100.0,
			Result.NumCritical, Result.NumWarnings)));
		RiggingSummaryText->SetColorAndOpacity(FSlateColor(SummaryColor));
	}

	for (const FScenoSpanResult& SpanResult : Result.Spans)
	{
		const FScenoTrussSpan* Span = RiggingState->Structure.Spans.FindByPredicate(
			[&SpanResult](const FScenoTrussSpan& Candidate) { return Candidate.Id == SpanResult.SpanId; });
		const FScenoTrussSection* Section = Span != nullptr
			? RiggingState->Structure.FindSection(Span->SectionId) : nullptr;
		const FLinearColor Color = ScenoSafetyFactors::StatusColor(SpanResult.Status);
		const float Percent = FMath::Clamp(static_cast<float>(SpanResult.Utilization), 0.0f, 1.0f);

		TArray<FString> LoadTexts;
		if (Span != nullptr)
		{
			for (const FScenoLoad& Load : Span->Loads)
			{
				LoadTexts.Add(FString::Printf(TEXT("%s %.1f kg @ %.2f m"),
					*Load.Name, Load.MassKg, Load.PositionM));
			}
		}

		RiggingResultsBox->AddSlot().AutoHeight().Padding(3.f)
		[
			SNew(SBorder)
			.BorderImage(FAppStyle::GetBrush("ToolPanel.GroupBorder"))
			.BorderBackgroundColor(Color.CopyWithNewOpacity(0.12f))
			.Padding(6.f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(TEXT("%s · %.2f m · %s"),
						*SpanResult.SpanId, SpanResult.LengthM,
						*ScenoSafetyFactors::StatusLabel(SpanResult.Status))))
					.ColorAndOpacity(FSlateColor(Color))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f)
				[
					SNew(SBox).HeightOverride(8.f)
					[
						SNew(SProgressBar)
						.Percent_Lambda([Percent]() { return TOptional<float>(Percent); })
						.FillColorAndOpacity(FSlateColor(Color))
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock)
					.Text(FText::FromString(FString::Printf(
						TEXT("Utilisation %.0f %% · RA %.1f / RB %.1f kg · fleche %.1f mm (L/%.0f)"),
						SpanResult.Utilization * 100.0, SpanResult.ReactionAKg, SpanResult.ReactionBKg,
						SpanResult.MaxDeflectionMm, Section != nullptr ? Section->DeflectionLimitRatio : 0.0)))
					.AutoWrapText(true)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 0.f)
				[
					SNew(STextBlock)
					.Text(FText::FromString(LoadTexts.Num() > 0
						? FString::Printf(TEXT("Charges : %s"), *FString::Join(LoadTexts, TEXT(" · ")))
						: TEXT("Aucune charge ponctuelle.")))
					.AutoWrapText(true)
					.ColorAndOpacity(FLinearColor(0.72f, 0.80f, 0.90f, 1.0f))
				]
			]
		];
	}

	if (Result.Hoists.Num() > 0)
	{
		RiggingResultsBox->AddSlot().AutoHeight().Padding(6.f, 8.f, 6.f, 2.f)
		[
			SNew(STextBlock).Text(LOCTEXT("RiggingHoists", "Points de levage"))
			.ColorAndOpacity(FLinearColor(0.95f, 0.85f, 0.45f, 1.0f))
		];
		for (const FScenoHoistResult& Hoist : Result.Hoists)
		{
			RiggingResultsBox->AddSlot().AutoHeight().Padding(6.f, 1.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("%s · %.1f / %.1f kg · %.2f:1 · %s"),
					Hoist.Name.IsEmpty() ? *Hoist.HoistId : *Hoist.Name,
					Hoist.LoadKg, Hoist.CapacityKg, Hoist.SafetyFactor,
					*ScenoSafetyFactors::StatusLabel(Hoist.Status))))
				.ColorAndOpacity(FSlateColor(ScenoSafetyFactors::StatusColor(Hoist.Status)))
			];
		}
	}

	if (Result.Alerts.Num() > 0)
	{
		RiggingResultsBox->AddSlot().AutoHeight().Padding(6.f, 8.f, 6.f, 2.f)
		[
			SNew(STextBlock).Text(LOCTEXT("RiggingAlerts", "Alertes"))
			.ColorAndOpacity(FLinearColor(0.95f, 0.85f, 0.45f, 1.0f))
		];
		for (const FScenoRiggingAlert& Alert : Result.Alerts)
		{
			RiggingResultsBox->AddSlot().AutoHeight().Padding(6.f, 1.f)
			[
				SNew(STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("[%s] %s : %s"),
					*ScenoSafetyFactors::StatusLabel(Alert.Severity), *Alert.Code, *Alert.Message)))
				.ColorAndOpacity(FSlateColor(ScenoSafetyFactors::StatusColor(Alert.Severity)))
				.AutoWrapText(true)
			];
		}
	}

	for (const FString& Warning : RiggingState->Warnings)
	{
		RiggingResultsBox->AddSlot().AutoHeight().Padding(6.f, 1.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(FString::Printf(TEXT("Avertissement : %s"), *Warning)))
			.ColorAndOpacity(FLinearColor(0.92f, 0.68f, 0.30f, 1.0f))
			.AutoWrapText(true)
		];
	}
}

FReply SScenoWorkspace::OnExportRiggingPdf()
{
	if (!RiggingState.IsValid())
	{
		SetStatus(TEXT("Rigging : aucun calcul a exporter."));
		return FReply::Handled();
	}

	const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoRigging");
	IFileManager::Get().MakeDirectory(*Directory, true);
	const FString Path = Directory / FString::Printf(TEXT("rigging-%s.pdf"),
		*FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")));
	FString Error;
	if (ScenoRiggingReport::WritePdf(RiggingState->Structure, RiggingState->Result, ProjectId(), Path, Error))
	{
		SetStatus(FString::Printf(TEXT("Rigging PDF ecrit : %s"), *Path));
	}
	else
	{
		SetStatus(FString::Printf(TEXT("Rigging PDF : %s"), *Error));
	}
	return FReply::Handled();
}

FReply SScenoWorkspace::OnExportRiggingCsv()
{
	if (!RiggingState.IsValid())
	{
		SetStatus(TEXT("Rigging : aucun calcul a exporter."));
		return FReply::Handled();
	}

	const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoRigging");
	IFileManager::Get().MakeDirectory(*Directory, true);
	const FString Path = Directory / FString::Printf(TEXT("rigging-%s.csv"),
		*FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")));
	FString Error;
	if (ScenoRiggingReport::WriteCsv(RiggingState->Structure, RiggingState->Result, Path, TEXT(';'), Error))
	{
		SetStatus(FString::Printf(TEXT("Rigging CSV ecrit : %s"), *Path));
	}
	else
	{
		SetStatus(FString::Printf(TEXT("Rigging CSV : %s"), *Error));
	}
	return FReply::Handled();
}

void SScenoWorkspace::RefreshMarket()
{
	const TArray<FString> Installed = FScenoPluginInstaller::ListInstalled(
		FScenoPluginInstaller::GetDefaultInstallRoot());
	SetStatus(Installed.Num() == 0
		? FString::Printf(TEXT("Aucun plugin installe dans %s."),
			*FScenoPluginInstaller::GetDefaultInstallRoot())
		: FString::Printf(TEXT("%d plugin(s) installe(s) : %s"),
			Installed.Num(), *FString::Join(Installed, TEXT(", "))));
}

TSharedRef<SWidget> SScenoWorkspace::MakeTeamPanel()
{
	return SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("TeamTitle", "Collaboration de la scene"))
			.Font(FAppStyle::GetFontStyle("HeadingExtraSmall"))
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 0.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).Padding(0.f, 0.f, 6.f, 0.f)
			[
				SNew(SBox).HeightOverride(24.f)
				[
					SAssignNew(TeamNameBox, SEditableTextBox)
					.HintText(LOCTEXT("TeamNameHint", "Votre nom"))
				]
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
			[
				SNew(SButton)
				.Text(LOCTEXT("TeamJoin", "Rejoindre"))
				.OnClicked(this, &SScenoWorkspace::OnJoinTeam)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(2.f, 0.f)
			[
				SNew(SButton)
				.Text(LOCTEXT("TeamLeave", "Quitter"))
				.OnClicked(this, &SScenoWorkspace::OnLeaveTeam)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f, 2.f)
		[
			SNew(STextBlock)
			.Text(LOCTEXT("TeamHelp", "La base du projet porte la presence, les verrous et le journal. Une modification fondee sur une revision devenue ancienne est refusee et listee comme conflit : la scene n'est jamais ecrasee."))
			.AutoWrapText(true)
			.ColorAndOpacity(FLinearColor(0.75f, 0.78f, 0.82f, 1.0f))
		]
		+ SVerticalBox::Slot().FillHeight(1.f).Padding(4.f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
				[
					SAssignNew(TeamPeersBox, SVerticalBox)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
				[
					SAssignNew(TeamLocksBox, SVerticalBox)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
				[
					SAssignNew(TeamChangesBox, SVerticalBox)
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f)
				[
					SAssignNew(TeamConflictsBox, SVerticalBox)
				]
			]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(4.f)
		[
			SAssignNew(TeamStatusText, STextBlock)
			.Text(LOCTEXT("TeamNoPeers", "Aucun pair actif."))
			.AutoWrapText(true)
		];
}

void SScenoWorkspace::RefreshTeamPanel()
{
	if (!TeamPeersBox.IsValid())
	{
		return;
	}

	TeamPeersBox->ClearChildren();
	TeamLocksBox->ClearChildren();
	TeamChangesBox->ClearChildren();
	TeamConflictsBox->ClearChildren();

	if (!EnsureDataSession() || !Database.IsValid())
	{
		TeamPeersBox->AddSlot().AutoHeight().Padding(2.f)
		[
			SNew(STextBlock).Text(LOCTEXT("TeamNoSession", "Session de donnees indisponible."))
		];
		return;
	}

	// Battement de presence : un pair supprime ailleurs est oublie au lieu d'echouer.
	if (!TeamPeerId.IsEmpty())
	{
		FString BeatError;
		if (!ScenoCollaboration::RefreshPeer(*Database, TeamPeerId, BeatError))
		{
			TeamPeerId.Empty();
		}
	}

	const FLinearColor TitleColor(0.76f, 0.80f, 0.86f, 1.0f);
	const FLinearColor LineColor(0.85f, 0.87f, 0.90f, 1.0f);
	const FLinearColor MutedColor(0.66f, 0.70f, 0.75f, 1.0f);

	auto SectionTitle = [TitleColor](const FText& Text)
	{
		return SNew(STextBlock)
			.Text(Text)
			.Font(FAppStyle::GetFontStyle("NormalFontBold"))
			.ColorAndOpacity(TitleColor);
	};

	auto AddLine = [](const TSharedPtr<SVerticalBox>& Box, const FString& Line,
		const FLinearColor& Color)
	{
		Box->AddSlot().AutoHeight().Padding(2.f, 1.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(Line))
			.ColorAndOpacity(Color)
			.AutoWrapText(true)
		];
	};

	// --- Presents ---------------------------------------------------------
	TArray<FScenoPeer> Peers;
	ScenoCollaboration::ListActivePeers(*Database, ProjectId(), Peers);
	TeamPeersBox->AddSlot().AutoHeight().Padding(2.f)
	[
		SectionTitle(LOCTEXT("TeamPeersTitle", "Presents"))
	];
	for (const FScenoPeer& Peer : Peers)
	{
		const bool bSelf = Peer.Id == TeamPeerId;
		AddLine(TeamPeersBox, FString::Printf(TEXT("%s%s - vu a %s"),
			*Peer.DisplayName, bSelf ? TEXT(" (vous)") : TEXT(""),
			*FDateTime::FromUnixTimestamp(Peer.LastSeen).ToString(TEXT("%H:%M:%S"))),
			bSelf ? FLinearColor(0.55f, 0.78f, 1.0f) : LineColor);
	}
	if (Peers.Num() == 0)
	{
		AddLine(TeamPeersBox, TEXT("Aucun pair actif."), MutedColor);
	}

	auto PeerLabel = [&Peers](const FString& PeerId)
	{
		for (const FScenoPeer& Peer : Peers)
		{
			if (Peer.Id == PeerId)
			{
				return Peer.DisplayName;
			}
		}
		return PeerId.Left(8);
	};

	// --- Verrous ----------------------------------------------------------
	TArray<FScenoEntityLock> Locks;
	ScenoCollaboration::ListLocks(*Database, ProjectId(), Locks);
	TeamLocksBox->AddSlot().AutoHeight().Padding(2.f)
	[
		SectionTitle(LOCTEXT("TeamLocksTitle", "Verrous"))
	];
	for (const FScenoEntityLock& Lock : Locks)
	{
		AddLine(TeamLocksBox, FString::Printf(TEXT("%s %s - detenu par %s"),
			*Lock.EntityKind, *Lock.EntityId.Left(8), *PeerLabel(Lock.OwnerId)), LineColor);
	}
	if (Locks.Num() == 0)
	{
		AddLine(TeamLocksBox, TEXT("Aucun verrou."), MutedColor);
	}

	// --- Journal ----------------------------------------------------------
	TArray<FScenoChange> Changes;
	ScenoCollaboration::ListChanges(*Database, ProjectId(), 0, Changes);
	TeamChangesBox->AddSlot().AutoHeight().Padding(2.f)
	[
		SectionTitle(LOCTEXT("TeamChangesTitle", "Journal des modifications"))
	];
	const int32 FirstShown = FMath::Max(0, Changes.Num() - 10);
	for (int32 Index = Changes.Num() - 1; Index >= FirstShown; --Index)
	{
		const FScenoChange& Change = Changes[Index];
		AddLine(TeamChangesBox, FString::Printf(TEXT("#%lld %s %s %s %s - %s"), Change.Seq,
			*PeerLabel(Change.PeerId), *Change.Op, *Change.EntityKind,
			*Change.EntityId.Left(8), ScenoCollaboration::ChangeStateLabel(Change.State)),
			Change.State == EScenoChangeState::Conflict ? FLinearColor(0.95f, 0.62f, 0.62f) : LineColor);
	}
	if (Changes.Num() == 0)
	{
		AddLine(TeamChangesBox, TEXT("Aucun changement journalise."), MutedColor);
	}

	// --- Conflits ---------------------------------------------------------
	TArray<FScenoConflict> Conflicts;
	ScenoCollaboration::ListConflicts(*Database, ProjectId(), Conflicts, false);
	TeamConflictsBox->AddSlot().AutoHeight().Padding(2.f)
	[
		SectionTitle(LOCTEXT("TeamConflictsTitle", "Conflits ouverts"))
	];
	for (const FScenoConflict& Conflict : Conflicts)
	{
		const int64 Seq = Conflict.Seq;
		TeamConflictsBox->AddSlot().AutoHeight().Padding(2.f, 1.f)
		[
			SNew(SHorizontalBox)
			+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
			[
				SNew(STextBlock)
				.Text(FText::FromString(FString::Printf(TEXT("%s %s par %s : base %d, courant %d"),
					*Conflict.EntityKind, *Conflict.EntityId.Left(8),
					*PeerLabel(Conflict.PeerId), Conflict.BaseRevision, Conflict.CurrentRevision)))
				.ColorAndOpacity(FLinearColor(0.95f, 0.72f, 0.55f))
				.AutoWrapText(true)
			]
			+ SHorizontalBox::Slot().AutoWidth().Padding(4.f, 0.f)
			[
				SNew(SButton)
				.Text(LOCTEXT("TeamResolve", "Resoudre"))
				.OnClicked_Lambda([this, Seq]() { return OnResolveTeamConflict(Seq); })
			]
		];
	}
	if (Conflicts.Num() == 0)
	{
		AddLine(TeamConflictsBox, TEXT("Aucun conflit ouvert."), MutedColor);
	}

	if (TeamStatusText.IsValid())
	{
		TeamStatusText->SetText(FText::FromString(FString::Printf(
			TEXT("%d present(s), %d verrou(s), %d conflit(s) ouvert(s)."),
			Peers.Num(), Locks.Num(), Conflicts.Num())));
	}
}

FReply SScenoWorkspace::OnJoinTeam()
{
	if (!EnsureDataSession() || !Database.IsValid())
	{
		return FReply::Handled();
	}

	const FString Name = TeamNameBox.IsValid() ? TeamNameBox->GetText().ToString() : FString();
	FScenoPeer Peer;
	FString Error;
	if (!ScenoCollaboration::JoinPeer(*Database, ProjectId(), Name, Peer, Error))
	{
		SetStatus(FString::Printf(TEXT("Equipe : %s"), *Error));
		return FReply::Handled();
	}

	TeamPeerId = Peer.Id;
	RefreshTeamPanel();
	SetStatus(FString::Printf(TEXT("Equipe : %s present sur la scene."), *Peer.DisplayName));
	return FReply::Handled();
}

FReply SScenoWorkspace::OnLeaveTeam()
{
	if (bDataSessionOpen && Database.IsValid() && !TeamPeerId.IsEmpty())
	{
		FString Error;
		if (!ScenoCollaboration::LeavePeer(*Database, TeamPeerId, Error))
		{
			SetStatus(FString::Printf(TEXT("Equipe : %s"), *Error));
		}
		TeamPeerId.Empty();
	}
	RefreshTeamPanel();
	SetStatus(TEXT("Equipe : vous avez quitte la scene."));
	return FReply::Handled();
}

FReply SScenoWorkspace::OnResolveTeamConflict(int64 Seq)
{
	if (!EnsureDataSession() || !Database.IsValid())
	{
		return FReply::Handled();
	}

	FString Error;
	if (!ScenoCollaboration::ResolveConflict(*Database, Seq, TEXT("garder la version locale"), Error))
	{
		SetStatus(FString::Printf(TEXT("Conflit non resolu : %s"), *Error));
		return FReply::Handled();
	}

	RefreshTeamPanel();
	SetStatus(TEXT("Conflit marque comme resolu (version locale conservee)."));
	return FReply::Handled();
}

bool SScenoWorkspace::EnsureDataSession()
{
	if (bDataSessionOpen && Database.IsValid() && FixtureCache.IsValid())
	{
		return true;
	}

	Database = MakeUnique<FScenoDatabase>();
	const FString Path = DatabasePath();
	IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);

	FString Error;
	if (!Database->Open(Path, Error))
	{
		UE_LOG(LogScenoApp, Warning, TEXT("[ScenoUI] Base indisponible (%s) : %s"), *Path, *Error);
		SetStatus(FString::Printf(TEXT("Base indisponible : %s"), *Error));
		Database.Reset();
		bDataSessionOpen = false;
		return false;
	}
	bDataSessionOpen = true;

	FScenoProjectRepo Projects(*Database);
	DataProjectId = ProjectId();
	if (!Projects.Exists(DataProjectId))
	{
		FScenoProject Project;
		Project.Id = DataProjectId;
		Project.Name = DataProjectId;
		if (!Projects.Create(Project))
		{
			UE_LOG(LogScenoApp, Warning, TEXT("[ScenoUI] Creation du projet %s refusee."), *DataProjectId);
		}
	}

	FScenoLayerRepo Layers(*Database);
	const TArray<FScenoLayer> ExistingLayers = Layers.ListByProject(DataProjectId);
	DataLayerId = ExistingLayers.Num() > 0 ? ExistingLayers[0].Id : FString();
	if (DataLayerId.IsEmpty())
	{
		FScenoLayer Layer;
		Layer.ProjectId = DataProjectId;
		Layer.Name = TEXT("Scene");
		Layer.SortOrder = 1;
		if (Layers.Create(Layer))
		{
			DataLayerId = Layer.Id;
		}
	}

	// La palette doit exister en base : fixture.type_id reference fixture_type(id).
	FScenoFixtureRepo Repository(*Database);
	for (const FScenoPaletteType& Palette : PaletteTypes)
	{
		FScenoFixtureTypeRow Existing;
		if (Repository.GetType(Palette.Id, Existing))
		{
			// Les types de palette crees avant T8 n'avaient pas de masse : completee une fois
			// avec la valeur de demonstration, sans toucher aux autres champs de la fiche.
			if (Existing.WeightKg <= 0.0 && Palette.WeightKg > 0.0
				&& Existing.Manufacturer == TEXT("Sceno"))
			{
				Existing.WeightKg = Palette.WeightKg;
				Repository.UpsertType(Existing);
			}
			continue;
		}
		FScenoFixtureTypeRow Type;
		Type.Id = Palette.Id;
		Type.Name = Palette.Name;
		Type.Manufacturer = TEXT("Sceno");
		Type.Footprint = Palette.Footprint;
		Type.WeightKg = Palette.WeightKg;
		Type.ModesJson = FString::Printf(TEXT("[{\"name\":\"%s\",\"footprint\":%d}]"),
			Palette.DmxMode, Palette.Footprint);
		Repository.UpsertType(Type);
	}

	ChangeBus = MakeUnique<FScenoChangeBus>();
	FixtureCache = MakeUnique<FScenoFixtureCache>(*Database);
	FixtureCache->AttachToBus(*ChangeBus);
	const int32 Loaded = FixtureCache->Reload(DataProjectId);

	SyncSceneFromCache();

	UE_LOG(LogScenoApp, Display,
		TEXT("[ScenoUI] Session donnees : base=%s projet=%s calque=%s fixtures_en_cache=%d acteurs=%d base_fixtures=%d"),
		*Path, *DataProjectId, *DataLayerId, Loaded, SceneFixtureIds.Num(),
		Repository.CountByProject(DataProjectId));

	SetStatus(FString::Printf(TEXT("Base ouverte : %d fixture(s) au cache, %d projecteur(s) en scene."),
		Loaded, SceneFixtureIds.Num()));
	RefreshTypesPanel();
	RefreshCablesPanel();

	// T11 : la fenetre se declare presente des l'ouverture de la session. Un pair laisse par
	// une session precedente du meme processus est retire d'abord pour ne pas le doubler.
	if (!TeamPeerId.IsEmpty())
	{
		ScenoCollaboration::LeavePeer(*Database, TeamPeerId, Error);
		TeamPeerId.Empty();
	}
	FScenoPeer SelfPeer;
	if (ScenoCollaboration::JoinPeer(*Database, DataProjectId, FPlatformProcess::UserName(),
		SelfPeer, Error))
	{
		TeamPeerId = SelfPeer.Id;
	}
	else
	{
		UE_LOG(LogScenoApp, Warning, TEXT("[ScenoUI] Presence non enregistree : %s"), *Error);
	}
	return true;
}

AActor* SScenoWorkspace::SpawnFixtureActor(const FString& TypeId, const FString& FixtureId,
	const FVector& Location, const FRotator& Rotation, const FString& Label)
{
	UWorld* World = GEditor != nullptr ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (World == nullptr)
	{
		return nullptr;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// E09 : le projecteur est un vrai acteur typé (racine, corps, faisceau, composant
	// d'entite, proprietes de patch) et non plus un AActor nu configure a la main.
	AScenoFixtureActor* Actor = World->SpawnActor<AScenoFixtureActor>(
		AScenoFixtureActor::StaticClass(), Location, Rotation, Params);
	if (Actor == nullptr)
	{
		return nullptr;
	}

	Actor->FixtureId = FixtureId;
	Actor->TypeId = TypeId;

	// Photometrie : module separe (ScenoPhotometry), attachee a la racine de l'acteur.
	UScenoPhotometryComponent* Photo = NewObject<UScenoPhotometryComponent>(Actor, TEXT("Photometry"));
	Photo->SetupAttachment(Actor->GetRootComponent());
	Photo->SourceId = FixtureId.IsEmpty()
		? FString::Printf(TEXT("%s_%d"), *TypeId, DroppedFixtures) : FixtureId;
	Actor->AddInstanceComponent(Photo);
	Photo->RegisterComponent();

	Actor->SetFixtureLabel(Label);
	return Actor;
}

void SScenoWorkspace::SyncSceneFromCache()
{
	if (!FixtureCache.IsValid())
	{
		return;
	}

	UWorld* World = GEditor != nullptr ? GEditor->GetEditorWorldContext().World() : nullptr;

	// Index du monde construit une seule fois : sans lui, chaque fixture parcourait tous
	// les acteurs (O(fixtures x acteurs)) deux fois, une pour le label neuf et une pour
	// l'ancien. Les anciens labels sont classes par type pour la reprise E02.
	TMap<FString, AActor*> ActorsByLabel;
	TMap<FString, TArray<AActor*>> LegacyActorsByType;
	if (World != nullptr)
	{
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			const FString ActorLabel = It->GetActorLabel();
			if (ActorLabel.IsEmpty())
			{
				continue;
			}
			ActorsByLabel.Add(ActorLabel, *It);

			const FString LegacyType = ScenoFixtureNaming::LegacyTypeToken(ActorLabel);
			if (!LegacyType.IsEmpty())
			{
				LegacyActorsByType.FindOrAdd(LegacyType).Add(*It);
			}
		}
	}

	for (const TPair<FString, FScenoFixture>& Pair : FixtureCache->GetAll())
	{
		if (SceneFixtureIds.Contains(Pair.Key))
		{
			continue;
		}

		// Une fenetre rouverte dans la meme session retrouve l'acteur deja cree : on le reliait
		// au cache au lieu d'en empiler un second. Le label vient de la convention E02, la meme
		// que celle utilisee au depot, sans quoi la recherche echouerait.
		const FString Label = ScenoFixtureNaming::MakeLabel(Pair.Value.TypeId, Pair.Key);
		AActor* Actor = ActorsByLabel.FindRef(Label);
		if (Actor == nullptr)
		{
			// Reprise des scenes enregistrees avant la convention (E02) : leurs acteurs
			// portent Fixture_<type>_<compteur>. Seul le seau du type de la fixture est
			// parcouru ; on renomme l'acteur trouve au lieu d'en ajouter un second.
			if (const TArray<AActor*>* Candidates =
				LegacyActorsByType.Find(ScenoFixtureNaming::TypeToken(Pair.Value.TypeId)))
			{
				for (AActor* Candidate : *Candidates)
				{
					if (!ScenoFixtureNaming::IsLegacyLabelFor(Candidate->GetActorLabel(),
						Pair.Value.TypeId, Candidate->GetActorLocation(), Pair.Value.Location))
					{
						continue;
					}
					Candidate->SetActorLabel(Label);
					Actor = Candidate;
					break;
				}
			}
		}
		if (Actor == nullptr)
		{
			Actor = SpawnFixtureActor(Pair.Value.TypeId, Pair.Key, Pair.Value.Location,
				Pair.Value.Rotation, Label);
		}
		if (Actor == nullptr)
		{
			continue;
		}
		SceneFixtureIds.Add(Pair.Key);
		FixtureCache->BindActor(Pair.Key, Actor);
		// L'index reste vrai pour les fixtures suivantes de la meme passe.
		ActorsByLabel.Add(Label, Actor);
	}
}

void SScenoWorkspace::DropFixture(const FString& TypeId)
{
	if (!EnsureDataSession())
	{
		return;
	}
	if (GEditor == nullptr || GEditor->GetEditorWorldContext().World() == nullptr)
	{
		SetStatus(TEXT("Aucun monde editeur pour deposer la fixture."));
		return;
	}

	const FScenoPaletteType* Palette = FindPaletteType(TypeId);
	const int32 Footprint = Palette != nullptr ? Palette->Footprint : 16;
	const FString DmxMode = Palette != nullptr ? Palette->DmxMode : TEXT("Basic");

	// Premier bloc d'adresses libre pour l'empreinte du type, univers par univers.
	FScenoFixtureRepo Repository(*Database);
	int32 Universe = 1;
	int32 Address = 1;
	while (Repository.CountAtAddressInProject(DataProjectId, Universe, Address) > 0)
	{
		Address += Footprint;
		if (Address + Footprint - 1 > 512)
		{
			Address = 1;
			++Universe;
		}
		if (Universe > 8)
		{
			SetStatus(TEXT("Aucun bloc DMX libre sur les 8 univers du patch."));
			return;
		}
	}

	const FVector Location(200.f * DroppedFixtures, 0.f, 400.f);
	const FString FixtureId = FGuid::NewGuid().ToString(EGuidFormats::DigitsWithHyphens);
	// Label derive du type et de l'identifiant (convention E02), jamais d'un compteur :
	// un compteur ne survit pas a la fermeture de la fenetre et creerait un doublon a la relecture.
	AActor* Actor = SpawnFixtureActor(TypeId, FixtureId, Location, FRotator::ZeroRotator,
		ScenoFixtureNaming::MakeLabel(TypeId, FixtureId));
	if (Actor == nullptr)
	{
		SetStatus(TEXT("Spawn de la fixture impossible."));
		return;
	}
	++DroppedFixtures;

	FScenoFixture Fixture;
	Fixture.Id = FixtureId;
	Fixture.ProjectId = DataProjectId;
	Fixture.LayerId = DataLayerId;
	Fixture.TypeId = TypeId;
	Fixture.DmxMode = DmxMode;
	Fixture.Universe = Universe;
	Fixture.Address = Address;
	Fixture.Location = Location;
	Fixture.Rotation = FRotator::ZeroRotator;

	if (!Repository.Insert(Fixture))
	{
		const FString Error = Database->GetLastError();
		UE_LOG(LogScenoApp, Warning, TEXT("[ScenoUI] Ecriture fixture %s refusee : %s"), *TypeId, *Error);
		SetStatus(FString::Printf(TEXT("Ecriture en base refusee : %s"), *Error));
		return;
	}

	// Publication sur le bus : le cache applique la creation sans relire la base, et toute
	// autre vue branchee sur le meme canal voit la fixture.
	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(
		EScenoChangeOrigin::Viewport3D, EScenoEntityKind::Fixture, Fixture.Revision);
	TMap<FName, FString> Values;
	Values.Add(TEXT("project_id"), Fixture.ProjectId);
	Values.Add(TEXT("layer_id"), Fixture.LayerId);
	Values.Add(TEXT("type_id"), Fixture.TypeId);
	Values.Add(TEXT("dmx_mode"), Fixture.DmxMode);
	Values.Add(TEXT("universe"), FString::FromInt(Fixture.Universe));
	Values.Add(TEXT("address"), FString::FromInt(Fixture.Address));
	Values.Add(TEXT("pos_x"), FString::SanitizeFloat(Fixture.Location.X));
	Values.Add(TEXT("pos_y"), FString::SanitizeFloat(Fixture.Location.Y));
	Values.Add(TEXT("pos_z"), FString::SanitizeFloat(Fixture.Location.Z));
	Values.Add(TEXT("rot_pitch"), FString::SanitizeFloat(Fixture.Rotation.Pitch));
	Values.Add(TEXT("rot_yaw"), FString::SanitizeFloat(Fixture.Rotation.Yaw));
	Values.Add(TEXT("rot_roll"), FString::SanitizeFloat(Fixture.Rotation.Roll));
	Values.Add(TEXT("meta_json"), Fixture.MetaJson);
	ChangeSet.AddCreatedEntity(Fixture.Id, TArray<FScenoFieldChange>(), MoveTemp(Values));
	ChangeBus->Publish(ChangeSet);

	SceneFixtureIds.Add(Fixture.Id);
	FixtureCache->BindActor(Fixture.Id, Actor);

	const int32 InCache = FixtureCache->Num();
	const int32 InBase = Repository.CountByProject(DataProjectId);
	UE_LOG(LogScenoApp, Display,
		TEXT("[ScenoUI] Fixture deposee %s : id=%s patch=%d.%d-%d cache=%d base=%d acteur=%d"),
		*TypeId, *Fixture.Id, Fixture.Universe, Fixture.Address, Fixture.Address + Footprint - 1,
		InCache, InBase, SceneFixtureIds.Num());
	SetStatus(FString::Printf(
		TEXT("Fixture %s enregistree : id %s, patch %d.%d-%d ; cache %d, base %d."),
		*TypeId, *Fixture.Id.Left(8), Fixture.Universe, Fixture.Address,
		Fixture.Address + Footprint - 1, InCache, InBase));
}

FString SScenoWorkspace::DatabasePath() const
{
	return FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("ScenoData"), TEXT("sceno.db"));
}

FString SScenoWorkspace::ProjectId() const
{
	const FString ProjectFile = FPaths::GetBaseFilename(FPaths::GetProjectFilePath());
	return ProjectFile.IsEmpty() ? TEXT("ScenoSuite") : ProjectFile;
}

#undef LOCTEXT_NAMESPACE
