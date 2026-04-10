//==================================================================================================
// BiomePainterConfig - Biome Definition System
//==================================================================================================
// Defines biome templates with layered vegetation rules. Each biome has multiple
// layers (canopy, understory, ground cover, rocks) with per-layer slope, altitude,
// density, and prefab settings. Users assign their own prefabs to each layer slot.
//==================================================================================================

#ifdef WORKBENCH

//----------------------------------------------------------------------------------------------
// A single layer within a biome (e.g., "Canopy Trees", "Ground Rocks")
//----------------------------------------------------------------------------------------------
[BaseContainerProps(), BaseContainerCustomTitleField("m_sLayerName")]
class BiomeLayer
{
	[Attribute("Layer", UIWidgets.EditBox, desc: "Display name for this layer", category: "Layer")]
	string m_sLayerName;

	[Attribute("", UIWidgets.Auto, desc: "Prefabs to spawn in this layer", params: "et", category: "Layer")]
	ref array<ResourceName> m_aPrefabs;

	[Attribute("", UIWidgets.Auto, desc: "Spawn weights per prefab (parallel to prefabs list). Higher = more frequent.", category: "Layer")]
	ref array<float> m_aWeights;

	[Attribute("5.0", UIWidgets.Slider, desc: "Minimum distance between objects in this layer", params: "1 100 0.5", category: "Spacing")]
	float m_fMinDistance;

	[Attribute("1.0", UIWidgets.Slider, desc: "Density multiplier (1.0 = normal, 0.5 = half, 2.0 = double)", params: "0.05 3.0 0.05", category: "Spacing")]
	float m_fDensityMultiplier;

	[Attribute("0", UIWidgets.Slider, desc: "Min terrain slope (degrees) for this layer", params: "0 90 1", category: "Terrain")]
	float m_fSlopeMin;

	[Attribute("90", UIWidgets.Slider, desc: "Max terrain slope (degrees) for this layer", params: "0 90 1", category: "Terrain")]
	float m_fSlopeMax;

	[Attribute("-500", UIWidgets.Slider, desc: "Min altitude for this layer", params: "-500 5000 1", category: "Terrain")]
	float m_fAltMin;

	[Attribute("5000", UIWidgets.Slider, desc: "Max altitude for this layer", params: "-500 5000 1", category: "Terrain")]
	float m_fAltMax;

	[Attribute("0.8", UIWidgets.Slider, desc: "Min random scale", params: "0.1 5.0 0.05", category: "Object")]
	float m_fScaleMin;

	[Attribute("1.2", UIWidgets.Slider, desc: "Max random scale", params: "0.1 5.0 0.05", category: "Object")]
	float m_fScaleMax;

	[Attribute("false", UIWidgets.CheckBox, desc: "Align pitch/roll to terrain slope (good for rocks)", category: "Object")]
	bool m_bAlignToSlope;

	[Attribute("0", UIWidgets.Slider, desc: "Vertical offset", params: "-10 10 0.1", category: "Object")]
	float m_fHeightOffset;

	//----------------------------------------------------------------------------------------------
	// Returns true if this layer has at least one valid prefab
	bool HasValidPrefabs()
	{
		if (!m_aPrefabs || m_aPrefabs.IsEmpty())
			return false;

		foreach (ResourceName res : m_aPrefabs)
		{
			if (res != "")
				return true;
		}
		return false;
	}

	//----------------------------------------------------------------------------------------------
	// Get a random prefab from this layer using weights
	ResourceName GetWeightedRandomPrefab()
	{
		if (!m_aPrefabs || m_aPrefabs.IsEmpty())
			return "";

		// Build valid prefab + weight lists
		ref array<int> validIndices = new array<int>();
		ref array<float> validWeights = new array<float>();

		for (int i = 0; i < m_aPrefabs.Count(); i++)
		{
			if (m_aPrefabs[i] == "")
				continue;

			validIndices.Insert(i);

			float weight = 1.0;
			if (m_aWeights && i < m_aWeights.Count() && m_aWeights[i] > 0)
				weight = m_aWeights[i];

			validWeights.Insert(weight);
		}

		if (validIndices.IsEmpty())
			return "";

		int selectedIdx = TerrainUtils.WeightedRandom(validWeights);
		if (selectedIdx < 0)
			return "";

		return m_aPrefabs[validIndices[selectedIdx]];
	}

	//----------------------------------------------------------------------------------------------
	// Get random scale within range (delegates to shared utility)
	float GetRandomScale()
	{
		return TerrainUtils.GetRandomScale(m_fScaleMin, m_fScaleMax);
	}

	//----------------------------------------------------------------------------------------------
	// Check if terrain at this point is valid for this layer
	bool IsTerrainValidForLayer(float slope, float altitude)
	{
		if (slope < m_fSlopeMin || slope > m_fSlopeMax)
			return false;
		if (altitude < m_fAltMin || altitude > m_fAltMax)
			return false;
		return true;
	}
}

//----------------------------------------------------------------------------------------------
// Complete biome definition with multiple layers
//----------------------------------------------------------------------------------------------
[BaseContainerProps(), BaseContainerCustomTitleField("m_sBiomeName")]
class BiomeDefinition
{
	[Attribute("Custom Biome", UIWidgets.EditBox, desc: "Biome name")]
	string m_sBiomeName;

	[Attribute("", UIWidgets.Object, desc: "Vegetation layers (canopy, understory, ground cover, etc.)")]
	ref array<ref BiomeLayer> m_aLayers;

	void BiomeDefinition()
	{
		m_aLayers = new array<ref BiomeLayer>();
	}

	//----------------------------------------------------------------------------------------------
	// Returns count of layers that have valid prefabs
	int GetValidLayerCount()
	{
		int count = 0;
		foreach (BiomeLayer layer : m_aLayers)
		{
			if (layer && layer.HasValidPrefabs())
				count++;
		}
		return count;
	}
}

//----------------------------------------------------------------------------------------------
// Static factory for built-in biome templates
// Creates pre-configured BiomeDefinitions with sensible defaults.
// Users then assign their own prefabs to each layer.
//----------------------------------------------------------------------------------------------
class BiomePainterConfig
{
	//----------------------------------------------------------------------------------------------
	// Create a biome template by type index
	// 0=Dense Forest, 1=Light Woodland, 2=Rocky Hillside,
	// 3=Meadow, 4=Riverside, 5=Village Edge
	//----------------------------------------------------------------------------------------------
	static BiomeDefinition CreateTemplate(int biomeType)
	{
		switch (biomeType)
		{
			case 0: return CreateDenseForest();
			case 1: return CreateLightWoodland();
			case 2: return CreateRockyHillside();
			case 3: return CreateMeadow();
			case 4: return CreateRiverside();
			case 5: return CreateVillageEdge();
		}
		return CreateDenseForest(); // fallback
	}

	//----------------------------------------------------------------------------------------------
	static BiomeDefinition CreateDenseForest()
	{
		BiomeDefinition biome = new BiomeDefinition();
		biome.m_sBiomeName = "Dense Forest";

		// Layer 1: Canopy (large trees)
		BiomeLayer canopy = new BiomeLayer();
		canopy.m_sLayerName = "Canopy Trees";
		canopy.m_fMinDistance = 8.0;
		canopy.m_fDensityMultiplier = 1.0;
		canopy.m_fSlopeMin = 0;
		canopy.m_fSlopeMax = 25;
		canopy.m_fScaleMin = 0.9;
		canopy.m_fScaleMax = 1.3;
		canopy.m_bAlignToSlope = false;
		canopy.m_fHeightOffset = 0;
		biome.m_aLayers.Insert(canopy);

		// Layer 2: Understory (small trees, bushes)
		BiomeLayer understory = new BiomeLayer();
		understory.m_sLayerName = "Understory / Bushes";
		understory.m_fMinDistance = 4.0;
		understory.m_fDensityMultiplier = 0.7;
		understory.m_fSlopeMin = 0;
		understory.m_fSlopeMax = 30;
		understory.m_fScaleMin = 0.7;
		understory.m_fScaleMax = 1.1;
		understory.m_bAlignToSlope = false;
		understory.m_fHeightOffset = 0;
		biome.m_aLayers.Insert(understory);

		// Layer 3: Ground clutter (stumps, logs, rocks)
		BiomeLayer ground = new BiomeLayer();
		ground.m_sLayerName = "Ground Clutter";
		ground.m_fMinDistance = 3.0;
		ground.m_fDensityMultiplier = 0.4;
		ground.m_fSlopeMin = 0;
		ground.m_fSlopeMax = 35;
		ground.m_fScaleMin = 0.6;
		ground.m_fScaleMax = 1.0;
		ground.m_bAlignToSlope = true;
		ground.m_fHeightOffset = 0;
		biome.m_aLayers.Insert(ground);

		return biome;
	}

	//----------------------------------------------------------------------------------------------
	static BiomeDefinition CreateLightWoodland()
	{
		BiomeDefinition biome = new BiomeDefinition();
		biome.m_sBiomeName = "Light Woodland";

		BiomeLayer trees = new BiomeLayer();
		trees.m_sLayerName = "Scattered Trees";
		trees.m_fMinDistance = 15.0;
		trees.m_fDensityMultiplier = 0.6;
		trees.m_fSlopeMin = 0;
		trees.m_fSlopeMax = 30;
		trees.m_fScaleMin = 0.8;
		trees.m_fScaleMax = 1.4;
		trees.m_bAlignToSlope = false;
		biome.m_aLayers.Insert(trees);

		BiomeLayer bushes = new BiomeLayer();
		bushes.m_sLayerName = "Bushes";
		bushes.m_fMinDistance = 5.0;
		bushes.m_fDensityMultiplier = 0.5;
		bushes.m_fSlopeMin = 0;
		bushes.m_fSlopeMax = 35;
		bushes.m_fScaleMin = 0.7;
		bushes.m_fScaleMax = 1.2;
		bushes.m_bAlignToSlope = false;
		biome.m_aLayers.Insert(bushes);

		BiomeLayer clutter = new BiomeLayer();
		clutter.m_sLayerName = "Ground Clutter";
		clutter.m_fMinDistance = 2.5;
		clutter.m_fDensityMultiplier = 0.3;
		clutter.m_fSlopeMin = 0;
		clutter.m_fSlopeMax = 25;
		clutter.m_fScaleMin = 0.5;
		clutter.m_fScaleMax = 1.0;
		clutter.m_bAlignToSlope = true;
		biome.m_aLayers.Insert(clutter);

		return biome;
	}

	//----------------------------------------------------------------------------------------------
	static BiomeDefinition CreateRockyHillside()
	{
		BiomeDefinition biome = new BiomeDefinition();
		biome.m_sBiomeName = "Rocky Hillside";

		BiomeLayer bigRocks = new BiomeLayer();
		bigRocks.m_sLayerName = "Large Rocks";
		bigRocks.m_fMinDistance = 10.0;
		bigRocks.m_fDensityMultiplier = 0.5;
		bigRocks.m_fSlopeMin = 10;
		bigRocks.m_fSlopeMax = 60;
		bigRocks.m_fScaleMin = 0.8;
		bigRocks.m_fScaleMax = 1.5;
		bigRocks.m_bAlignToSlope = true;
		biome.m_aLayers.Insert(bigRocks);

		BiomeLayer smallRocks = new BiomeLayer();
		smallRocks.m_sLayerName = "Small Rocks";
		smallRocks.m_fMinDistance = 4.0;
		smallRocks.m_fDensityMultiplier = 0.7;
		smallRocks.m_fSlopeMin = 5;
		smallRocks.m_fSlopeMax = 70;
		smallRocks.m_fScaleMin = 0.5;
		smallRocks.m_fScaleMax = 1.2;
		smallRocks.m_bAlignToSlope = true;
		biome.m_aLayers.Insert(smallRocks);

		BiomeLayer bushes = new BiomeLayer();
		bushes.m_sLayerName = "Sparse Bushes";
		bushes.m_fMinDistance = 8.0;
		bushes.m_fDensityMultiplier = 0.3;
		bushes.m_fSlopeMin = 0;
		bushes.m_fSlopeMax = 40;
		bushes.m_fScaleMin = 0.6;
		bushes.m_fScaleMax = 1.0;
		bushes.m_bAlignToSlope = false;
		biome.m_aLayers.Insert(bushes);

		return biome;
	}

	//----------------------------------------------------------------------------------------------
	static BiomeDefinition CreateMeadow()
	{
		BiomeDefinition biome = new BiomeDefinition();
		biome.m_sBiomeName = "Meadow / Grassland";

		BiomeLayer trees = new BiomeLayer();
		trees.m_sLayerName = "Occasional Trees";
		trees.m_fMinDistance = 30.0;
		trees.m_fDensityMultiplier = 0.2;
		trees.m_fSlopeMin = 0;
		trees.m_fSlopeMax = 15;
		trees.m_fScaleMin = 0.9;
		trees.m_fScaleMax = 1.3;
		trees.m_bAlignToSlope = false;
		biome.m_aLayers.Insert(trees);

		BiomeLayer bushes = new BiomeLayer();
		bushes.m_sLayerName = "Bushes / Flowers";
		bushes.m_fMinDistance = 6.0;
		bushes.m_fDensityMultiplier = 0.4;
		bushes.m_fSlopeMin = 0;
		bushes.m_fSlopeMax = 20;
		bushes.m_fScaleMin = 0.6;
		bushes.m_fScaleMax = 1.1;
		bushes.m_bAlignToSlope = false;
		biome.m_aLayers.Insert(bushes);

		BiomeLayer clutter = new BiomeLayer();
		clutter.m_sLayerName = "Grass Clumps";
		clutter.m_fMinDistance = 3.0;
		clutter.m_fDensityMultiplier = 0.5;
		clutter.m_fSlopeMin = 0;
		clutter.m_fSlopeMax = 15;
		clutter.m_fScaleMin = 0.5;
		clutter.m_fScaleMax = 1.0;
		clutter.m_bAlignToSlope = false;
		biome.m_aLayers.Insert(clutter);

		return biome;
	}

	//----------------------------------------------------------------------------------------------
	static BiomeDefinition CreateRiverside()
	{
		BiomeDefinition biome = new BiomeDefinition();
		biome.m_sBiomeName = "Riverside";

		BiomeLayer trees = new BiomeLayer();
		trees.m_sLayerName = "Riverside Trees";
		trees.m_fMinDistance = 12.0;
		trees.m_fDensityMultiplier = 0.6;
		trees.m_fSlopeMin = 0;
		trees.m_fSlopeMax = 20;
		trees.m_fAltMin = -500;
		trees.m_fAltMax = 100;
		trees.m_fScaleMin = 0.8;
		trees.m_fScaleMax = 1.3;
		trees.m_bAlignToSlope = false;
		biome.m_aLayers.Insert(trees);

		BiomeLayer reeds = new BiomeLayer();
		reeds.m_sLayerName = "Reeds / Cattails";
		reeds.m_fMinDistance = 2.0;
		reeds.m_fDensityMultiplier = 0.8;
		reeds.m_fSlopeMin = 0;
		reeds.m_fSlopeMax = 10;
		reeds.m_fAltMin = -500;
		reeds.m_fAltMax = 50;
		reeds.m_fScaleMin = 0.7;
		reeds.m_fScaleMax = 1.2;
		reeds.m_bAlignToSlope = false;
		biome.m_aLayers.Insert(reeds);

		BiomeLayer rocks = new BiomeLayer();
		rocks.m_sLayerName = "River Rocks";
		rocks.m_fMinDistance = 5.0;
		rocks.m_fDensityMultiplier = 0.4;
		rocks.m_fSlopeMin = 0;
		rocks.m_fSlopeMax = 30;
		rocks.m_fScaleMin = 0.5;
		rocks.m_fScaleMax = 1.0;
		rocks.m_bAlignToSlope = true;
		biome.m_aLayers.Insert(rocks);

		return biome;
	}

	//----------------------------------------------------------------------------------------------
	static BiomeDefinition CreateVillageEdge()
	{
		BiomeDefinition biome = new BiomeDefinition();
		biome.m_sBiomeName = "Village Edge";

		BiomeLayer trees = new BiomeLayer();
		trees.m_sLayerName = "Garden Trees";
		trees.m_fMinDistance = 20.0;
		trees.m_fDensityMultiplier = 0.3;
		trees.m_fSlopeMin = 0;
		trees.m_fSlopeMax = 10;
		trees.m_fScaleMin = 0.8;
		trees.m_fScaleMax = 1.2;
		trees.m_bAlignToSlope = false;
		biome.m_aLayers.Insert(trees);

		BiomeLayer hedges = new BiomeLayer();
		hedges.m_sLayerName = "Hedges / Fences";
		hedges.m_fMinDistance = 6.0;
		hedges.m_fDensityMultiplier = 0.5;
		hedges.m_fSlopeMin = 0;
		hedges.m_fSlopeMax = 10;
		hedges.m_fScaleMin = 0.9;
		hedges.m_fScaleMax = 1.1;
		hedges.m_bAlignToSlope = false;
		biome.m_aLayers.Insert(hedges);

		BiomeLayer props = new BiomeLayer();
		props.m_sLayerName = "Garden Props";
		props.m_fMinDistance = 4.0;
		props.m_fDensityMultiplier = 0.4;
		props.m_fSlopeMin = 0;
		props.m_fSlopeMax = 8;
		props.m_fScaleMin = 0.8;
		props.m_fScaleMax = 1.1;
		props.m_bAlignToSlope = false;
		biome.m_aLayers.Insert(props);

		return biome;
	}
}

#endif // WORKBENCH
