//==================================================================================================
// Terrain Randomizer — "Surprise Me" Auto-Population Tool
//==================================================================================================
// Analyzes terrain in an area (slope, altitude, water proximity) and automatically
// populates it with contextually appropriate objects. Flat areas get scattered trees,
// gentle slopes get dense forest, steep slopes get rocks, water edges get reeds.
//
// The user assigns prefabs to terrain zone slots, sets radius, and clicks Generate.
// The tool does ALL the creative decisions: where to place, how dense, what mix.
//
// Uses: WorldEditorTool (side-panel with thumbnail prefab pickers)
//==================================================================================================

#ifdef WORKBENCH

//----------------------------------------------------------------------------------------------
// Terrain zone classification
//----------------------------------------------------------------------------------------------
enum TerrainZone
{
	FLAT_OPEN,       // 0-5 deg slope (meadows, fields)
	FLAT_LOW,        // 0-5 deg slope, low altitude (near water)
	GENTLE_SLOPE,    // 5-20 deg slope (forest/woodland)
	MODERATE_SLOPE,  // 20-40 deg slope (rocky with sparse vegetation)
	STEEP_SLOPE,     // 40-90 deg slope (cliffs, bare rock)
	WATER_EDGE       // Within water proximity threshold
}

//----------------------------------------------------------------------------------------------
// Prefab wrapper with 3D thumbnail preview for zone prefab lists
//----------------------------------------------------------------------------------------------
[BaseContainerProps(), BaseContainerCustomTitleField("m_sPrefab")]
class TerrainZonePrefab
{
	[Attribute("", UIWidgets.ResourcePickerThumbnail, desc: "Prefab to spawn in this zone", params: "et")]
	ResourceName m_sPrefab;

	bool IsValid()
	{
		return m_sPrefab != "";
	}
}

//----------------------------------------------------------------------------------------------
// Main Tool
//----------------------------------------------------------------------------------------------
[WorkbenchToolAttribute(
	name: "Terrain Randomizer",
	description: "Auto-fill terrain based on slopes, water, and altitude.\n" +
		"Assign prefabs to zone types, set radius, and click Generate.\n" +
		"Ctrl+Z to undo.",
	wbModules: { "WorldEditor" },
	awesomeFontCode: 0xF074)] // magic wand icon
class TerrainRandomizerTool : WorldEditorTool
{
	//==============================================================================================
	// AREA
	//==============================================================================================
	[Attribute("100", UIWidgets.Slider, desc: "How far out to fill (meters from center)", params: "10 2000 5", category: "Area")]
	protected float m_fRadius;

	[Attribute("true", UIWidgets.CheckBox, desc: "Center on selected entity (off = center on camera)", category: "Area")]
	protected bool m_bUseSelection;

	//==============================================================================================
	// FLAT OPEN — meadows, clearings, fields (0-5 deg slope)
	//==============================================================================================
	[Attribute("", UIWidgets.Object, desc: "What to scatter on flat open ground (grass, flowers, scattered trees)", category: "Flat Open")]
	protected ref array<ref TerrainZonePrefab> m_aFlatOpenPrefabs;

	[Attribute("15", UIWidgets.Slider, desc: "Gap between objects (meters)", params: "2 100 1", category: "Flat Open")]
	protected float m_fFlatOpenSpacing;

	[Attribute("0.3", UIWidgets.Slider, desc: "How much to fill (0 = empty, 1 = packed)", params: "0 1 0.05", category: "Flat Open")]
	protected float m_fFlatOpenDensity;

	//==============================================================================================
	// FLAT LOW — lowlands near water level
	//==============================================================================================
	[Attribute("", UIWidgets.Object, desc: "What to place in low-lying wet areas (reeds, willows)", category: "Flat Low")]
	protected ref array<ref TerrainZonePrefab> m_aFlatLowPrefabs;

	[Attribute("4", UIWidgets.Slider, desc: "Gap between objects (meters)", params: "1 50 1", category: "Flat Low")]
	protected float m_fFlatLowSpacing;

	[Attribute("0.6", UIWidgets.Slider, desc: "How much to fill (0 = empty, 1 = packed)", params: "0 1 0.05", category: "Flat Low")]
	protected float m_fFlatLowDensity;

	//==============================================================================================
	// GENTLE SLOPES — forest and woodland (5-20 deg)
	//==============================================================================================
	[Attribute("", UIWidgets.Object, desc: "Trees and bushes for forested hillsides", category: "Gentle Slopes")]
	protected ref array<ref TerrainZonePrefab> m_aGentleSlopePrefabs;

	[Attribute("7", UIWidgets.Slider, desc: "Gap between objects (meters)", params: "2 50 1", category: "Gentle Slopes")]
	protected float m_fGentleSlopeSpacing;

	[Attribute("0.8", UIWidgets.Slider, desc: "How much to fill — this is usually the densest zone", params: "0 1 0.05", category: "Gentle Slopes")]
	protected float m_fGentleSlopeDensity;

	//==============================================================================================
	// MODERATE SLOPES — rocky terrain with sparse cover (20-40 deg)
	//==============================================================================================
	[Attribute("", UIWidgets.Object, desc: "Rocks and sparse bushes for steep-ish terrain", category: "Moderate Slopes")]
	protected ref array<ref TerrainZonePrefab> m_aModSlopePrefabs;

	[Attribute("6", UIWidgets.Slider, desc: "Gap between objects (meters)", params: "2 50 1", category: "Moderate Slopes")]
	protected float m_fModSlopeSpacing;

	[Attribute("0.5", UIWidgets.Slider, desc: "How much to fill (0 = empty, 1 = packed)", params: "0 1 0.05", category: "Moderate Slopes")]
	protected float m_fModSlopeDensity;

	//==============================================================================================
	// STEEP SLOPES — cliffs, bare rock (40+ deg)
	//==============================================================================================
	[Attribute("", UIWidgets.Object, desc: "Boulders and cliff rocks for very steep faces", category: "Steep Slopes")]
	protected ref array<ref TerrainZonePrefab> m_aSteepSlopePrefabs;

	[Attribute("10", UIWidgets.Slider, desc: "Gap between objects (meters)", params: "2 100 1", category: "Steep Slopes")]
	protected float m_fSteepSlopeSpacing;

	[Attribute("0.3", UIWidgets.Slider, desc: "How much to fill (0 = empty, 1 = packed)", params: "0 1 0.05", category: "Steep Slopes")]
	protected float m_fSteepSlopeDensity;

	//==============================================================================================
	// WATER EDGE — shorelines, riverbanks
	//==============================================================================================
	[Attribute("", UIWidgets.Object, desc: "Reeds, river rocks, driftwood along the waterline", category: "Water Edge")]
	protected ref array<ref TerrainZonePrefab> m_aWaterEdgePrefabs;

	[Attribute("3", UIWidgets.Slider, desc: "Gap between objects (meters)", params: "1 30 1", category: "Water Edge")]
	protected float m_fWaterEdgeSpacing;

	[Attribute("0.7", UIWidgets.Slider, desc: "How much to fill (0 = empty, 1 = packed)", params: "0 1 0.05", category: "Water Edge")]
	protected float m_fWaterEdgeDensity;

	[Attribute("15", UIWidgets.Slider, desc: "How close to water counts as shoreline (meters)", params: "2 50 1", category: "Water Edge")]
	protected float m_fWaterProximity;

	//==============================================================================================
	// GLOBAL
	//==============================================================================================
	[Attribute("5000", UIWidgets.Slider, desc: "Stop after this many objects (0 = no limit)", params: "0 50000 100", category: "Global")]
	protected int m_iMaxObjects;

	[Attribute("0.7", UIWidgets.Slider, desc: "Smallest random scale", params: "0.1 3.0 0.05", category: "Global")]
	protected float m_fScaleMin;

	[Attribute("1.3", UIWidgets.Slider, desc: "Largest random scale", params: "0.1 3.0 0.05", category: "Global")]
	protected float m_fScaleMax;

	[Attribute("true", UIWidgets.CheckBox, desc: "Tilt rocks and clutter to match steep slopes", category: "Global")]
	protected bool m_bAlignToSlopeAbove15;

	[Attribute("0.05", UIWidgets.Slider, desc: "Clump size (smaller = bigger natural patches)", params: "0.005 0.3 0.005", category: "Global")]
	protected float m_fNoiseScale;

	[Attribute("0.4", UIWidgets.Slider, desc: "How patchy the placement is (0 = even, 1 = very clumpy)", params: "0 1 0.05", category: "Global")]
	protected float m_fNoiseInfluence;

	[Attribute("5", UIWidgets.Slider, desc: "Ground lower than this (relative to center) counts as Flat Low zone", params: "0 50 1", category: "Global")]
	protected float m_fLowAltitudeThreshold;

	[Attribute("false", UIWidgets.CheckBox, desc: "Skip spots where something already exists", category: "Global")]
	protected bool m_bAvoidExisting;

	[Attribute("1", UIWidgets.ComboBox, desc: "Console log detail",
		enums: { ParamEnum("Silent", "0"), ParamEnum("Normal", "1"), ParamEnum("Verbose", "2") },
		category: "Global")]
	protected int m_iVerbosity;

	//==============================================================================================
	// INTERNAL STATE
	//==============================================================================================
	protected BaseWorld m_World;
	protected ref array<IEntitySource> m_aCreatedSources;
	protected int m_iNoiseSeed;
	protected bool m_bCollisionDetected;

	// Zone stats
	protected int m_iZoneFlatOpen;
	protected int m_iZoneFlatLow;
	protected int m_iZoneGentle;
	protected int m_iZoneMod;
	protected int m_iZoneSteep;
	protected int m_iZoneWaterEdge;

	//==============================================================================================
	// TOOL LIFECYCLE
	//==============================================================================================
	override void OnActivate()
	{
		m_aCreatedSources = new array<IEntitySource>();

		if (m_API)
			m_World = m_API.GetWorld();

		Log("Terrain Randomizer activated. Add prefabs to zones, then click Generate.");
	}

	override void OnDeActivate()
	{
		// Nothing to clean up
	}

	//==============================================================================================
	// ENTRY POINTS (Buttons in panel)
	//==============================================================================================
	[ButtonAttribute("Randomize Terrain")]
	void RunRandomizer()
	{
		PerformRandomization();
	}

	[ButtonAttribute("Analyze Area (Preview Only)")]
	void AnalyzeOnly()
	{
		if (!m_API)
			return;

		if (!m_World)
			m_World = m_API.GetWorld();

		if (!m_World)
		{
			Log("Failed to get BaseWorld!", LogLevel.ERROR);
			return;
		}

		vector centerPos;
		if (!GetCenterPosition(centerPos))
			return;

		AnalyzeTerrain(centerPos);
		PrintAnalysisReport(centerPos);
	}

	//==============================================================================================
	// MAIN LOGIC
	//==============================================================================================
	protected void PerformRandomization()
	{
		Log("=== Terrain Randomizer: Starting ===");

		if (!m_API)
		{
			Log("No API available!", LogLevel.ERROR);
			return;
		}

		if (!m_World)
			m_World = m_API.GetWorld();

		if (!m_World)
		{
			Log("Failed to get BaseWorld!", LogLevel.ERROR);
			return;
		}

		vector centerPos;
		if (!GetCenterPosition(centerPos))
			return;

		m_iNoiseSeed = Math.RandomInt(0, 99999);
		m_aCreatedSources = new array<IEntitySource>();

		// Step 1: Analyze terrain
		AnalyzeTerrain(centerPos);
		PrintAnalysisReport(centerPos);

		// Step 2: Check that at least one zone has prefabs
		if (!HasAnyPrefabs())
		{
			Log("No prefabs assigned to any zone! Add prefabs to at least one terrain zone category.", LogLevel.ERROR);
			return;
		}

		// Step 3: Generate
		bool manageAction = m_API.BeginEntityAction("Terrain Randomize");

		int totalSpawned = GenerateAll(centerPos);

		if (manageAction)
			m_API.EndEntityAction();

		// Step 4: Select all created entities
		if (m_aCreatedSources.Count() > 0)
		{
			m_API.ClearEntitySelection();
			foreach (IEntitySource src : m_aCreatedSources)
			{
				if (src)
					m_API.AddToEntitySelection(src);
			}
		}

		Log(string.Format("=== Complete! Placed %1 objects across terrain ===", totalSpawned));
	}

	//==============================================================================================
	// TERRAIN ANALYSIS
	//==============================================================================================
	protected void AnalyzeTerrain(vector center)
	{
		m_iZoneFlatOpen = 0;
		m_iZoneFlatLow = 0;
		m_iZoneGentle = 0;
		m_iZoneMod = 0;
		m_iZoneSteep = 0;
		m_iZoneWaterEdge = 0;

		float centerAltitude = m_API.GetTerrainSurfaceY(center[0], center[2]);

		// Sample grid across the area
		float step = m_fRadius / 10.0;
		if (step < 2)
			step = 2;

		for (float x = center[0] - m_fRadius; x <= center[0] + m_fRadius; x += step)
		{
			for (float z = center[2] - m_fRadius; z <= center[2] + m_fRadius; z += step)
			{
				float dx = x - center[0];
				float dz = z - center[2];
				if (dx * dx + dz * dz > m_fRadius * m_fRadius)
					continue;

				TerrainZone zone = ClassifyPoint(x, z, centerAltitude);

				switch (zone)
				{
					case TerrainZone.FLAT_OPEN: m_iZoneFlatOpen++; break;
					case TerrainZone.FLAT_LOW: m_iZoneFlatLow++; break;
					case TerrainZone.GENTLE_SLOPE: m_iZoneGentle++; break;
					case TerrainZone.MODERATE_SLOPE: m_iZoneMod++; break;
					case TerrainZone.STEEP_SLOPE: m_iZoneSteep++; break;
					case TerrainZone.WATER_EDGE: m_iZoneWaterEdge++; break;
				}
			}
		}
	}

	//----------------------------------------------------------------------------------------------
	protected TerrainZone ClassifyPoint(float x, float z, float centerAltitude)
	{
		float altitude = m_API.GetTerrainSurfaceY(x, z);
		float slope = TerrainUtils.GetSlopeAtPoint(m_API, x, z);

		// Underwater = skip
		if (!TerrainUtils.IsAboveWater(m_World, x, z))
			return TerrainZone.FLAT_LOW;

		// Water edge proximity
		if (IsNearWater(x, z) && slope < 15)
			return TerrainZone.WATER_EDGE;

		// Classify by slope
		if (slope >= 40)
			return TerrainZone.STEEP_SLOPE;
		if (slope >= 20)
			return TerrainZone.MODERATE_SLOPE;
		if (slope >= 5)
			return TerrainZone.GENTLE_SLOPE;

		// Flat — check altitude relative to center
		float altDiff = altitude - centerAltitude;
		if (altDiff < -m_fLowAltitudeThreshold)
			return TerrainZone.FLAT_LOW;

		return TerrainZone.FLAT_OPEN;
	}

	//----------------------------------------------------------------------------------------------
	protected bool IsNearWater(float x, float z)
	{
		float step = m_fWaterProximity * 0.5;
		if (!TerrainUtils.IsAboveWater(m_World, x + step, z)) return true;
		if (!TerrainUtils.IsAboveWater(m_World, x - step, z)) return true;
		if (!TerrainUtils.IsAboveWater(m_World, x, z + step)) return true;
		if (!TerrainUtils.IsAboveWater(m_World, x, z - step)) return true;
		return false;
	}

	//==============================================================================================
	// GENERATION
	//==============================================================================================
	protected int GenerateAll(vector center)
	{
		float centerAltitude = m_API.GetTerrainSurfaceY(center[0], center[2]);
		int totalSpawned = 0;
		int totalSkippedNoPrefab = 0;
		int totalSkippedDensity = 0;
		int totalSkippedNoise = 0;
		int totalCandidates = 0;

		// Find the finest spacing we need
		float fineSpacing = GetFinestSpacing();
		if (fineSpacing <= 0)
		{
			Log("No zone has valid prefabs!", LogLevel.ERROR);
			return 0;
		}

		Log(string.Format("Generating with grid step: %1m, radius: %2m", fineSpacing, m_fRadius));

		// Generate jittered grid of candidate points
		float step = fineSpacing;
		bool hitMax = false;

		for (float gx = center[0] - m_fRadius; gx <= center[0] + m_fRadius && !hitMax; gx += step)
		{
			for (float gz = center[2] - m_fRadius; gz <= center[2] + m_fRadius && !hitMax; gz += step)
			{
				// Max objects cap (0 = unlimited)
				if (m_iMaxObjects > 0 && totalSpawned >= m_iMaxObjects)
				{
					Log(string.Format("Hit max objects limit (%1).", m_iMaxObjects));
					hitMax = true;
					break;
				}

				// Jitter for natural look
				float jx = gx + Math.RandomFloat(-step * 0.4, step * 0.4);
				float jz = gz + Math.RandomFloat(-step * 0.4, step * 0.4);

				// Circle boundary
				float dx = jx - center[0];
				float dz = jz - center[2];
				if (dx * dx + dz * dz > m_fRadius * m_fRadius)
					continue;

				// Water check
				if (!TerrainUtils.IsAboveWater(m_World, jx, jz))
					continue;

				totalCandidates++;

				// Classify point
				TerrainZone zone = ClassifyPoint(jx, jz, centerAltitude);

				// Get prefabs and config for this zone
				ResourceName chosenPrefab = PickZonePrefab(zone);
				float zoneSpacing = GetZoneSpacing(zone);
				float zoneDensity = GetZoneDensity(zone);

				// Skip if no prefabs for this zone
				if (chosenPrefab == "")
				{
					totalSkippedNoPrefab++;
					continue;
				}

				// Spacing probability — if zone wants wider spacing than our grid, skip proportionally
				if (zoneSpacing > step)
				{
					float ratio = (step * step) / (zoneSpacing * zoneSpacing);
					if (Math.RandomFloat(0, 1) > ratio)
						continue;
				}

				// Density check
				if (Math.RandomFloat(0, 1) > zoneDensity)
				{
					totalSkippedDensity++;
					continue;
				}

				// Noise-based clumping
				if (m_fNoiseInfluence > 0)
				{
					float noiseVal = TerrainUtils.FBM(jx * m_fNoiseScale, jz * m_fNoiseScale, 3, 2.0, 0.5, m_iNoiseSeed);
					float noiseFactor = (noiseVal + 1.0) * 0.5;
					float threshold = 1.0 - (m_fNoiseInfluence * (1.0 - noiseFactor));
					if (Math.RandomFloat(0, 1) > threshold)
					{
						totalSkippedNoise++;
						continue;
					}
				}

				// Collision avoidance
				if (m_bAvoidExisting && HasExistingEntity(Vector(jx, 0, jz), zoneSpacing * 0.5))
					continue;

				// Scale
				float scale = TerrainUtils.GetRandomScale(m_fScaleMin, m_fScaleMax);

				// Slope alignment
				float slope = TerrainUtils.GetSlopeAtPoint(m_API, jx, jz);
				bool align = m_bAlignToSlopeAbove15 && slope > 15;

				// Random yaw
				float yaw = Math.RandomFloat(0, 360);

				// Spawn
				vector pos = Vector(jx, 0, jz);
				if (SpawnEntity(chosenPrefab, pos, yaw, scale, align, 0))
					totalSpawned++;
			}
		}

		// Verbose stats
		if (m_iVerbosity >= 2)
		{
			Log(string.Format("Candidates: %1, Spawned: %2", totalCandidates, totalSpawned));
			Log(string.Format("Skipped - no prefab: %1, density: %2, noise: %3",
				totalSkippedNoPrefab, totalSkippedDensity, totalSkippedNoise));
		}

		return totalSpawned;
	}

	//----------------------------------------------------------------------------------------------
	// Get the finest spacing from all zones that have prefabs
	//----------------------------------------------------------------------------------------------
	protected float GetFinestSpacing()
	{
		float finest = 9999;

		if (HasValidZonePrefabs(m_aFlatOpenPrefabs) && m_fFlatOpenSpacing < finest)
			finest = m_fFlatOpenSpacing;
		if (HasValidZonePrefabs(m_aFlatLowPrefabs) && m_fFlatLowSpacing < finest)
			finest = m_fFlatLowSpacing;
		if (HasValidZonePrefabs(m_aGentleSlopePrefabs) && m_fGentleSlopeSpacing < finest)
			finest = m_fGentleSlopeSpacing;
		if (HasValidZonePrefabs(m_aModSlopePrefabs) && m_fModSlopeSpacing < finest)
			finest = m_fModSlopeSpacing;
		if (HasValidZonePrefabs(m_aSteepSlopePrefabs) && m_fSteepSlopeSpacing < finest)
			finest = m_fSteepSlopeSpacing;
		if (HasValidZonePrefabs(m_aWaterEdgePrefabs) && m_fWaterEdgeSpacing < finest)
			finest = m_fWaterEdgeSpacing;

		if (finest >= 9999)
			return 0;

		return finest;
	}

	//----------------------------------------------------------------------------------------------
	// Zone prefab accessors (now using TerrainZonePrefab wrapper arrays)
	//----------------------------------------------------------------------------------------------
	protected ResourceName PickZonePrefab(TerrainZone zone)
	{
		array<ref TerrainZonePrefab> zonePrefabs = GetZonePrefabs(zone);
		if (!zonePrefabs || zonePrefabs.IsEmpty())
			return "";

		// Build list of valid entries
		ref array<ResourceName> valid = new array<ResourceName>();
		foreach (TerrainZonePrefab entry : zonePrefabs)
		{
			if (entry && entry.IsValid())
				valid.Insert(entry.m_sPrefab);
		}

		if (valid.IsEmpty())
			return "";

		return valid[Math.RandomInt(0, valid.Count())];
	}

	protected array<ref TerrainZonePrefab> GetZonePrefabs(TerrainZone zone)
	{
		switch (zone)
		{
			case TerrainZone.FLAT_OPEN: return m_aFlatOpenPrefabs;
			case TerrainZone.FLAT_LOW: return m_aFlatLowPrefabs;
			case TerrainZone.GENTLE_SLOPE: return m_aGentleSlopePrefabs;
			case TerrainZone.MODERATE_SLOPE: return m_aModSlopePrefabs;
			case TerrainZone.STEEP_SLOPE: return m_aSteepSlopePrefabs;
			case TerrainZone.WATER_EDGE: return m_aWaterEdgePrefabs;
		}
		return null;
	}

	protected float GetZoneSpacing(TerrainZone zone)
	{
		switch (zone)
		{
			case TerrainZone.FLAT_OPEN: return m_fFlatOpenSpacing;
			case TerrainZone.FLAT_LOW: return m_fFlatLowSpacing;
			case TerrainZone.GENTLE_SLOPE: return m_fGentleSlopeSpacing;
			case TerrainZone.MODERATE_SLOPE: return m_fModSlopeSpacing;
			case TerrainZone.STEEP_SLOPE: return m_fSteepSlopeSpacing;
			case TerrainZone.WATER_EDGE: return m_fWaterEdgeSpacing;
		}
		return 10;
	}

	protected float GetZoneDensity(TerrainZone zone)
	{
		switch (zone)
		{
			case TerrainZone.FLAT_OPEN: return m_fFlatOpenDensity;
			case TerrainZone.FLAT_LOW: return m_fFlatLowDensity;
			case TerrainZone.GENTLE_SLOPE: return m_fGentleSlopeDensity;
			case TerrainZone.MODERATE_SLOPE: return m_fModSlopeDensity;
			case TerrainZone.STEEP_SLOPE: return m_fSteepSlopeDensity;
			case TerrainZone.WATER_EDGE: return m_fWaterEdgeDensity;
		}
		return 0;
	}

	//----------------------------------------------------------------------------------------------
	protected bool HasValidZonePrefabs(array<ref TerrainZonePrefab> prefabs)
	{
		if (!prefabs || prefabs.IsEmpty())
			return false;
		foreach (TerrainZonePrefab entry : prefabs)
		{
			if (entry && entry.IsValid())
				return true;
		}
		return false;
	}

	//----------------------------------------------------------------------------------------------
	protected bool HasAnyPrefabs()
	{
		if (HasValidZonePrefabs(m_aFlatOpenPrefabs)) return true;
		if (HasValidZonePrefabs(m_aFlatLowPrefabs)) return true;
		if (HasValidZonePrefabs(m_aGentleSlopePrefabs)) return true;
		if (HasValidZonePrefabs(m_aModSlopePrefabs)) return true;
		if (HasValidZonePrefabs(m_aSteepSlopePrefabs)) return true;
		if (HasValidZonePrefabs(m_aWaterEdgePrefabs)) return true;
		return false;
	}

	//==============================================================================================
	// COLLISION DETECTION
	//==============================================================================================
	protected bool HasExistingEntity(vector pos, float radius)
	{
		m_bCollisionDetected = false;
		vector searchCenter = Vector(pos[0], m_World.GetSurfaceY(pos[0], pos[2]), pos[2]);
		m_World.QueryEntitiesBySphere(searchCenter, radius, OnCollisionQuery, null, EQueryEntitiesFlags.ALL);
		return m_bCollisionDetected;
	}

	// Callback for collision query — returns false to stop on first hit
	protected bool OnCollisionQuery(IEntity ent)
	{
		m_bCollisionDetected = true;
		return false;
	}

	//==============================================================================================
	// ENTITY SPAWNING
	//==============================================================================================
	protected bool SpawnEntity(string resourcePath, vector pos, float yawDeg, float scale, bool alignToSlope, float heightOffset)
	{
		// Compute final spawn position with terrain height + offset
		float terrainY = m_API.GetTerrainSurfaceY(pos[0], pos[2]);
		vector spawnPos = Vector(pos[0], terrainY + heightOffset, pos[2]);

		IEntitySource src = TerrainUtils.SpawnEntity(m_API, resourcePath, spawnPos, yawDeg, scale, alignToSlope);

		if (!src)
			return false;

		m_aCreatedSources.Insert(src);
		return true;
	}

	//==============================================================================================
	// CENTER POSITION
	//==============================================================================================
	protected bool GetCenterPosition(out vector centerPos)
	{
		if (m_bUseSelection)
		{
			IEntity selection = m_API.SourceToEntity(m_API.GetSelectedEntity(0));
			if (selection)
			{
				centerPos = selection.GetOrigin();
				Log(string.Format("Center: selected entity at (%1, %2, %3)", centerPos[0], centerPos[1], centerPos[2]));
				m_API.ClearEntitySelection();
				return true;
			}
			Log("'Use Selection' checked but nothing selected. Falling back to camera.", LogLevel.WARNING);
		}

		vector camMat[4];
		m_World.GetCurrentCamera(camMat);
		centerPos = camMat[3];
		centerPos[1] = m_API.GetTerrainSurfaceY(centerPos[0], centerPos[2]);
		Log(string.Format("Center: camera at (%1, %2, %3)", centerPos[0], centerPos[1], centerPos[2]));
		return true;
	}

	//==============================================================================================
	// REPORTING
	//==============================================================================================
	protected void PrintAnalysisReport(vector center)
	{
		int total = m_iZoneFlatOpen + m_iZoneFlatLow + m_iZoneGentle + m_iZoneMod + m_iZoneSteep + m_iZoneWaterEdge;
		if (total == 0) total = 1;

		Print("=== Terrain Analysis Report ===");
		Print(string.Format("  Center: (%1, %2, %3)  Radius: %4m", center[0], center[1], center[2], m_fRadius));
		Print(string.Format("  Flat Open (meadow):    %1 samples (%2 pct)", m_iZoneFlatOpen, (m_iZoneFlatOpen * 100) / total));
		Print(string.Format("  Flat Low (lowland):    %1 samples (%2 pct)", m_iZoneFlatLow, (m_iZoneFlatLow * 100) / total));
		Print(string.Format("  Gentle Slope (forest): %1 samples (%2 pct)", m_iZoneGentle, (m_iZoneGentle * 100) / total));
		Print(string.Format("  Moderate Slope (rocky):%1 samples (%2 pct)", m_iZoneMod, (m_iZoneMod * 100) / total));
		Print(string.Format("  Steep Slope (cliff):   %1 samples (%2 pct)", m_iZoneSteep, (m_iZoneSteep * 100) / total));
		Print(string.Format("  Water Edge:            %1 samples (%2 pct)", m_iZoneWaterEdge, (m_iZoneWaterEdge * 100) / total));

		// Dominant zone
		string dominant = "flat open";
		int maxZone = m_iZoneFlatOpen;
		if (m_iZoneGentle > maxZone) { maxZone = m_iZoneGentle; dominant = "gentle slopes (forested)"; }
		if (m_iZoneMod > maxZone) { maxZone = m_iZoneMod; dominant = "moderate slopes (rocky)"; }
		if (m_iZoneSteep > maxZone) { maxZone = m_iZoneSteep; dominant = "steep terrain (cliffs)"; }
		if (m_iZoneFlatLow > maxZone) { maxZone = m_iZoneFlatLow; dominant = "low/wetland areas"; }
		if (m_iZoneWaterEdge > maxZone) { maxZone = m_iZoneWaterEdge; dominant = "water edges"; }

		Print(string.Format("  >> Dominant terrain: %1", dominant));
		Print("===============================");
	}

	//==============================================================================================
	// LOGGING
	//==============================================================================================
	protected void Log(string message, LogLevel level = LogLevel.NORMAL)
	{
		int minVerb = 1;
		if (level == LogLevel.VERBOSE)
			minVerb = 2;
		TerrainUtils.Log("TerrainRandomizer", message, m_iVerbosity, minVerb, level);
	}
}

#endif // WORKBENCH
