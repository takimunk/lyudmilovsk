#pragma once

#include "CoreMinimal.h"
#include "Plants/PlantSpecies.h"

class UStaticMesh;
class UTexture2D;

/**
 * Herbs and house plants (FPlantSpecies::Herb): a rosette, a bush of stems, trailing stems or a ribbed column, with
 * their flowers, generated as one mesh of three sections (leaves, stems, flowers), and their pots. Like the trees,
 * the plant is a pure function of (species, seed, age, day): the same leaf is always the same leaf, it only grows.
 */
namespace PlantHerbs
{
	enum ESlot : int32 { Leaves = 0, Stems = 1, Flowers = 2, NumSlots = 3 };

	/** Vertices (cm) and triangles per section. */
	struct FHerbGeometry
	{
		TArray<FVector3f> Pos, Nrm, Tan;
		TArray<FVector2f> UV;
		TArray<FIntVector3> Tris[NumSlots];
		int32 Add(const FVector3f& P, const FVector3f& N, const FVector3f& T, const FVector2f& U)
		{
			Nrm.Add(N); Tan.Add(T); UV.Add(U);
			return Pos.Add(P);
		}
		int32 NumTriangles() const { return Tris[0].Num() + Tris[1].Num() + Tris[2].Num(); }
	};

	/** Where the plant is in its life and its year. */
	struct FState
	{
		/** 0 a seedling .. 1 grown. */
		float Maturity = 1.f;
		/** Above ground at all (an annual before sowing or after frost, a perennial in winter: false). */
		bool bAlive = true;
		/** Leaf size by the season (unfolding in spring) and the share of its leaves still on. */
		float LeafScale = 1.f;
		float Present = 1.f;
		/** Share of its flowers open. */
		float Bloom = 0.f;
		/** Killed by frost: 0 .. 1 browned. */
		float Wither = 0.f;
		/** The leaves' colour (season), when the texture does not carry it. */
		FLinearColor LeafColour = FLinearColor::Green;
		/** The whole plant scaled about its foot, 1 = as built (a garden's sprout: GrownState only). */
		float Scale = 1.f;
		/** Changes whenever the mesh would. */
		uint32 Key = 0;
	};

	FState State(const FPlantSpecies& S, uint32 Seed, float Age, float Day);

	/**
	 * The plant at a growth given from outside instead of its age and the calendar (a garden bed, AProceduralPlant::SetGrowth):
	 * Growth01 0 just sprouted .. 1 full grown and ripe. Always alive and in full leaf; its flowers (and Berry fruit) come with
	 * the growth, from 0.4 and all out at 0.9, whatever the day. Day is only read by a seaweed (EPlantHerbForm::Alga).
	 */
	FState GrownState(const FPlantSpecies& S, uint32 Seed, float Growth01, float Day);

	/** The plant at that state; OutHeight / OutRadius: its size, m. */
	void Build(const FPlantSpecies& S, uint32 Seed, const FState& St, FHerbGeometry& Out, float& OutHeight, float& OutRadius);

	/** A mesh of the three sections (rebuilt in place when given one). */
	UStaticMesh* BuildMesh(UObject* Outer, UStaticMesh* Mesh, FName Name, const FHerbGeometry& G);

	/** The species thinned for a far LOD: a third of the leaves, half again as large, fewer stems and flowers (as AForestFloor's). */
	FPlantSpecies LiteSpecies(const FPlantSpecies& S);
	/** A new mesh of two LODs (L0 near, L1 from screen size Screen1), the three sections each, for hierarchical instances. */
	UStaticMesh* BuildMeshLods(UObject* Outer, FName Name, const FHerbGeometry& L0, const FHerbGeometry& L1, float Screen1);

	/** The leaves' texture: true colours (variegation, a cactus's areoles) when the species has a pattern, else null. */
	UTexture2D* BuildLeafTexture(UObject* Outer, const FPlantSpecies& S);
	/** True when BuildLeafTexture paints the colours (the material's colour then stays white). */
	bool LeafTextureCarriesColour(const FPlantSpecies& S);
	/** Four colour variants of the species' petals and their centre, side by side. */
	UTexture2D* BuildFlowerAtlas(UObject* Outer, const FPlantSpecies& S);
	/**
	 * BuildLeafTexture and BuildFlowerAtlas painted once per species and shared by every bed plant, grass patch and forest
	 * floor kind that draws it (they depend on the species only). They live in the transient package, kept alive by the
	 * materials that use them; with the last of those gone they are collected and painted again on the next call.
	 */
	UTexture2D* SharedLeafTexture(const FPlantSpecies& S);
	UTexture2D* SharedFlowerAtlas(const FPlantSpecies& S);

	/** A flower pot Diameter cm across at the rim: section 0 the pot, 1 the soil; the soil's top is at PotSoilZ. */
	UStaticMesh* BuildPot(UObject* Outer, float Diameter);
	float PotSoilZ(float Diameter);

	/** The presets of flowers, hedges and house plants (PlantSpeciesHerbs.cpp), in the species library after the trees. */
	TArray<FPlantSpecies> Species();
	/** The forest floor's dwarf shrubs, ferns and wood sorrel (PlantSpeciesFloor.cpp, drawn by AForestFloor). */
	TArray<FPlantSpecies> FloorSpecies();
	/** Seaweeds and eelgrass (PlantAlga.cpp, drawn by ULyudSeabedComponent). */
	TArray<FPlantSpecies> SeaSpecies();
	/** The North's shrubs (forest bakes) and herbs (AProceduralGrass herb patches): PlantSpeciesNorth.cpp, docs/north.md. */
	TArray<FPlantSpecies> NorthSpecies();
	/** The allotment's crops (PlantSpeciesGarden.cpp, docs/allotment.md): radish, dill, strawberry, potato, tomato, sunflower. */
	TArray<FPlantSpecies> GardenSpecies();
}

/** The seaweeds' and sea grass's build (EPlantHerbForm::Alga, PlantAlga.cpp): Leaves the fronds, Stems the holdfast and
 * stalk, Flowers the air bladders and ripe tips. In the fronds' UVs V runs 0 at the base .. 1 at the tip. */
namespace PlantAlgae
{
	PlantHerbs::FState State(const FPlantSpecies& S, uint32 Seed, float Age, float Day);
	void Build(const FPlantSpecies& S, uint32 Seed, const PlantHerbs::FState& St, PlantHerbs::FHerbGeometry& Out);
}
