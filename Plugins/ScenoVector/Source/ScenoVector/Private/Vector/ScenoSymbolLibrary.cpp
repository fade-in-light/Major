// Copyright Epic Games, Inc. All Rights Reserved.

#include "Vector/ScenoSymbolLibrary.h"

#include "HAL/FileManager.h"
#include "Interfaces/IPluginManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Vector/ScenoVectorLog.h"
#include "XmlFile.h"

namespace
{
	double ReadNumber(const FXmlNode* Node, const TCHAR* Attribute, double Fallback = 0.0)
	{
		const FString Value = Node->GetAttribute(Attribute);
		return Value.IsEmpty() ? Fallback : FCString::Atod(*Value);
	}

	void ParsePointList(const FString& Points, TArray<FScenoVec2>& OutPoints)
	{
		TArray<FString> Pairs;
		Points.ParseIntoArray(Pairs, TEXT(" "), true);
		for (const FString& Pair : Pairs)
		{
			TArray<FString> Values;
			Pair.ParseIntoArray(Values, TEXT(","), true);
			if (Values.Num() == 2)
			{
				OutPoints.Add(FScenoVec2(FCString::Atod(*Values[0]), FCString::Atod(*Values[1])));
			}
		}
	}

	void ParseViewBox(const FString& ViewBox, double& OutWidth, double& OutHeight)
	{
		TArray<FString> Values;
		ViewBox.ParseIntoArray(Values, TEXT(" "), true);
		if (Values.Num() == 4)
		{
			OutWidth = FCString::Atod(*Values[2]);
			OutHeight = FCString::Atod(*Values[3]);
		}
	}
}

TArray<FString> FScenoSymbolLibrary::GetIds() const
{
	TArray<FString> Ids;
	Symbols.GetKeys(Ids);
	Ids.Sort();
	return Ids;
}

FString FScenoSymbolLibrary::GetPluginSymbolsDirectory()
{
	const TSharedPtr<IPlugin> Plugin = IPluginManager::Get().FindPlugin(TEXT("ScenoVector"));
	if (!Plugin.IsValid())
	{
		return FString();
	}
	return FPaths::Combine(Plugin->GetBaseDir(), TEXT("Content/Symbols"));
}

bool FScenoSymbolLibrary::LoadFromDirectory(const FString& Directory, FString& OutError)
{
	TArray<FString> Files;
	IFileManager::Get().FindFiles(Files, *(Directory / TEXT("*.svg")), true, false);
	if (Files.Num() == 0)
	{
		OutError = FString::Printf(TEXT("aucun symbole SVG dans %s"), *Directory);
		return false;
	}

	for (const FString& File : Files)
	{
		FString Content;
		if (!FFileHelper::LoadFileToString(Content, *(Directory / File)))
		{
			OutError = FString::Printf(TEXT("lecture impossible : %s"), *File);
			return false;
		}

		const FString SymbolId = FPaths::GetBaseFilename(File);
		if (!LoadSvg(SymbolId, Content, OutError))
		{
			return false;
		}
	}
	return true;
}

bool FScenoSymbolLibrary::LoadFromPlugin(FString& OutError)
{
	const FString Directory = GetPluginSymbolsDirectory();
	if (Directory.IsEmpty())
	{
		OutError = TEXT("plugin ScenoVector introuvable");
		return false;
	}
	return LoadFromDirectory(Directory, OutError);
}

bool FScenoSymbolLibrary::LoadSvg(const FString& Id, const FString& SvgText, FString& OutError)
{
	FXmlFile File(*SvgText, EConstructMethod::ConstructFromBuffer);
	if (!File.IsValid())
	{
		OutError = FString::Printf(TEXT("SVG invalide : %s"), *Id);
		return false;
	}

	const FXmlNode* Root = File.GetRootNode();
	if (Root == nullptr)
	{
		OutError = FString::Printf(TEXT("SVG sans racine : %s"), *Id);
		return false;
	}

	double Width = 8.0;
	double Height = 8.0;
	ParseViewBox(Root->GetAttribute(TEXT("viewBox")), Width, Height);
	if (Width <= 0.0 || Height <= 0.0)
	{
		OutError = FString::Printf(TEXT("SVG sans viewBox exploitable : %s"), *Id);
		return false;
	}

	// Passage du repere SVG (Y vers le bas, origine en haut a gauche) au repere papier local
	// (Y vers le haut, insertion au centre).
	const auto ToLocal = [Width, Height](double X, double Y)
	{
		return FScenoVec2(X - Width * 0.5, Height * 0.5 - Y);
	};

	FScenoSymbol Symbol;
	Symbol.Id = Id;
	Symbol.WidthMm = Width;
	Symbol.HeightMm = Height;

	for (const FXmlNode* Node = Root->GetFirstChildNode(); Node != nullptr; Node = Node->GetNextNode())
	{
		const FString Tag = Node->GetTag();
		FScenoDrawPrimitive Primitive;
		Primitive.Layer = TEXT("symbols");
		Primitive.LineWeightMm = 0.18f;

		if (Tag == TEXT("line"))
		{
			Primitive.Type = EScenoPrimitiveType::Line;
			Primitive.Points.Add(ToLocal(ReadNumber(Node, TEXT("x1")), ReadNumber(Node, TEXT("y1"))));
			Primitive.Points.Add(ToLocal(ReadNumber(Node, TEXT("x2")), ReadNumber(Node, TEXT("y2"))));
		}
		else if (Tag == TEXT("rect"))
		{
			const double X = ReadNumber(Node, TEXT("x"));
			const double Y = ReadNumber(Node, TEXT("y"));
			const double W = ReadNumber(Node, TEXT("width"));
			const double H = ReadNumber(Node, TEXT("height"));
			Primitive.Type = EScenoPrimitiveType::Polyline;
			Primitive.Points.Add(ToLocal(X, Y));
			Primitive.Points.Add(ToLocal(X + W, Y));
			Primitive.Points.Add(ToLocal(X + W, Y + H));
			Primitive.Points.Add(ToLocal(X, Y + H));
			Primitive.Points.Add(ToLocal(X, Y));
		}
		else if (Tag == TEXT("polyline") || Tag == TEXT("polygon"))
		{
			TArray<FScenoVec2> SvgPoints;
			ParsePointList(Node->GetAttribute(TEXT("points")), SvgPoints);
			if (SvgPoints.Num() < 2)
			{
				continue;
			}
			Primitive.Type = EScenoPrimitiveType::Polyline;
			for (const FScenoVec2& Point : SvgPoints)
			{
				Primitive.Points.Add(ToLocal(Point.X, Point.Y));
			}
			if (Tag == TEXT("polygon"))
			{
				Primitive.Points.Add(ToLocal(SvgPoints[0].X, SvgPoints[0].Y));
			}
		}
		else if (Tag == TEXT("circle"))
		{
			const double Cx = ReadNumber(Node, TEXT("cx"));
			const double Cy = ReadNumber(Node, TEXT("cy"));
			const double Radius = ReadNumber(Node, TEXT("r"));
			if (Radius <= 0.0)
			{
				continue;
			}
			// Cercle approche par 16 segments : assez fin a l'echelle papier d'un symbole.
			Primitive.Type = EScenoPrimitiveType::Polyline;
			constexpr int32 Segments = 16;
			for (int32 Index = 0; Index <= Segments; ++Index)
			{
				const double Angle = 2.0 * PI * Index / Segments;
				Primitive.Points.Add(ToLocal(Cx + Radius * FMath::Cos(Angle), Cy + Radius * FMath::Sin(Angle)));
			}
		}
		else
		{
			continue;
		}

		Symbol.Primitives.Add(MoveTemp(Primitive));
	}

	if (Symbol.Primitives.Num() == 0)
	{
		OutError = FString::Printf(TEXT("symbole sans primitive exploitable : %s"), *Id);
		return false;
	}

	Symbols.Add(Id, MoveTemp(Symbol));
	return true;
}

void ScenoInsertSymbol(FScenoDrawingView& View, const FScenoSymbol& Symbol,
	const FScenoVec2& PositionMm, double RotationDeg, const FString& Label, double LabelHeightMm)
{
	const double Radians = FMath::DegreesToRadians(RotationDeg);
	const double Cos = FMath::Cos(Radians);
	const double Sin = FMath::Sin(Radians);

	const auto Transform = [&](const FScenoVec2& Local)
	{
		return FScenoVec2(
			PositionMm.X + Local.X * Cos - Local.Y * Sin,
			PositionMm.Y + Local.X * Sin + Local.Y * Cos);
	};

	for (const FScenoDrawPrimitive& Source : Symbol.Primitives)
	{
		FScenoDrawPrimitive Primitive = Source;
		Primitive.SymbolId = Symbol.Id;
		for (FScenoVec2& Point : Primitive.Points)
		{
			Point = Transform(Point);
		}
		View.Primitives.Add(MoveTemp(Primitive));
	}

	if (!Label.IsEmpty())
	{
		FScenoDrawPrimitive& Text = View.Primitives.AddDefaulted_GetRef();
		Text.Type = EScenoPrimitiveType::Text;
		Text.Layer = TEXT("symbols");
		Text.Text = Label;
		Text.TextHeightMm = static_cast<float>(LabelHeightMm);
		Text.SymbolId = Symbol.Id;
		Text.Points.Add(FScenoVec2(PositionMm.X, PositionMm.Y - Symbol.HeightMm * 0.5 - LabelHeightMm - 0.8));
	}
}
