#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

/** Reading the game's own data files. A named namespace, so unity builds never see two helpers of one name. */
namespace LyudJson
{
	/** Content/<Relative> parsed as a JSON object; invalid if the file can't be read or isn't JSON. */
	inline TSharedPtr<FJsonObject> ReadContent(const FString& Relative)
	{
		FString Text;
		TSharedPtr<FJsonObject> Root;
		if (FFileHelper::LoadFileToString(Text, *(FPaths::ProjectContentDir() / Relative)))
		{
			FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Root);
		}
		return Root;
	}

	/** An [x, y] or [x, y, z] number array field as an FVector (z 0 if missing or not a number); zero without the field. */
	inline FVector Vec(const TSharedPtr<FJsonObject>& O, const TCHAR* Field)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (!O.IsValid() || !O->TryGetArrayField(Field, A) || A->Num() < 2)
		{
			return FVector::ZeroVector;
		}
		return FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), A->Num() > 2 && (*A)[2]->Type == EJson::Number ? (*A)[2]->AsNumber() : 0.0);
	}

	/** An [x, y, z, ...] number array field as an FVector (its first three); Default without the field or with fewer than three. */
	inline FVector Vec3Or(const TSharedPtr<FJsonObject>& O, const FString& Field, const FVector& Default)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (O && O->TryGetArrayField(Field, A) && A->Num() >= 3)
		{
			return FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
		}
		return Default;
	}

	/** An [x, y, z] number array field as an FVector; zero without the field or with any other length. */
	inline FVector Vec3Exact(const TSharedPtr<FJsonObject>& O, const TCHAR* Field)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (O.IsValid() && O->TryGetArrayField(Field, A) && A->Num() == 3)
		{
			return FVector((*A)[0]->AsNumber(), (*A)[1]->AsNumber(), (*A)[2]->AsNumber());
		}
		return FVector::ZeroVector;
	}

	/** A number array field's first (up to) three numbers as an FVector, the missing ones zero; zero without the field. */
	inline FVector Vec3Upto(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		FVector V = FVector::ZeroVector;
		if (O.IsValid() && O->TryGetArrayField(Key, A))
		{
			for (int32 I = 0; I < A->Num() && I < 3; I++)
			{
				V[I] = (*A)[I]->AsNumber();
			}
		}
		return V;
	}

	/** A hex colour string ("RRGGBB", FColor::FromHex) as a linear colour; transparent if empty. */
	inline FLinearColor Hex(const FString& H)
	{
		return H.IsEmpty() ? FLinearColor::Transparent : FLinearColor(FColor::FromHex(H));
	}
}
