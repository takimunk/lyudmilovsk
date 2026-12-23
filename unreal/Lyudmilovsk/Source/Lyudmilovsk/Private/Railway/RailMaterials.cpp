#include "RailMaterials.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/Texture2D.h"
#include "LyudText.h"

#include "Engine/StaticMesh.h"
#include "Engine/Texture.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"

namespace LyudRailMat
{
namespace
{
const TCHAR* PaintPath = TEXT("/Game/Transport/Materials/M_TR_Paint.M_TR_Paint");
const TCHAR* GlassPath = TEXT("/Game/Transport/Materials/M_TR_Glass.M_TR_Glass");
const TCHAR* GlowPath = TEXT("/Game/Transport/Materials/M_TR_Glow.M_TR_Glow");
const TCHAR* SurfacePath = TEXT("/Game/Transport/Materials/M_TR_Surface.M_TR_Surface");
// the halts' weathered masters (unreal/scripts/make_railway_materials.py): "wx_<paint>" and "wxt_<surface>"
const TCHAR* WeatherPath = TEXT("/Game/Railway/Materials/M_RL_Weather.M_RL_Weather");
const TCHAR* WeatherTexPath = TEXT("/Game/Railway/Materials/M_RL_WeatherTex.M_RL_WeatherTex");

struct FPaint { FLinearColor Color; float Rough; float Metal; };

const TMap<FName, FPaint>& Palette()
{
	static const TMap<FName, FPaint> P = {
		{ TEXT("ballast"), { FLinearColor(0.19f, 0.18f, 0.165f), 0.95f, 0.f } },
		{ TEXT("stone"), { FLinearColor(0.16f, 0.15f, 0.14f), 0.9f, 0.f } },
		{ TEXT("weed"), { FLinearColor(0.07f, 0.09f, 0.04f), 0.7f, 0.f } },
		{ TEXT("rail"), { FLinearColor(0.32f, 0.30f, 0.29f), 0.35f, 0.9f } },
		{ TEXT("rust"), { FLinearColor(0.20f, 0.09f, 0.05f), 0.8f, 0.2f } },
		{ TEXT("wire"), { FLinearColor(0.12f, 0.10f, 0.08f), 0.5f, 0.7f } },
		{ TEXT("wood"), { FLinearColor(0.28f, 0.17f, 0.09f), 0.85f, 0.f } },
		{ TEXT("wood_grey"), { FLinearColor(0.30f, 0.28f, 0.25f), 0.9f, 0.f } },
		{ TEXT("pile"), { FLinearColor(0.12f, 0.10f, 0.08f), 0.8f, 0.f } },
		{ TEXT("white"), { FLinearColor(0.85f, 0.85f, 0.82f), 0.6f, 0.f } },
		{ TEXT("yellow"), { FLinearColor(0.85f, 0.62f, 0.02f), 0.6f, 0.f } },
		{ TEXT("black"), { FLinearColor(0.015f, 0.015f, 0.015f), 0.7f, 0.f } },
		{ TEXT("rubber"), { FLinearColor(0.03f, 0.03f, 0.03f), 0.9f, 0.f } },
		{ TEXT("dark"), { FLinearColor(0.006f, 0.006f, 0.006f), 1.f, 0.f } },
		{ TEXT("cream"), { FLinearColor(0.80f, 0.72f, 0.52f), 0.5f, 0.f } },
		{ TEXT("green"), { FLinearColor(0.02f, 0.08f, 0.04f), 0.5f, 0.f } },
		{ TEXT("concrete_old"), { FLinearColor(0.36f, 0.35f, 0.32f), 0.95f, 0.f } },
		// the Yellow Arrow «Жёлтая стрела» (docs/railway.md): fresh glossy signal yellow all over, a deep blue band
		{ TEXT("arrow_yellow"), { FLinearColor(0.96f, 0.62f, 0.0f), 0.32f, 0.f } },
		{ TEXT("arrow_band"), { FLinearColor(0.004f, 0.016f, 0.07f), 0.35f, 0.f } },
		// the kit's (rail_kit.py PALETTE, sRGB there) paints of the shelter and the nameboard, for their weathered slots
		{ TEXT("RL_wood"), { FLinearColor(0.1706f, 0.0732f, 0.0272f), 0.8f, 0.f } },
		{ TEXT("RL_wood_dark"), { FLinearColor(0.0397f, 0.0174f, 0.0085f), 0.85f, 0.f } },
		{ TEXT("RL_tin"), { FLinearColor(0.2633f, 0.0331f, 0.0153f), 0.6f, 0.2f } },
		{ TEXT("RL_white"), { FLinearColor(0.8689f, 0.8689f, 0.8276f), 0.5f, 0.f } },
		{ TEXT("RL_black"), { FLinearColor(0.0023f, 0.0023f, 0.0023f), 0.6f, 0.f } },
	};
	return P;
}

/** What weathers on each paint (M_RL_Weather's Rust and Bare, Opt: x the tide's marks, y the deck's lanes, z the chips' cm). */
struct FHaltWeather { FLinearColor Rust; FLinearColor Bare; FLinearColor Opt; };

FHaltWeather HaltWeatherOf(const FString& Key)
{
	const FLinearColor Rust(0.20f, 0.085f, 0.04f);
	if (Key == TEXT("pile"))
	{
		// iron in salt timber stains it dark, not orange
		return { FLinearColor(0.05f, 0.03f, 0.02f), FLinearColor(0.20f, 0.18f, 0.15f), FLinearColor(1.f, 0.f, 3.f, 0.f) };
	}
	if (Key == TEXT("planks"))
	{
		return { FLinearColor(0.16f, 0.08f, 0.045f), FLinearColor(0.30f, 0.28f, 0.25f), FLinearColor(0.f, 1.f, 3.f, 0.f) };
	}
	if (Key == TEXT("wood") || Key == TEXT("RL_wood"))
	{
		// silvered bare timber where the stain is worn off
		return { FLinearColor(0.06f, 0.035f, 0.02f), FLinearColor(0.30f, 0.28f, 0.25f), FLinearColor(0.f, 0.f, 3.f, 0.f) };
	}
	if (Key == TEXT("RL_wood_dark"))
	{
		return { FLinearColor(0.04f, 0.03f, 0.02f), FLinearColor(0.14f, 0.12f, 0.10f), FLinearColor(0.f, 0.f, 3.f, 0.f) };
	}
	if (Key == TEXT("white"))
	{
		// the edge line scuffed to the dark boards, the shades' enamel chipped to iron
		return { FLinearColor(0.30f, 0.15f, 0.06f), FLinearColor(0.06f, 0.045f, 0.035f), FLinearColor(0.f, 0.f, 3.5f, 0.f) };
	}
	if (Key == TEXT("RL_white"))
	{
		return { FLinearColor(0.32f, 0.15f, 0.06f), FLinearColor(0.05f, 0.045f, 0.04f), FLinearColor(0.f, 0.f, 1.5f, 0.f) };
	}
	if (Key == TEXT("green"))
	{
		return { Rust, FLinearColor(0.02f, 0.018f, 0.016f), FLinearColor(0.f, 0.f, 1.2f, 0.f) };
	}
	if (Key == TEXT("RL_tin"))
	{
		return { FLinearColor(0.14f, 0.05f, 0.025f), FLinearColor(0.24f, 0.24f, 0.25f), FLinearColor(0.f, 0.f, 1.2f, 0.f) };
	}
	// black iron, the board's frame
	return { FLinearColor(0.24f, 0.10f, 0.04f), FLinearColor(0.20f, 0.09f, 0.04f), FLinearColor(0.f, 0.f, 0.8f, 0.f) };
}

void SetHaltWeather(UMaterialInstanceDynamic* M, const FString& Key)
{
	const FHaltWeather Wx = HaltWeatherOf(Key);
	M->SetVectorParameterValue(TEXT("Rust"), Wx.Rust);
	M->SetVectorParameterValue(TEXT("Bare"), Wx.Bare);
	M->SetVectorParameterValue(TEXT("Opt"), Wx.Opt);
}
}

UMaterialInstanceDynamic* Glow(UObject* Owner, const FLinearColor& Color, float Intensity)
{
	UMaterialInterface* G = LoadObject<UMaterialInterface>(nullptr, GlowPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	if (!G)
	{
		G = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	}
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(G, Owner);
	M->SetVectorParameterValue(TEXT("Color"), Color);
	M->SetScalarParameterValue(TEXT("Intensity"), Intensity);
	return M;
}

UMaterialInterface* Get(UObject* Owner, FName Name, TMap<FName, TObjectPtr<UMaterialInterface>>& Cache)
{
	if (TObjectPtr<UMaterialInterface>* Found = Cache.Find(Name))
	{
		return *Found;
	}
	UMaterialInterface* Basic = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	UMaterialInterface* Out = nullptr;
	const FString S = Name.ToString();
	if (S == TEXT("glass"))
	{
		UMaterialInterface* G = LoadObject<UMaterialInterface>(nullptr, GlassPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(G ? G : Basic, Owner);
		M->SetVectorParameterValue(TEXT("Color"), FLinearColor(0.5f, 0.62f, 0.66f));
		Out = M;
	}
	else if (S.StartsWith(TEXT("glow")))
	{
		const FLinearColor C = S == TEXT("glow_red") ? FLinearColor(1.f, 0.05f, 0.02f)
			: (S == TEXT("glow_white") ? FLinearColor(1.f, 0.95f, 0.85f) : FLinearColor(1.f, 0.72f, 0.38f));
		Out = Glow(Owner, C, S == TEXT("glow_red") ? 20.f : 4.f);
	}
	else if (S.StartsWith(TEXT("tx_")) || S.StartsWith(TEXT("wxt_")))
	{
		const bool bWx = S.StartsWith(TEXT("wxt_"));
		const FString Key = S.Mid(bWx ? 4 : 3);
		// weathered: its own master if the Mac has made it, else the plain textured surface (as before)
		UMaterialInterface* WxMaster = bWx ? LoadObject<UMaterialInterface>(nullptr, WeatherTexPath, nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
		if (bWx && !WxMaster)
		{
			UMaterialInterface* Plain = Get(Owner, FName(*(TEXT("tx_") + Key)), Cache);
			Cache.Add(Name, Plain);
			return Plain;
		}
		UMaterialInterface* Master = WxMaster ? WxMaster : LoadObject<UMaterialInterface>(nullptr, SurfacePath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		// the railway's own surfaces (tools/railway_textures.py -> /Game/Railway/Textures, metres per tile), else the
		// cable car's (/Game/Transport/Textures)
		static const TMap<FString, float> RailTiles = {
			{ TEXT("ballast"), 0.8f }, { TEXT("armour"), 2.4f }, { TEXT("planks"), 1.6f }, { TEXT("planks_dark"), 1.6f },
			{ TEXT("rubber"), 1.2f }, { TEXT("tunnel"), 3.f }, { TEXT("wetsand"), 1.5f }, { TEXT("turf"), 1.8f }, { TEXT("lichen"), 2.f },
			// the train's inside (grid_b; the kit's faces carry metre UVs)
			{ TEXT("moquette"), 0.35f }, { TEXT("decora"), 1.6f }, { TEXT("floorwood"), 0.6f }, { TEXT("grille"), 0.45f },
			{ TEXT("ceiling"), 1.8f }, { TEXT("blind"), 0.5f }, { TEXT("varnish"), 0.8f }, { TEXT("studs"), 0.5f }, { TEXT("greenpaint"), 0.8f },
		};
		const float* RailTile = RailTiles.Find(Key);
		const FString TexBase = Key == TEXT("tunnel") && !RailTile ? TEXT("concrete") : Key;
		auto Tex = [&](const TCHAR* Suffix) -> UTexture*
		{
			if (RailTile)
			{
				const FString N = FString::Printf(TEXT("T_RL_%s_%s"), *Key, Suffix);
				if (UTexture* T = LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("/Game/Railway/Textures/%s.%s"), *N, *N), nullptr, LOAD_NoWarn | LOAD_Quiet))
				{
					return T;
				}
			}
			const FString N = FString::Printf(TEXT("T_TR_%s_%s"), *(Key == TEXT("tunnel") ? FString(TEXT("concrete")) : TexBase), Suffix);
			return LoadObject<UTexture>(nullptr, *FString::Printf(TEXT("/Game/Transport/Textures/%s.%s"), *N, *N), nullptr, LOAD_NoWarn | LOAD_Quiet);
		};
		UTexture* C = Tex(TEXT("C"));
		if (Master && C)
		{
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Master, Owner);
			M->SetTextureParameterValue(TEXT("BaseTex"), C);
			if (UTexture* N = Tex(TEXT("N")))
			{
				M->SetTextureParameterValue(TEXT("NormalTex"), N);
			}
			if (UTexture* R = Tex(TEXT("R")))
			{
				M->SetTextureParameterValue(TEXT("RoughTex"), R);
			}
			// weathered sea-side concrete: greyer and darker than the stations', the tunnel's inside sooty
			const bool bOwn = RailTile && C->GetPathName().StartsWith(TEXT("/Game/Railway/"));
			const FLinearColor Tint = Key == TEXT("tunnel") ? (bOwn ? FLinearColor(0.55f, 0.53f, 0.5f) : FLinearColor(0.25f, 0.24f, 0.23f))
				: (Key == TEXT("concrete") ? FLinearColor(0.78f, 0.76f, 0.72f) : FLinearColor::White);
			M->SetVectorParameterValue(TEXT("Tint"), Tint);
			M->SetScalarParameterValue(TEXT("Tile"), bOwn ? *RailTile : (Key == TEXT("steel") ? 1.f : 2.4f));
			M->SetScalarParameterValue(TEXT("Metallic"), Key == TEXT("steel") ? 0.8f : 0.f);
			M->SetScalarParameterValue(TEXT("RoughMul"), 1.1f);
			if (WxMaster)
			{
				SetHaltWeather(M, Key);
			}
			Out = M;
		}
		else
		{
			return Get(Owner, TEXT("concrete_old"), Cache);
		}
	}
	else
	{
		// "wx_<paint>": the palette's paint on the weathered master (or the plain paint before the Mac has made it)
		const bool bWx = S.StartsWith(TEXT("wx_"));
		const FName PaintName = bWx ? FName(*S.Mid(3)) : Name;
		UMaterialInterface* WxMaster = bWx ? LoadObject<UMaterialInterface>(nullptr, WeatherPath, nullptr, LOAD_NoWarn | LOAD_Quiet) : nullptr;
		if (bWx && !WxMaster)
		{
			UMaterialInterface* Plain = Get(Owner, PaintName, Cache);
			Cache.Add(Name, Plain);
			return Plain;
		}
		UMaterialInterface* P = WxMaster ? WxMaster : LoadObject<UMaterialInterface>(nullptr, PaintPath, nullptr, LOAD_NoWarn | LOAD_Quiet);
		UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(P ? P : Basic, Owner);
		const FPaint* Found = Palette().Find(PaintName);
		const FPaint Pt = Found ? *Found : FPaint{ FLinearColor(0.5f, 0.5f, 0.5f), 0.6f, 0.f };
		M->SetVectorParameterValue(TEXT("Color"), Pt.Color);
		M->SetScalarParameterValue(TEXT("Roughness"), Pt.Rough);
		M->SetScalarParameterValue(TEXT("Metallic"), Pt.Metal);
		if (WxMaster)
		{
			SetHaltWeather(M, PaintName.ToString());
		}
		Out = M;
	}
	Cache.Add(Name, Out);
	return Out;
}

UMaterialInterface* Print(UObject* Owner, TMap<FName, TObjectPtr<UMaterialInterface>>& Cache)
{
	static const FName Key(TEXT("ad_atlas"));
	if (TObjectPtr<UMaterialInterface>* Found = Cache.Find(Key))
	{
		return *Found;
	}
	UMaterialInterface* Master = LoadObject<UMaterialInterface>(nullptr, SurfacePath, nullptr, LOAD_NoWarn | LOAD_Quiet);
	UTexture2D* Atlas = LyudText::LoadTexture(TEXT("Railway"), TEXT("T_RL_train_atlas"));
	if (!Master || !Atlas)
	{
		return Get(Owner, TEXT("white"), Cache);
	}
	// the kit's print faces carry the atlas rectangle in 0..1 UVs: one "metre" per atlas
	UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(Master, Owner);
	M->SetTextureParameterValue(TEXT("BaseTex"), Atlas);
	M->SetVectorParameterValue(TEXT("Tint"), FLinearColor::White);
	M->SetScalarParameterValue(TEXT("Tile"), 1.f);
	M->SetScalarParameterValue(TEXT("Metallic"), 0.f);
	M->SetScalarParameterValue(TEXT("RoughMul"), 1.f);
	Cache.Add(Key, M);
	return M;
}

void Dress(UObject* Owner, UStaticMeshComponent* Comp, TMap<FName, TObjectPtr<UMaterialInterface>>& Cache)
{
	if (!Comp)
	{
		return;
	}
	const TArray<FName> Names = Comp->GetMaterialSlotNames();
	for (int32 I = 0; I < Names.Num(); I++)
	{
		const FString N = Names[I].ToString();
		if (N.StartsWith(TEXT("tx_")))
		{
			Comp->SetMaterial(I, Get(Owner, Names[I], Cache));
		}
		else if (N.StartsWith(TEXT("ad_")))
		{
			Comp->SetMaterial(I, Print(Owner, Cache));
		}
	}
}

void Weather(UObject* Owner, UStaticMeshComponent* Comp, TMap<FName, TObjectPtr<UMaterialInterface>>& Cache)
{
	if (!Comp || !LoadObject<UMaterialInterface>(nullptr, WeatherPath, nullptr, LOAD_NoWarn | LOAD_Quiet))
	{
		return;
	}
	// the longer names first (RL_wood_dark holds RL_wood)
	static const TCHAR* const KitPaints[] = { TEXT("RL_wood_dark"), TEXT("RL_wood"), TEXT("RL_tin"), TEXT("RL_white"), TEXT("RL_black") };
	const TArray<FName> Names = Comp->GetMaterialSlotNames();
	for (int32 I = 0; I < Names.Num(); I++)
	{
		const FString N = Names[I].ToString();
		for (const TCHAR* KitPaint : KitPaints)
		{
			if (N.Contains(KitPaint))
			{
				Comp->SetMaterial(I, Get(Owner, FName(*(FString(TEXT("wx_")) + KitPaint)), Cache));
				break;
			}
		}
	}
}

UStaticMesh* KitMesh(const TCHAR* Name)
{
	// Interchange puts a glTF scene's meshes in <folder>/<file>/StaticMeshes (or straight in the folder)
	for (const TCHAR* Dir : { TEXT("/Game/Railway/Meshes/rail_kit/StaticMeshes"), TEXT("/Game/Railway/Meshes/rail_kit") })
	{
		const FString P = FString::Printf(TEXT("%s/%s.%s"), Dir, Name, Name);
		if (UStaticMesh* M = LoadObject<UStaticMesh>(nullptr, *P, nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			return M;
		}
	}
	return nullptr;
}
}
