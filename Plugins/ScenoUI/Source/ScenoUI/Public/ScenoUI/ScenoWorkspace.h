// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Layout/ScenoLabelSheet.h"
#include "Layout/ScenoSheet.h"
#include "Export/ScenoSnapshot.h"
#include "Scene/ScenoRoom.h"
#include "Validation/ScenoValidation.h"
#include "Widgets/SCompoundWidget.h"

class SScenoFixturePaletteItem;
class SScenoDropZone;
class FScenoChangeBus;
class FScenoDatabase;
class FScenoFixtureCache;
struct FScenoRiggingViewState;
struct FScenoStructure;
struct FScenoStructureResult;

DECLARE_DELEGATE_OneParam(FOnScenoFixtureDropped, const FString& /*TypeId*/);

/** Operation de drag & drop d'un type de fixture vers la scene. */
class FScenoFixtureDragDrop : public FDragDropOperation
{
public:
	DRAG_DROP_OPERATOR_TYPE(FScenoFixtureDragDrop, FDragDropOperation)

	FString TypeId;
	FString Label;

	static TSharedRef<FScenoFixtureDragDrop> New(const FString& InTypeId, const FString& InLabel)
	{
		TSharedRef<FScenoFixtureDragDrop> Operation = MakeShared<FScenoFixtureDragDrop>();
		Operation->TypeId = InTypeId;
		Operation->Label = InLabel;
		return Operation;
	}
};

/** Element de palette draggable. */
class SScenoFixturePaletteItem : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SScenoFixturePaletteItem) {}
		SLATE_ARGUMENT(FString, TypeId)
		SLATE_ARGUMENT(FString, Label)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual FReply OnMouseButtonDown(const FGeometry& Geometry, const FPointerEvent& Event) override;
	virtual FReply OnDragDetected(const FGeometry& Geometry, const FPointerEvent& Event) override;

private:
	FString TypeId;
	FString Label;
};

/** Zone de depot : accepte une fixture et la fait spawner dans le niveau. */
class SScenoDropZone : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SScenoDropZone) {}
		SLATE_EVENT(FOnScenoFixtureDropped, OnFixtureDropped)
		SLATE_ARGUMENT(FText, Hint)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual FReply OnDrop(const FGeometry& Geometry, const FDragDropEvent& Event) override;
	virtual FReply OnDragOver(const FGeometry& Geometry, const FDragDropEvent& Event) override;
	virtual void OnDragLeave(const FDragDropEvent& Event) override;

private:
	FOnScenoFixtureDropped OnFixtureDropped;
	TSharedPtr<class SBorder> Border;
};

/** Fenetre principale : Photometrie, Layout, Rigging, Fixtures, fiches, cablage, validation, export et Marketplace. */
class SScenoWorkspace : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SScenoWorkspace) {}
	SLATE_END_ARGS()

	/** Declares ici : les membres donnees sont detruits dans le .cpp ou leurs types sont complets. */
	SScenoWorkspace();
	void Construct(const FArguments& InArgs);
	virtual ~SScenoWorkspace() override;

	static void OpenTab();

	/** Depot d'une fixture depuis la palette : ecrit la ligne, publie le change set et lie l'acteur. */
	void DropFixture(const FString& TypeId);

private:
	TSharedRef<SWidget> MakeToolbar();
	TSharedRef<SWidget> MakePhotometryPanel();
	TSharedRef<SWidget> MakeLayoutPanel();
	TSharedRef<SWidget> MakeRiggingPanel();
	TSharedRef<SWidget> MakeFixturesPanel();
	TSharedRef<SWidget> MakeTypesPanel();
	TSharedRef<SWidget> MakeCablesPanel();
	TSharedRef<SWidget> MakeValidationPanel();
	TSharedRef<SWidget> MakeExportPanel();
	TSharedRef<SWidget> MakeMarketPanel();
	TSharedRef<SWidget> MakeRoomPanel();
	TSharedRef<SWidget> MakeVersionsPanel();
	TSharedRef<SWidget> MakeTeamPanel();


public:
	/** Bascule la fenetre sur une section (0 = Photometrie ... 7 = Export) : preuves automatisees. */
	void ShowPanel(int32 Index);

private:
	void SetStatus(const FString& Message);
	/** Reconstruit la liste des fiches techniques et le formulaire du type selectionne (T3). */
	void RefreshTypesPanel(bool bRebuildFields = true);
	void SelectMetadataType(const FString& TypeId);
	void ApplyMetadataField(const FString& Field, const FText& Text);
	/** Reconstruit la liste des cables et le patch DMX du projet (T4). */
	void RefreshCablesPanel();
	void OnCableFilterChanged(const FText& Text);
	FReply OnToggleCableSort();
	FReply OnAutoPatch();
	FReply OnDeleteSelectedCable();
	void SelectCableRow(const FString& CableId);
	void SelectPatchFixture(const FString& FixtureId);
	FReply OnApplyPatchAddress();
	FReply OnApplyCableLength();
	/** Construit les cases a cocher des regles de validation (T5). */
	void RefreshValidationRules();
	/** Recharge l'instantane du projet et execute les regles actives, sans modifier la scene. */
	void RunValidation();
	FReply OnRunValidation();
	FReply OnEnableAllValidationRules();
	void SetValidationRuleEnabled(const FString& RuleId, bool bEnabled);
	/** Ecrit les formats selectionnes dans le dossier d'export (T6). */
	void RunExport();
	/** Traduit les reglages du panneau en options de planche. */
	FScenoLabelSheetOptions MakeLabelOptions() const;
	FReply OnExport();
	FReply OnOpenExportFolder();

	void RunPhotometry();
	void AddSheet();
	void RunRigging();
	/** Construit les ponts depuis les calques et les poids de fixtures, puis affiche les charges (T8). */
	FReply OnRunSceneRigging();
	FReply OnExportRiggingPdf();
	FReply OnExportRiggingCsv();
	void ApplyRigging(const FScenoStructure& Structure, const FScenoStructureResult& Result,
		const TArray<FString>& Warnings, const FString& StructureId);
	void RefreshRiggingResults();
	void RefreshMarket();
	/** Charge la salle active du projet et met a jour le panneau Salle (T9). */
	void RefreshRoomPanel();
	void SelectRoomTemplate(const FString& TemplateId);
	FReply OnApplyRoomDimensions();
	FReply OnShowRoomInViewport();
	FReply OnClearRoom();
	void ApplyRoomToViewport();
	bool SaveRoom(FString& OutError);
	void RefreshVersionsPanel();
	FReply OnCreateSnapshot();
	FReply OnRestoreSnapshot(FString Path);
	FReply OnCompareSnapshot(FString Path);
	FReply OnDeleteSnapshot(FString Path);
	/** Recharge la presence, les verrous, le journal et les conflits de l'onglet Equipe (T11). */
	void RefreshTeamPanel();
	FReply OnJoinTeam();
	FReply OnLeaveTeam();
	FReply OnResolveTeamConflict(int64 Seq);

	/** Ouvre la base si besoin, garantit projet/calque/types, charge le cache et synchronise la scene. */
	bool EnsureDataSession();
	/** Cree un projecteur (racine + Beam + Photometry) pour une fixture deja connue. */
	AActor* SpawnFixtureActor(const FString& TypeId, const FString& FixtureId,
		const FVector& Location, const FRotator& Rotation, const FString& Label);
	/** Cree les acteurs des fixtures chargees depuis la base qui n'ont pas encore de projecteur. */
	void SyncSceneFromCache();

	FString DatabasePath() const;
	FString ProjectId() const;

	TSharedPtr<SWidgetSwitcher> Switcher;
	TSharedPtr<STextBlock> StatusText;
	TSharedPtr<STextBlock> PanelText;
	TSharedPtr<class SVerticalBox> TypeListBox;
	TSharedPtr<class SVerticalBox> TypeFieldsBox;
	TSharedPtr<STextBlock> MetadataStatus;
	FString MetadataTypeId;
	TSharedPtr<class SVerticalBox> CableListBox;
	TSharedPtr<class SVerticalBox> PatchListBox;
	TSharedPtr<STextBlock> CablesStatus;
	TSharedPtr<FScenoRiggingViewState> RiggingState;
	TSharedPtr<class SVerticalBox> RiggingResultsBox;
	TSharedPtr<STextBlock> RiggingSummaryText;
	TSharedPtr<class SEditableTextBox> RiggingCapacityBox;
	FScenoRoom ActiveRoom;
	bool bRoomLoaded = false;
	TSharedPtr<class SEditableTextBox> RoomWidthBox;
	TSharedPtr<class SEditableTextBox> RoomDepthBox;
	TSharedPtr<class SEditableTextBox> RoomHeightBox;
	TSharedPtr<STextBlock> RoomStatusText;
	TSharedPtr<class SEditableTextBox> SnapshotNameBox;
	TSharedPtr<class SVerticalBox> SnapshotListBox;
	TSharedPtr<STextBlock> SnapshotStatusText;
	TArray<FScenoSnapshotInfo> SnapshotInfos;
	TSharedPtr<class SEditableTextBox> TeamNameBox;
	TSharedPtr<class SVerticalBox> TeamPeersBox;
	TSharedPtr<class SVerticalBox> TeamLocksBox;
	TSharedPtr<class SVerticalBox> TeamChangesBox;
	TSharedPtr<class SVerticalBox> TeamConflictsBox;
	TSharedPtr<STextBlock> TeamStatusText;
	/** Pair de cette fenetre dans la scene ; vide tant que la session n'est pas rejointe. */
	FString TeamPeerId;
	FString CableFilter;
	bool bSortCablesByLength = false;
	FString SelectedCableId;
	FString SelectedPatchFixtureId;
	int32 PatchUniverse = 1;
	int32 PatchAddress = 1;
	TSharedPtr<class SEditableTextBox> PatchUniverseBox;
	TSharedPtr<class SEditableTextBox> PatchAddressBox;
	TSharedPtr<class SEditableTextBox> CableLengthBox;
	TSharedPtr<class SVerticalBox> ValidationRuleList;
	TSharedPtr<class SVerticalBox> ValidationIssueList;
	TSharedPtr<STextBlock> ValidationSummary;
	TArray<FScenoValidationRuleInfo> ValidationRuleInfos;
	TArray<FScenoValidationIssue> ValidationIssues;
	TSet<FString> DisabledValidationRules;
	bool bExportPdf = true;
	bool bExportJson = true;
	bool bExportEquipment = true;
	bool bExportPatch = false;
	bool bExportCabling = false;
	bool bExportLabels = false;
	/** Reglages de la planche d'etiquettes, lus par MakeLabelOptions(). */
	int32 LabelCopiesPerCable = 2;
	/** Index dans LabelPaperOptions : 0 = A4, 1 = A3, ... 4 = A0. */
	int32 LabelPaperIndex = 0;
	bool bLabelCutMarks = true;
	TArray<TSharedPtr<FString>> LabelPaperOptions;
	FString ExportDirectory;
	FString ExportSeparator = TEXT(";");
	TSharedPtr<class SEditableTextBox> ExportDirectoryBox;
	TSharedPtr<class SEditableTextBox> ExportSeparatorBox;
	TSharedPtr<STextBlock> ExportStatus;
	FScenoSheetDocument Document;
	int32 DroppedFixtures = 0;

	/** Session donnees de la fenetre : une connexion, un cache, un bus. */
	TUniquePtr<FScenoDatabase> Database;
	TUniquePtr<FScenoFixtureCache> FixtureCache;
	TUniquePtr<FScenoChangeBus> ChangeBus;
	FString DataProjectId;
	FString DataLayerId;
	bool bDataSessionOpen = false;
	/** Fixtures deja representees par un acteur dans le niveau. */
	TSet<FString> SceneFixtureIds;
};
