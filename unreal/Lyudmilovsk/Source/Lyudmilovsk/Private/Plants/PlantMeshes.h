#pragma once

#include "CoreMinimal.h"
#include "MeshDescription.h"
#include "Plants/GrassSpecies.h"
#include "Plants/PlantModel.h"

class UStaticMesh;
class UTexture2D;

/** Everything a plant is drawn with, built in code from its species (cm, Z up). */
namespace PlantMeshes
{
	/**
	 * The tree's wood as one mesh: a tapered tube along every branch, its UVs in bark tiles (U around,
	 * V along). Rebuilds Mesh in place when given one. Vertex colour: R dark base, G young twig, B how
	 * much it sways. Species with bark Scars also get OutScarMask: the tree's own marks (chevrons over
	 * branches, shed-branch eyes, lenticels) in an atlas the mesh maps with UV channel 1. A mask already in
	 * *OutScarMask (from the previous build) is refilled in place when it fits, else replaced by a new one.
	 */
	UStaticMesh* BuildWood(UObject* Outer, UStaticMesh* Mesh, const TArray<FPlantSkeleton::FTube>& Tubes, const FPlantBark& Bark, float Age = 0.f,
	                       uint32 Seed = 0, UTexture2D** OutScarMask = nullptr);

	/**
	 * BuildWood in two halves, for a re-shape off the game thread. PrepareWood is pure data (the vertices, the mesh
	 * description and, with bMarks, the mark mask's pixels): any thread. FinishWood makes the mesh and the mask from it on
	 * the game thread, the same as BuildWood(.., OutScarMask) would have (Prep is consumed).
	 */
	struct FWoodPrep;
	TSharedPtr<FWoodPrep, ESPMode::ThreadSafe> PrepareWood(const TArray<FPlantSkeleton::FTube>& Tubes, const FPlantBark& Bark, float Age, uint32 Seed, bool bMarks);
	UStaticMesh* FinishWood(UObject* Outer, UStaticMesh* Mesh, FWoodPrep& Prep, UTexture2D** OutScarMask);

	/**
	 * A cluster of the species' leaves about the origin (a short twig along Z, blades facing up),
	 * real size, one-sided (the material is two-sided).
	 */
	UStaticMesh* BuildLeafCluster(UObject* Outer, const FPlantSpecies& Species);

	/**
	 * One instance of the species' flowering (Blossom.Form) about the origin, real size (cm): a tuft of catkins hanging from it, a cluster
	 * of flowers standing on it, or a rosette of cones. UVs sit in BuildBlossomAtlas's halves; shaded with the leaf material.
	 */
	UStaticMesh* BuildBlossom(UObject* Outer, const FPlantSpecies& Species);
	/** The texture they share: petals, centre and stalk, or the scale pattern of a catkin or a cone (tinted by the material's Color). */
	UTexture2D* BuildBlossomAtlas(UObject* Outer, const FPlantBlossom& Blossom);
	/** Triangles in one instance. */
	int32 BlossomTriangles(const FPlantBlossom& Blossom);

	/** Bark colour (sRGB) and normal map tiles for the species' pattern; tileable both ways. */
	void BuildBarkTextures(UObject* Outer, const FPlantSpecies& Species, uint32 Seed, UTexture2D*& OutAlbedo, UTexture2D*& OutNormal);

	/** One leaf, centred on its blade: falling leaves and the litter under the tree. */
	UStaticMesh* BuildSingleLeaf(UObject* Outer, const FPlantSpecies& Species);
	/** The species' fruit, 100 units across like the engine sphere (an apple, or an acorn when it never blushes). */
	UStaticMesh* BuildFruit(UObject* Outer, const FPlantSpecies& Species);
	/** Noise (R) and lenticel dots (G) for the fruit skin. */
	UTexture2D* BuildFruitDetail(UObject* Outer);

	/**
	 * A tuft of the grass's blades about the origin (cm, Z up), at the species' height: each blade a tapering,
	 * curved strip leaving the ground at Lean and arching over by Arch. Vertex colour R = how far up the
	 * blade (0 root .. 1 tip: sway and tint), G = a random per blade. Two-sided material.
	 */
	UStaticMesh* BuildGrassTuft(UObject* Outer, const FGrassSpecies& Grass);

	/** A whole tree frozen at one age and day as a static mesh with four LODs, for forests (slot 0 wood, slot 1 leaves). */
	struct FTreeBake
	{
		UStaticMesh* Mesh = nullptr;
		/** Bounding radius, m. */
		float Radius = 0.f;
		int32 Triangles[4] = {};
	};
	/**
	 * The tree AProceduralPlant would draw at (Age, Day), merged into one mesh: LOD0 every branch and leaf cluster,
	 * LOD1 limbs only and every 2nd cluster (larger), LOD2 every 5th, LOD3 trunk and every 14th. Switch distances
	 * are fractions of its size (FarLodDistances, m times Radius is not needed: pass the camera distances in
	 * LodDistances, m). The bark and leaf textures are not made here; the caller gives the materials.
	 */
	FTreeBake BuildTreeBake(UObject* Outer, const FPlantSpecies& Species, uint32 Seed, float Age, float Day, const FVector3f& LodDistances);

	/** The first, heavy half of BuildTreeBake: the four LODs as mesh descriptions. Touches no UObject: run it on any thread. */
	struct FTreePrep
	{
		TArray<FMeshDescription> Lods;
		float Radius = 0.f;
		int32 Triangles[4] = {};
		double Ms = 0.0;
		/** The LOD of the four that Lods[0] is (PrepareTreeBake's FirstLod); Triangles stays indexed by the LOD of the four. */
		int32 FirstLod = 0;
	};
	/**
	 * FirstLod above 0 leaves the nearest LODs out (the mesh then has 4 - FirstLod, switching at the same distances): for a
	 * tree only ever drawn from far away, whose nearest LODs (most of the mesh's memory) would never show.
	 */
	FTreePrep PrepareTreeBake(const FPlantSpecies& Species, uint32 Seed, float Age, float Day, int32 FirstLod = 0);
	/** The second half, on the game thread: the static mesh from the descriptions. */
	FTreeBake FinishTreeBake(UObject* Outer, const FPlantSpecies& Species, uint32 Seed, FTreePrep&& Prep, const FVector3f& LodDistances);

	/** The alpha-masked texture of a foliage card (from LOD2 of a baked tree): a spray of the species' leaves, or its needles. */
	UTexture2D* BuildFoliageCard(UObject* Outer, const FPlantLeafShape& Leaf);

	/** A texture with mips from pixels (row by row), for other generators (herbs, flowers). */
	UTexture2D* MakeTextureFromPixels(UObject* Outer, int32 W, int32 H, TArray<FColor> Pixels, bool bSRGB);

	/** Veins and margin of the species' leaf blade, a greyscale multiplier on the leaf colour. */
	UTexture2D* BuildLeafDetail(UObject* Outer, const FPlantLeafShape& Leaf);
	/**
	 * The leaf detail of a species of the plant library, painted once and shared by everything that draws its leaves (bed
	 * herbs, grass patches' herbs, the forest floor's leaves). It lives in the transient package, kept alive by the materials
	 * that use it; with the last of them gone it is collected and painted again on the next call.
	 */
	UTexture2D* SharedLeafDetail(const FPlantSpecies& Species);
}
