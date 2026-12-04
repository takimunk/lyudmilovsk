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
}
