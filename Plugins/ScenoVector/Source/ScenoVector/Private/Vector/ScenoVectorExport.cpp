// Copyright Epic Games, Inc. All Rights Reserved.

#include "Vector/ScenoVectorExport.h"

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Vector/ScenoVectorLog.h"

namespace
{
	constexpr double PointsPerMm = 72.0 / 25.4;

	FString ColorToHex(const FLinearColor& Color)
	{
		const FColor Rgb = Color.ToFColor(true);
		return FString::Printf(TEXT("#%02x%02x%02x"), Rgb.R, Rgb.G, Rgb.B);
	}

	FString FormatPoints(const TArray<FScenoVec2>& Points, double HeightMm)
	{
		FString Result;
		for (const FScenoVec2& Point : Points)
		{
			Result += FString::Printf(TEXT("%.3f,%.3f "), Point.X, HeightMm - Point.Y);
		}
		Result.TrimEndInline();
		return Result;
	}

	FString EscapeSvg(const FString& Text)
	{
		FString Escaped = Text;
		Escaped.ReplaceInline(TEXT("&"), TEXT("&amp;"));
		Escaped.ReplaceInline(TEXT("<"), TEXT("&lt;"));
		Escaped.ReplaceInline(TEXT(">"), TEXT("&gt;"));
		return Escaped;
	}

	FString EscapePdf(const FString& Text)
	{
		FString Escaped;
		for (TCHAR Character : Text)
		{
			// PDF base-14 Helvetica en WinAnsi : on reste sur l'ASCII imprimable, sans surprises.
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

	void AppendPrimitiveSvg(const FScenoDrawPrimitive& Primitive, double HeightMm, FString& Out)
	{
		const FString Color = ColorToHex(Primitive.Color);
		switch (Primitive.Type)
		{
		case EScenoPrimitiveType::Line:
		{
			if (Primitive.Points.Num() < 2)
			{
				return;
			}
			Out += FString::Printf(
				TEXT("<line x1=\"%.3f\" y1=\"%.3f\" x2=\"%.3f\" y2=\"%.3f\" stroke=\"%s\" stroke-width=\"%.2f\"/>\n"),
				Primitive.Points[0].X, HeightMm - Primitive.Points[0].Y,
				Primitive.Points[1].X, HeightMm - Primitive.Points[1].Y,
				*Color, Primitive.LineWeightMm);
			return;
		}
		case EScenoPrimitiveType::Polyline:
		{
			if (Primitive.Points.Num() < 2)
			{
				return;
			}
			Out += FString::Printf(TEXT("<polyline points=\"%s\" fill=\"none\" stroke=\"%s\" stroke-width=\"%.2f\"/>\n"),
				*FormatPoints(Primitive.Points, HeightMm), *Color, Primitive.LineWeightMm);
			return;
		}
		case EScenoPrimitiveType::Text:
		{
			if (Primitive.Points.Num() == 0)
			{
				return;
			}
			Out += FString::Printf(
				TEXT("<text x=\"%.3f\" y=\"%.3f\" font-family=\"Helvetica\" font-size=\"%.2f\" fill=\"%s\">%s</text>\n"),
				Primitive.Points[0].X, HeightMm - Primitive.Points[0].Y,
				Primitive.TextHeightMm, *Color, *EscapeSvg(Primitive.Text));
			return;
		}
		default:
			return;
		}
	}

	void AppendPrimitivePdf(const FScenoDrawPrimitive& Primitive, FString& Out)
	{
		if (Primitive.Type == EScenoPrimitiveType::Text)
		{
			if (Primitive.Points.Num() == 0 || Primitive.Text.IsEmpty())
			{
				return;
			}
			Out += FString::Printf(TEXT("BT /F1 %.2f Tf %.3f %.3f Td (%s) Tj ET\n"),
				Primitive.TextHeightMm * PointsPerMm,
				Primitive.Points[0].X * PointsPerMm,
				Primitive.Points[0].Y * PointsPerMm,
				*EscapePdf(Primitive.Text));
			return;
		}

		if (Primitive.Points.Num() < 2)
		{
			return;
		}

		Out += FString::Printf(TEXT("%.3f w\n"), Primitive.LineWeightMm * PointsPerMm);
		Out += FString::Printf(TEXT("%.3f %.3f %.3f RG\n"),
			Primitive.Color.R, Primitive.Color.G, Primitive.Color.B);

		const FScenoVec2& First = Primitive.Points[0];
		Out += FString::Printf(TEXT("%.3f %.3f m\n"), First.X * PointsPerMm, First.Y * PointsPerMm);
		for (int32 Index = 1; Index < Primitive.Points.Num(); ++Index)
		{
			Out += FString::Printf(TEXT("%.3f %.3f l\n"),
				Primitive.Points[Index].X * PointsPerMm, Primitive.Points[Index].Y * PointsPerMm);
		}
		Out += TEXT("S\n");
	}

	void AppendUtf8(TArray<uint8>& Bytes, const FString& Text)
	{
		const FTCHARToUTF8 Converted(*Text);
		Bytes.Append(reinterpret_cast<const uint8*>(Converted.Get()), Converted.Length());
	}
}

double ScenoVectorExport::MmToPoints(double Mm)
{
	return Mm * PointsPerMm;
}

bool ScenoVectorExport::WriteSvg(const FScenoDrawingView& View, const FString& Path, FString& OutError)
{
	FString Svg;
	Svg += TEXT("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n");
	Svg += FString::Printf(
		TEXT("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%.3fmm\" height=\"%.3fmm\" viewBox=\"0 0 %.3f %.3f\">\n"),
		View.PaperWidthMm, View.PaperHeightMm, View.PaperWidthMm, View.PaperHeightMm);
	Svg += TEXT("<rect x=\"0\" y=\"0\" width=\"100%\" height=\"100%\" fill=\"#ffffff\"/>\n");
	Svg += FString::Printf(TEXT("<text x=\"6\" y=\"%.3f\" font-family=\"Helvetica\" font-size=\"4\" fill=\"#222222\">%s</text>\n"),
		View.PaperHeightMm - 6.0, *EscapeSvg(View.Title));

	for (const FScenoDrawPrimitive& Primitive : View.Primitives)
	{
		AppendPrimitiveSvg(Primitive, View.PaperHeightMm, Svg);
	}
	Svg += TEXT("</svg>\n");

	if (!FFileHelper::SaveStringToFile(Svg, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		OutError = FString::Printf(TEXT("ecriture SVG impossible : %s"), *Path);
		return false;
	}
	return true;
}

bool ScenoVectorExport::WritePdf(const FScenoDrawingView& View, const FString& Path, FString& OutError)
{
	FString Content;
	Content += FString::Printf(TEXT("%.3f %.3f %.3f RG 2 w\n"), 0.0, 0.0, 0.0);
	Content += FString::Printf(TEXT("BT /F1 %.2f Tf %.3f %.3f Td (%s) Tj ET\n"),
		4.0 * PointsPerMm, 6.0 * PointsPerMm, (View.PaperHeightMm - 10.0) * PointsPerMm,
		*EscapePdf(View.Title));

	for (const FScenoDrawPrimitive& Primitive : View.Primitives)
	{
		AppendPrimitivePdf(Primitive, Content);
	}

	const FTCHARToUTF8 ContentUtf8(*Content);
	const int32 ContentLength = ContentUtf8.Length();

	TArray<FString> Objects;
	Objects.Add(TEXT("<< /Type /Catalog /Pages 2 0 R >>"));
	Objects.Add(TEXT("<< /Type /Pages /Kids [3 0 R] /Count 1 >>"));
	Objects.Add(FString::Printf(
		TEXT("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %.3f %.3f] ")
		TEXT("/Resources << /Font << /F1 5 0 R >> >> /Contents 4 0 R >>"),
		MmToPoints(View.PaperWidthMm), MmToPoints(View.PaperHeightMm)));
	Objects.Add(FString::Printf(TEXT("<< /Length %d >>\nstream\n%s\nendstream"), ContentLength, *Content));
	Objects.Add(TEXT("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>"));

	TArray<uint8> Bytes;
	AppendUtf8(Bytes, TEXT("%PDF-1.4\n"));

	TArray<int32> Offsets;
	for (int32 Index = 0; Index < Objects.Num(); ++Index)
	{
		Offsets.Add(Bytes.Num());
		AppendUtf8(Bytes, FString::Printf(TEXT("%d 0 obj\n%s\nendobj\n"), Index + 1, *Objects[Index]));
	}

	const int32 XrefOffset = Bytes.Num();
	AppendUtf8(Bytes, FString::Printf(TEXT("xref\n0 %d\n"), Objects.Num() + 1));
	AppendUtf8(Bytes, TEXT("0000000000 65535 f \n"));
	for (const int32 Offset : Offsets)
	{
		AppendUtf8(Bytes, FString::Printf(TEXT("%010d 00000 n \n"), Offset));
	}
	AppendUtf8(Bytes, FString::Printf(TEXT("trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n"),
		Objects.Num() + 1, XrefOffset));

	if (!FFileHelper::SaveArrayToFile(Bytes, *Path))
	{
		OutError = FString::Printf(TEXT("ecriture PDF impossible : %s"), *Path);
		return false;
	}
	return true;
}
