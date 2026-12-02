// Copyright Epic Games, Inc. All Rights Reserved.

#include "Laser/IldaParser.h"

#include "Misc/FileHelper.h"

namespace
{
	static uint16 ReadU16BE(const uint8* P)
	{
		return (uint16)((P[0] << 8) | P[1]);
	}

	static int16 ReadI16BE(const uint8* P)
	{
		return (int16)ReadU16BE(P);
	}

	// Palette par defaut (256 entrees) : degrade HSV.
	static void BuildDefaultPalette(TArray<FLinearColor>& OutPalette)
	{
		OutPalette.SetNum(256);
		for (int32 Index = 0; Index < 256; ++Index)
		{
			const float Hue = (float)Index / 256.f;
			FLinearColor C = FLinearColor::MakeFromHSV8((uint8)(Hue * 255.f), 255, 255);
			C.A = 1.f;
			OutPalette[Index] = C;
		}
	}

	static FLinearColor IndexedColor(const TArray<FLinearColor>& Palette, uint8 Index)
	{
		if (Palette.Num() == 0)
		{
			return FLinearColor::White;
		}
		return Palette[FMath::Clamp((int32)Index, 0, Palette.Num() - 1)];
	}
}

bool FScenoIldaParser::Parse(const TArray<uint8>& Data, FScenoLaserShow& OutShow, FString* OutError)
{
	OutShow = FScenoLaserShow();
	OutShow.SourceFormat = TEXT("ILDA");

	if (Data.Num() < 32)
	{
		if (OutError) *OutError = TEXT("Fichier ILDA trop court.");
		return false;
	}

	TArray<FLinearColor> Palette;
	BuildDefaultPalette(Palette);

	int32 Offset = 0;
	const int32 TotalBytes = Data.Num();
	bool AnyFrame = false;

	while (Offset + 32 <= TotalBytes)
	{
		// Verifie l'en-tete "ILDA".
		if (Data[Offset] != 'I' || Data[Offset + 1] != 'L' || Data[Offset + 2] != 'D' || Data[Offset + 3] != 'A')
		{
			// Fin de fichier ou donnees inattendues.
			break;
		}

		const char FormatChar = (char)Data[Offset + 7];
		const int32 NumPoints = ReadU16BE(&Data[Offset + 24]);
		const uint16 FrameNumber = ReadU16BE(&Data[Offset + 26]);
		const uint16 TotalFrames = ReadU16BE(&Data[Offset + 28]);

		Offset += 32;

		if (FormatChar == '2')
		{
			// Palette : jusqu'a 256 entrees, 4 octets chacune (r,g,b, reserved) ou 3.
			const int32 Count = FMath::Min(NumPoints, 256);
			for (int32 Index = 0; Index < Count; ++Index)
			{
				if (Offset + 4 > TotalBytes) break;
				Palette[Index] = FLinearColor(Data[Offset] / 255.f, Data[Offset + 1] / 255.f, Data[Offset + 2] / 255.f, 1.f);
				Offset += 4;
			}
			(void)FrameNumber; (void)TotalFrames;
			continue;
		}

		FScenoLaserFrame Frame;
		Frame.DurationMs = 1000.f / FMath::Max(1.f, OutShow.Fps > 0 ? OutShow.Fps : 60.f);

		if (FormatChar == '0' || FormatChar == '1')
		{
			// Indexe : 8 octets (format 0: x,y,z + status/color) ou 6 (format 1: x,y + status/color).
			const bool b3D = (FormatChar == '0');
			const int32 PointSize = b3D ? 8 : 6;
			for (int32 Index = 0; Index < NumPoints; ++Index)
			{
				if (Offset + PointSize > TotalBytes) break;
				const int16 X = ReadI16BE(&Data[Offset]);
				const int16 Y = ReadI16BE(&Data[Offset + 2]);
				int32 Cursor = Offset + 4;
				if (b3D)
				{
					// saute Z
					Cursor += 2;
				}
				const uint16 StatusColor = ReadU16BE(&Data[Cursor]);
				Cursor += 2;

				FScenoLaserPoint Point;
				Point.Galvo = FVector2D(X / 32767.f, Y / 32767.f);
				const bool bBlanked = (StatusColor & 0x8000) != 0;
				Point.Intensity = bBlanked ? 0.f : 1.f;
				Point.Color = IndexedColor(Palette, (uint8)(StatusColor & 0x00FF));
				Frame.Points.Add(Point);

				Offset += PointSize;
			}
		}
		else if (FormatChar == '4' || FormatChar == '5')
		{
			// Vrai couleur : x,y(,z) int16 + r,g,b uint8 + status uint8.
			const bool b3D = (FormatChar == '4');
			const int32 PointSize = b3D ? 10 : 8;
			for (int32 Index = 0; Index < NumPoints; ++Index)
			{
				if (Offset + PointSize > TotalBytes) break;
				const int16 X = ReadI16BE(&Data[Offset]);
				const int16 Y = ReadI16BE(&Data[Offset + 2]);
				int32 Cursor = Offset + 4;
				if (b3D) Cursor += 2; // saute Z
				const uint8 R = Data[Cursor];
				const uint8 G = Data[Cursor + 1];
				const uint8 B = Data[Cursor + 2];
				const uint8 Status = Data[Cursor + 3];

				FScenoLaserPoint Point;
				Point.Galvo = FVector2D(X / 32767.f, Y / 32767.f);
				Point.Color = FLinearColor(R / 255.f, G / 255.f, B / 255.f, 1.f);
				Point.Intensity = (Status & 0x80) ? 0.f : 1.f;
				Frame.Points.Add(Point);

				Offset += PointSize;
			}
		}
		else
		{
			// Format inconnu : on avance d'un header pour eviter la boucle infinie.
			Offset += NumPoints * 8;
		}

		if (Frame.Points.Num() > 0)
		{
			OutShow.Frames.Add(Frame);
			AnyFrame = true;
		}
	}

	if (!AnyFrame)
	{
		if (OutError) *OutError = TEXT("Aucune frame ILDA lue.");
		return false;
	}
	return true;
}

bool FScenoIldaParser::ParseFile(const FString& FilePath, FScenoLaserShow& OutShow, FString* OutError)
{
	TArray<uint8> Data;
	if (!FFileHelper::LoadFileToArray(Data, *FilePath))
	{
		if (OutError) *OutError = FString::Printf(TEXT("Impossible de lire le fichier : %s"), *FilePath);
		return false;
	}
	return Parse(Data, OutShow, OutError);
}

bool FScenoIldaParser::ParseCsv(const FString& CsvText, FScenoLaserShow& OutShow, FString* OutError)
{
	OutShow = FScenoLaserShow();
	OutShow.SourceFormat = TEXT("CSV");

	FScenoLaserFrame Frame;
	Frame.DurationMs = 1000.f / 60.f;

	TArray<FString> Lines;
	CsvText.ParseIntoArrayLines(Lines);
	for (const FString& Line : Lines)
	{
		FString Trimmed = Line.TrimStartAndEnd();
		if (Trimmed.IsEmpty() || Trimmed.StartsWith(TEXT("#"))) continue;

		TArray<FString> Cells;
		Trimmed.ParseIntoArray(Cells, TEXT(","));
		if (Cells.Num() < 2) continue;

		FScenoLaserPoint Point;
		Point.Galvo.X = FCString::Atof(*Cells[0].TrimStartAndEnd());
		Point.Galvo.Y = FCString::Atof(*Cells[1].TrimStartAndEnd());
		if (Cells.Num() >= 5)
		{
			Point.Color = FLinearColor(
				FCString::Atof(*Cells[2].TrimStartAndEnd()),
				FCString::Atof(*Cells[3].TrimStartAndEnd()),
				FCString::Atof(*Cells[4].TrimStartAndEnd()), 1.f);
		}
		if (Cells.Num() >= 6)
		{
			Point.Intensity = FCString::Atof(*Cells[5].TrimStartAndEnd());
		}
		Frame.Points.Add(Point);
	}

	if (Frame.Points.Num() == 0)
	{
		if (OutError) *OutError = TEXT("Aucun point CSV lu.");
		return false;
	}
	OutShow.Frames.Add(Frame);
	return true;
}