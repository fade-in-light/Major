// Copyright Epic Games, Inc. All Rights Reserved.

#include "Layout/ScenoLayoutExport.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Repo/ScenoCableRepo.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoInventoryRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"
#include "Vector/ScenoVectorExport.h"

namespace
{
	constexpr double PointsPerMm = 72.0 / 25.4;

	FString CsvEscape(const FString& Value, TCHAR Separator)
	{
		const FString SeparatorText = FString::Chr(Separator);
		if (Value.Contains(SeparatorText) || Value.Contains(TEXT("\"")) || Value.Contains(TEXT("\n"))
			|| Value.Contains(TEXT("\r")))
		{
			FString Escaped = Value;
			Escaped.ReplaceInline(TEXT("\""), TEXT("\"\""));
			return TEXT("\"") + Escaped + TEXT("\"");
		}
		return Value;
	}

	bool SaveUtf8Bom(const FString& Content, const FString& Path, FString& OutError)
	{
		TArray<uint8> Bytes;
		Bytes.Add(0xEF);
		Bytes.Add(0xBB);
		Bytes.Add(0xBF);
		const FTCHARToUTF8 Converted(*Content);
		Bytes.Append(reinterpret_cast<const uint8*>(Converted.Get()), Converted.Length());
		if (!FFileHelper::SaveArrayToFile(Bytes, *Path))
		{
			OutError = FString::Printf(TEXT("ecriture impossible : %s"), *Path);
			return false;
		}
		return true;
	}

	void AppendUtf8(TArray<uint8>& Bytes, const FString& Text)
	{
		const FTCHARToUTF8 Converted(*Text);
		Bytes.Append(reinterpret_cast<const uint8*>(Converted.Get()), Converted.Length());
	}

	FString EscapePdf(const FString& Text)
	{
		FString Escaped;
		for (TCHAR Character : Text)
		{
			if (Character == TEXT('(') || Character == TEXT(')') || Character == TEXT('\\'))
			{
				Escaped.AppendChar(TEXT('\\'));
				Escaped.AppendChar(Character);
			}
			else if (Character >= 32 && Character < 127)
			{
				Escaped.AppendChar(Character);
			}
			else
			{
				Escaped.AppendChar(TEXT('?'));
			}
		}
		return Escaped;
	}

	FString EscapeXml(const FString& Text)
	{
		FString Escaped = Text;
		Escaped.ReplaceInline(TEXT("&"), TEXT("&amp;"));
		Escaped.ReplaceInline(TEXT("<"), TEXT("&lt;"));
		Escaped.ReplaceInline(TEXT(">"), TEXT("&gt;"));
		return Escaped;
	}

	FString ColorToHex(const FLinearColor& Color)
	{
		const FColor Rgb = Color.ToFColor(true);
		return FString::Printf(TEXT("#%02x%02x%02x"), Rgb.R, Rgb.G, Rgb.B);
	}

	/** Transforme un point d'une vue 2D (mm papier) dans le cadre d'un viewport (mm feuille). */
	FScenoVec2 MapViewPoint(const FScenoDrawingView& View, const FScenoViewport& Viewport, const FScenoVec2& Point)
	{
		const double ScaleX = Viewport.RectSizeMm.X / FMath::Max(1.0, View.PaperWidthMm);
		const double ScaleY = Viewport.RectSizeMm.Y / FMath::Max(1.0, View.PaperHeightMm);
		const double Scale = FMath::Min(ScaleX, ScaleY);
		const double OffsetX = Viewport.RectMinMm.X + (Viewport.RectSizeMm.X - View.PaperWidthMm * Scale) * 0.5;
		const double OffsetY = Viewport.RectMinMm.Y + (Viewport.RectSizeMm.Y - View.PaperHeightMm * Scale) * 0.5;
		return FScenoVec2(OffsetX + Point.X * Scale, OffsetY + Point.Y * Scale);
	}

	void DrawRectPdf(FString& Content, const FScenoVec2& Min, const FScenoVec2& Size, double WeightMm, const FLinearColor& Color)
	{
		Content += FString::Printf(TEXT("%.3f w %.3f %.3f %.3f RG\n"), WeightMm * PointsPerMm,
			Color.R, Color.G, Color.B);
		Content += FString::Printf(TEXT("%.3f %.3f m\n"), Min.X * PointsPerMm, Min.Y * PointsPerMm);
		Content += FString::Printf(TEXT("%.3f %.3f l\n"), (Min.X + Size.X) * PointsPerMm, Min.Y * PointsPerMm);
		Content += FString::Printf(TEXT("%.3f %.3f l\n"), (Min.X + Size.X) * PointsPerMm, (Min.Y + Size.Y) * PointsPerMm);
		Content += FString::Printf(TEXT("%.3f %.3f l\n"), Min.X * PointsPerMm, (Min.Y + Size.Y) * PointsPerMm);
		Content += TEXT("h S\n");
	}

	/** Plancher d'impression : aucun texte du dossier sous 6 pt (2,12 mm). */
	constexpr double MinTextPt = 6.0;

	void DrawTextPdf(FString& Content, const FScenoVec2& Position, const FString& Text, double SizePt)
	{
		Content += FString::Printf(TEXT("BT /F1 %.2f Tf %.3f %.3f Td (%s) Tj ET\n"),
			FMath::Max(MinTextPt, SizePt), Position.X * PointsPerMm, Position.Y * PointsPerMm, *EscapePdf(Text));
	}

	void DrawPrimitivePdf(FString& Content, const FScenoDrawPrimitive& Primitive,
		const FScenoDrawingView& View, const FScenoViewport& Viewport)
	{
		if (Primitive.Type == EScenoPrimitiveType::Text)
		{
			if (Primitive.Points.Num() == 0 || Primitive.Text.IsEmpty())
			{
				return;
			}
			const FScenoVec2 Mapped = MapViewPoint(View, Viewport, Primitive.Points[0]);
			const double Scale = FMath::Min(Viewport.RectSizeMm.X / View.PaperWidthMm,
				Viewport.RectSizeMm.Y / View.PaperHeightMm);
			DrawTextPdf(Content, Mapped, Primitive.Text, Primitive.TextHeightMm * Scale * PointsPerMm);
			return;
		}

		if (Primitive.Points.Num() < 2)
		{
			return;
		}

		const double Scale = FMath::Min(Viewport.RectSizeMm.X / View.PaperWidthMm,
			Viewport.RectSizeMm.Y / View.PaperHeightMm);
		// Plancher d'impression : aucun trait sous 0,1 mm papier.
		const double WeightMm = FMath::Max(0.1, Primitive.LineWeightMm * Scale);
		Content += FString::Printf(TEXT("%.3f w\n"), WeightMm * PointsPerMm);
		Content += FString::Printf(TEXT("%.3f %.3f %.3f RG\n"), Primitive.Color.R, Primitive.Color.G, Primitive.Color.B);

		const FScenoVec2 First = MapViewPoint(View, Viewport, Primitive.Points[0]);
		Content += FString::Printf(TEXT("%.3f %.3f m\n"), First.X * PointsPerMm, First.Y * PointsPerMm);
		for (int32 Index = 1; Index < Primitive.Points.Num(); ++Index)
		{
			const FScenoVec2 Mapped = MapViewPoint(View, Viewport, Primitive.Points[Index]);
			Content += FString::Printf(TEXT("%.3f %.3f l\n"), Mapped.X * PointsPerMm, Mapped.Y * PointsPerMm);
		}
		Content += TEXT("S\n");
	}

	void DrawTitleBlockPdf(FString& Content, const FScenoTitleBlock& TitleBlock)
	{
		const FScenoVec2 Min = TitleBlock.RectMinMm;
		const FScenoVec2 Size = TitleBlock.RectSizeMm;
		DrawRectPdf(Content, Min, Size, 0.25, FLinearColor::Black);

		double Y = Min.Y + 4.0;
		const double LineHeight = 4.5;
		auto Field = [&Content, &Y, LineHeight, Min](const FString& Label, const FString& Value)
		{
			DrawTextPdf(Content, FScenoVec2(Min.X + 2.0, Y), Label + TEXT(" : ") + Value, 3.0 * PointsPerMm);
			Y += LineHeight;
		};

		Field(TEXT("Projet"), TitleBlock.ProjectName);
		Field(TEXT("Client"), TitleBlock.Client);
		Field(TEXT("Lieu"), TitleBlock.Location);
		Field(TEXT("Auteur"), TitleBlock.Author);
		Field(TEXT("Revision"), TitleBlock.Revision);
		Field(TEXT("Echelle"), TitleBlock.ScaleText);
		Field(TEXT("Date"), TitleBlock.Date.ToString(TEXT("%d/%m/%Y")));
	}

	/** Legende automatique : symboles utilises puis fixtures du patch (univers/adresse/type). */
	void DrawLegendPdf(FString& Content, const FScenoLegend& Legend)
	{
		if (!Legend.bEnabled || !Legend.IsValid())
		{
			return;
		}

		const FScenoVec2 Min = Legend.RectMinMm;
		const FScenoVec2 Size = Legend.RectSizeMm;
		DrawRectPdf(Content, Min, Size, 0.25, FLinearColor::Black);

		const double Left = Min.X + 2.0;
		const double LineHeight = 4.5;
		const int32 MaxLines = FMath::Max(0, FMath::FloorToInt((Size.Y - 18.0) / LineHeight));
		double Y = Min.Y + Size.Y - 8.0;
		int32 UsedLines = 0;

		DrawTextPdf(Content, FScenoVec2(Left, Y), TEXT("LEGENDE"), 3.5 * PointsPerMm);
		Y -= 6.0;

		auto Line = [&Content, &Y, Left, LineHeight, MaxLines, &UsedLines, Min](const FString& Text)
		{
			if (UsedLines >= MaxLines || Y < Min.Y + 4.0)
			{
				++UsedLines;
				return;
			}
			DrawTextPdf(Content, FScenoVec2(Left, Y), Text, 2.5 * PointsPerMm);
			Y -= LineHeight;
			++UsedLines;
		};

		if (Legend.bDrawSymbols)
		{
			Line(FString::Printf(TEXT("Symboles utilises : %d"), Legend.Symbols.Num()));
			for (const FScenoLegendSymbol& Symbol : Legend.Symbols)
			{
				Line(FString::Printf(TEXT("%s - %s x%d"), *Symbol.Meaning, *Symbol.SymbolId, Symbol.Count));
			}
			Y -= 1.5;
		}

		if (Legend.bDrawFixtures)
		{
			Line(FString::Printf(TEXT("Fixtures : %d"), Legend.Fixtures.Num()));
			for (const FScenoLegendFixture& Fixture : Legend.Fixtures)
			{
				Line(FString::Printf(TEXT("%s U%d/%03d %s [%s] FP%d"), *Fixture.FixtureId,
					Fixture.Universe, Fixture.Address, *Fixture.TypeName, *Fixture.LayerName,
					Fixture.Footprint));
			}
		}
	}

	void DrawSheetPdf(FString& Content, const FScenoSheet& Sheet,
		TFunctionRef<const FScenoDrawingView*(const FGuid&)> ResolveView)
	{
		const FScenoVec2 Paper = Sheet.PaperSizeMm();

		// Cadre de feuille (marge).
		DrawRectPdf(Content, FScenoVec2(0.0, 0.0), Paper, 0.5, FLinearColor::Black);

		// Viewports.
		for (const FScenoViewport& Viewport : Sheet.Viewports)
		{
			DrawRectPdf(Content, Viewport.RectMinMm, Viewport.RectSizeMm, 0.18, FLinearColor(0.6f, 0.6f, 0.6f, 1.0f));

			const FScenoDrawingView* View = ResolveView(Viewport.DrawingViewId);
			if (View != nullptr)
			{
				for (const FScenoDrawPrimitive& Primitive : View->Primitives)
				{
					DrawPrimitivePdf(Content, Primitive, *View, Viewport);
				}
				// Les cotations sont deja des primitives de la vue (etape 13).
			}

			if (!Viewport.Label.IsEmpty())
			{
				DrawTextPdf(Content, FScenoVec2(Viewport.RectMinMm.X + 2.0, Viewport.RectMinMm.Y - 3.0),
					Viewport.Label, 3.0 * PointsPerMm);
			}
		}

		// Cartouches.
		for (const FScenoTitleBlock& TitleBlock : Sheet.TitleBlocks)
		{
			DrawTitleBlockPdf(Content, TitleBlock);
		}

		// Legende automatique (symboles + patch) si la feuille en porte une.
		DrawLegendPdf(Content, Sheet.Legend);

		// Ligne de titre : nom de feuille, format, renvoi a l'echelle du cartouche.
		const FString Legend = FString::Printf(TEXT("Feuille %s - %s - echelle %s"),
			*Sheet.Name, *ScenoLayoutPaper::Name(Sheet.Paper), TEXT("voir cartouche"));
		DrawTextPdf(Content, FScenoVec2(Sheet.MarginMm, Paper.Y - 4.0), Legend, 2.5 * PointsPerMm);
	}
}

double ScenoLayoutExport::MmToPoints(double Mm)
{
	return Mm * PointsPerMm;
}

namespace
{
	/** Lignes du patch (entete incluse), sans fin de ligne. */
	void BuildPatchLines(FScenoDatabase& Database, const FString& ProjectId, TCHAR Separator,
		TArray<FString>& OutLines)
	{
		FScenoFixtureRepo Fixtures(Database);
		FScenoLayerRepo Layers(Database);

		TArray<FScenoFixture> Rows;
		Fixtures.ListByProject(ProjectId, Rows);

		TMap<FString, FString> LayerNameById;
		for (const FScenoLayer& Layer : Layers.ListByProject(ProjectId))
		{
			LayerNameById.Add(Layer.Id, Layer.Name);
		}

		OutLines.Add(FString::Printf(TEXT("Fixture%cType%cUnivers%cAdresse%cFootprint%cCalque"),
			Separator, Separator, Separator, Separator, Separator));

		for (const FScenoFixture& Fixture : Rows)
		{
			FScenoFixtureTypeRow Type;
			Fixtures.GetType(Fixture.TypeId, Type);

			const FString LayerName = LayerNameById.Contains(Fixture.LayerId)
				? LayerNameById[Fixture.LayerId] : Fixture.LayerId;

			FString Line;
			Line += CsvEscape(Fixture.Id, Separator) + Separator;
			Line += CsvEscape(Type.Name, Separator) + Separator;
			Line += FString::Printf(TEXT("%d"), Fixture.Universe) + Separator;
			Line += FString::Printf(TEXT("%d"), Fixture.Address) + Separator;
			Line += FString::Printf(TEXT("%d"), Type.Footprint) + Separator;
			Line += CsvEscape(LayerName, Separator);
			OutLines.Add(Line);
		}
	}

	void BuildInventoryLines(FScenoDatabase& Database, const FString& ProjectId, TCHAR Separator,
		TArray<FString>& OutLines)
	{
		FScenoInventoryRepo Inventory(Database);
		TArray<FScenoInventoryItem> Rows;
		Inventory.ListByProject(ProjectId, Rows);

		OutLines.Add(FString::Printf(TEXT("Type%cQuantite%cPrestataire%cTauxJournalier"),
			Separator, Separator, Separator));

		for (const FScenoInventoryItem& Item : Rows)
		{
			FString Line;
			Line += CsvEscape(Item.TypeId, Separator) + Separator;
			Line += FString::Printf(TEXT("%d"), Item.Quantity) + Separator;
			Line += CsvEscape(Item.Owner, Separator) + Separator;
			Line += FString::Printf(TEXT("%.2f"), Item.DailyRate);
			OutLines.Add(Line);
		}
	}

	void BuildCablingLines(FScenoDatabase& Database, const FString& ProjectId, TCHAR Separator,
		TArray<FString>& OutLines)
	{
		FScenoCableRepo Cables(Database);
		TArray<FScenoCable> Rows;
		Cables.ListByProject(ProjectId, Rows);

		OutLines.Add(FString::Printf(TEXT("De%cVers%cConnecteur%cLongueur%cNotes"),
			Separator, Separator, Separator, Separator));

		for (const FScenoCable& Cable : Rows)
		{
			FString Line;
			Line += CsvEscape(Cable.FromFixture, Separator) + Separator;
			Line += CsvEscape(Cable.ToFixture, Separator) + Separator;
			Line += CsvEscape(Cable.Connector, Separator) + Separator;
			Line += FString::Printf(TEXT("%.2f"), Cable.LengthM) + Separator;
			Line += CsvEscape(Cable.Notes, Separator);
			OutLines.Add(Line);
		}
	}

	/** Liste de materiel agregee : une ligne par type effectivement present en scene. */
	void BuildEquipmentLines(FScenoDatabase& Database, const FString& ProjectId, TCHAR Separator,
		TArray<FString>& OutLines)
	{
		FScenoFixtureRepo Fixtures(Database);
		TArray<FScenoFixture> Rows;
		Fixtures.ListByProject(ProjectId, Rows);

		TArray<FScenoFixtureTypeRow> Types;
		Fixtures.ListTypes(Types);
		TMap<FString, FScenoFixtureTypeRow> TypeById;
		for (const FScenoFixtureTypeRow& Type : Types)
		{
			TypeById.Add(Type.Id, Type);
		}

		TMap<FString, int32> CountByType;
		for (const FScenoFixture& Fixture : Rows)
		{
			CountByType.FindOrAdd(Fixture.TypeId)++;
		}

		FScenoInventoryRepo Inventory(Database);
		TArray<FScenoInventoryItem> Items;
		Inventory.ListByProject(ProjectId, Items);
		TMap<FString, FScenoInventoryItem> InventoryByType;
		for (const FScenoInventoryItem& Item : Items)
		{
			InventoryByType.Add(Item.TypeId, Item);
		}

		TArray<FString> TypeIds;
		CountByType.GetKeys(TypeIds);
		TypeIds.Sort();

		OutLines.Add(FString::Printf(
			TEXT("Type%cFabricant%cCategorie%cQuantite%cPuissanceUnitaireW%cPuissanceTotaleW%cPoidsKg%cLargeurCm%cHauteurCm%cProfondeurCm%cPrestataire%cTauxJournalier"),
			Separator, Separator, Separator, Separator, Separator, Separator, Separator, Separator,
			Separator, Separator, Separator));

		for (const FString& TypeId : TypeIds)
		{
			const FScenoFixtureTypeRow* Type = TypeById.Find(TypeId);
			const FScenoInventoryItem* Item = InventoryByType.Find(TypeId);
			const int32 Quantity = CountByType[TypeId];
			const double UnitPower = Type != nullptr ? Type->PowerWatts : 0.0;

			FString Line;
			Line += CsvEscape(Type != nullptr ? Type->Name : TypeId, Separator) + Separator;
			Line += CsvEscape(Type != nullptr ? Type->Manufacturer : FString(), Separator) + Separator;
			Line += CsvEscape(Type != nullptr ? Type->Category : FString(), Separator) + Separator;
			Line += FString::Printf(TEXT("%d"), Quantity) + Separator;
			Line += FString::Printf(TEXT("%.1f"), UnitPower) + Separator;
			Line += FString::Printf(TEXT("%.1f"), UnitPower * Quantity) + Separator;
			Line += FString::Printf(TEXT("%.2f"), Type != nullptr ? Type->WeightKg : 0.0) + Separator;
			Line += FString::Printf(TEXT("%.1f"), Type != nullptr ? Type->WidthCm : 0.0) + Separator;
			Line += FString::Printf(TEXT("%.1f"), Type != nullptr ? Type->HeightCm : 0.0) + Separator;
			Line += FString::Printf(TEXT("%.1f"), Type != nullptr ? Type->DepthCm : 0.0) + Separator;
			Line += CsvEscape(Item != nullptr ? Item->Owner : FString(), Separator) + Separator;
			Line += FString::Printf(TEXT("%.2f"), Item != nullptr ? Item->DailyRate : 0.0);
			OutLines.Add(Line);
		}
	}

	FString JoinLines(const TArray<FString>& Lines)
	{
		FString Content;
		for (const FString& Line : Lines)
		{
			Content += Line + TEXT("\r\n");
		}
		return Content;
	}
}

void ScenoLayoutExport::BuildListingLines(FScenoDatabase& Database, const FString& ProjectId,
	TCHAR Separator, TArray<FString>& OutLines)
{
	OutLines.Reset();

	TArray<FString> Patch;
	BuildPatchLines(Database, ProjectId, Separator, Patch);
	for (const FString& Line : Patch)
	{
		OutLines.Add(TEXT("patch | ") + Line);
	}

	TArray<FString> Inventory;
	BuildInventoryLines(Database, ProjectId, Separator, Inventory);
	for (const FString& Line : Inventory)
	{
		OutLines.Add(TEXT("inventaire | ") + Line);
	}

	TArray<FString> Cabling;
	BuildCablingLines(Database, ProjectId, Separator, Cabling);
	for (const FString& Line : Cabling)
	{
		OutLines.Add(TEXT("cablage | ") + Line);
	}
}

bool ScenoLayoutExport::WriteCsvPatch(FScenoDatabase& Database, const FString& ProjectId,
	const FString& Path, TCHAR Separator, FString& OutError)
{
	TArray<FString> Lines;
	BuildPatchLines(Database, ProjectId, Separator, Lines);
	return SaveUtf8Bom(JoinLines(Lines), Path, OutError);
}

bool ScenoLayoutExport::WriteCsvInventory(FScenoDatabase& Database, const FString& ProjectId,
	const FString& Path, TCHAR Separator, FString& OutError)
{
	TArray<FString> Lines;
	BuildInventoryLines(Database, ProjectId, Separator, Lines);
	return SaveUtf8Bom(JoinLines(Lines), Path, OutError);
}

bool ScenoLayoutExport::WriteCsvEquipment(FScenoDatabase& Database, const FString& ProjectId,
	const FString& Path, TCHAR Separator, FString& OutError)
{
	TArray<FString> Lines;
	BuildEquipmentLines(Database, ProjectId, Separator, Lines);
	return SaveUtf8Bom(JoinLines(Lines), Path, OutError);
}

bool ScenoLayoutExport::WriteCsvCabling(FScenoDatabase& Database, const FString& ProjectId,
	const FString& Path, TCHAR Separator, FString& OutError)
{
	TArray<FString> Lines;
	BuildCablingLines(Database, ProjectId, Separator, Lines);
	return SaveUtf8Bom(JoinLines(Lines), Path, OutError);
}

bool ScenoLayoutExport::WriteDossierPdf(const FScenoSheetDocument& Document,
	TFunctionRef<const FScenoDrawingView*(const FGuid&)> ResolveView,
	const FString& Path, FString& OutError)
{
	const int32 PageCount = Document.NumSheets();
	if (PageCount == 0)
	{
		OutError = TEXT("document sans feuille");
		return false;
	}

	TArray<FString> PageContents;
	for (const FScenoSheet& Sheet : Document.Sheets())
	{
		FString Content;
		DrawSheetPdf(Content, Sheet, ResolveView);
		PageContents.Add(MoveTemp(Content));
	}

	// Construction du PDF multi-pages.
	TArray<FString> Objects;
	// 0 : Catalog (placeholder, rempli apres)
	Objects.Add(TEXT("")); // catalog
	// 1 : Pages
	Objects.Add(TEXT("")); // pages
	// Page objects + content streams.
	const int32 FirstPageObject = 2;
	const int32 ObjectsPerPage = 2; // page + content
	const int32 TotalObjects = 2 + PageCount * ObjectsPerPage + 1; // + font

	// Font object index.
	const int32 FontObjectIndex = TotalObjects - 1;

	// Build page object strings.
	TArray<int32> PageObjectIndices;
	TArray<int32> ContentObjectIndices;
	for (int32 PageIndex = 0; PageIndex < PageCount; ++PageIndex)
	{
		const int32 PageObj = FirstPageObject + PageIndex * ObjectsPerPage;
		const int32 ContentObj = PageObj + 1;
		PageObjectIndices.Add(PageObj);
		ContentObjectIndices.Add(ContentObj);
	}

	// Resize objects array.
	Objects.SetNum(TotalObjects);

	// Fill page objects.
	for (int32 PageIndex = 0; PageIndex < PageCount; ++PageIndex)
	{
		const FScenoSheet& Sheet = Document.Sheets()[PageIndex];
		const FScenoVec2 Paper = Sheet.PaperSizeMm();
		const int32 PageObj = PageObjectIndices[PageIndex];
		const int32 ContentObj = ContentObjectIndices[PageIndex];

		Objects[PageObj] = FString::Printf(
			TEXT("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %.3f %.3f] ")
			TEXT("/Resources << /Font << /F1 %d 0 R >> >> /Contents %d 0 R >>"),
			MmToPoints(Paper.X), MmToPoints(Paper.Y), FontObjectIndex + 1, ContentObj + 1);

		const FTCHARToUTF8 Utf8(*PageContents[PageIndex]);
		Objects[ContentObj] = FString::Printf(TEXT("<< /Length %d >>\nstream\n%s\nendstream"),
			Utf8.Length(), *PageContents[PageIndex]);
	}

	// Pages object.
	FString Kids;
	for (int32 Index : PageObjectIndices)
	{
		Kids += FString::Printf(TEXT("%d 0 R "), Index + 1);
	}
	Objects[1] = FString::Printf(TEXT("<< /Type /Pages /Kids [%s] /Count %d >>"), *Kids, PageCount);

	// Catalog.
	Objects[0] = TEXT("<< /Type /Catalog /Pages 2 0 R >>");

	// Font.
	Objects[FontObjectIndex] = TEXT("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>");

	// Write PDF.
	TArray<uint8> Bytes;
	AppendUtf8(Bytes, TEXT("%PDF-1.4\n"));

	TArray<int32> Offsets;
	for (int32 Index = 0; Index < Objects.Num(); ++Index)
	{
		Offsets.Add(Bytes.Num());
		AppendUtf8(Bytes, FString::Printf(TEXT("%d 0 obj\n%s\nendobj\n"), Index + 1, *Objects[Index]));
	}

	// Info dictionary (metadata).
	const int32 InfoObjectNumber = Objects.Num() + 1;
	const int32 InfoOffset = Bytes.Num();
	Offsets.Add(InfoOffset);
	AppendUtf8(Bytes, FString::Printf(TEXT("%d 0 obj\n<< /Title (%s) /Author (%s) /Subject (Dossier technique) >>\nendobj\n"),
		InfoObjectNumber, *EscapePdf(TEXT("ScenoSuite - Dossier technique")), *EscapePdf(TEXT("ScenoSuite"))));

	const int32 XrefOffset = Bytes.Num();
	AppendUtf8(Bytes, FString::Printf(TEXT("xref\n0 %d\n"), Objects.Num() + 2));
	AppendUtf8(Bytes, TEXT("0000000000 65535 f \n"));
	for (const int32 Offset : Offsets)
	{
		AppendUtf8(Bytes, FString::Printf(TEXT("%010d 00000 n \n"), Offset));
	}
	AppendUtf8(Bytes, FString::Printf(TEXT("trailer\n<< /Size %d /Root 1 0 R /Info %d 0 R >>\nstartxref\n%d\n%%%%EOF\n"),
		Objects.Num() + 2, InfoObjectNumber, XrefOffset));

	if (!FFileHelper::SaveArrayToFile(Bytes, *Path))
	{
		OutError = FString::Printf(TEXT("ecriture PDF impossible : %s"), *Path);
		return false;
	}
	return true;
}
