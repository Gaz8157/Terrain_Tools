//==================================================================================================
// Elevation Band Tool — Populate Terrain by Altitude Bands
//==================================================================================================
// Define altitude bands (shore, lowland, highland, alpine) each with their own prefab list,
// spacing, density, and scale settings. The tool scatters objects across the terrain within
// a radius, placing each band's prefabs only where the terrain altitude falls within that band.
//
// Uses: WorldEditorTool (side-panel with thumbnail prefab pickers via TerrainZonePrefab)
//==================================================================================================

#ifdef WORKBENCH

//----------------------------------------------------------------------------------------------
// Elevation band data class — one band defines an altitude range and its prefab set
//----------------------------------------------------------------------------------------------
[BaseContainerProps(), BaseContainerCustomTitleField("m_sBandName")]
class ElevationBand
{
	//==============================================================================================
	// BAND DEFINITION
	//==============================================================================================
	[Attribute("Band", UIWidgets.EditBox, desc: "Display name for this band", category: "Band")]
	string m_sBandName;

	[Attribute("0", UIWidgets.Slider, desc: "Minimum altitude (meters)", params: "-500 5000 1", category: "Band")]
	float m_fAltMin;

	[Attribute("100", UIWidgets.Slider, desc: "Maximum altitude (meters)", params: "-500 5000 1", category: "Band")]
	float m_fAltMax;

	[Attribute("", UIWidgets.Object, desc: "Prefabs for this band", category: "Band")]
	ref array<ref TerrainZonePrefab> m_aPrefabs;

	//==============================================================================================
	// SPACING
	//==============================================================================================
	[Attribute("5", UIWidgets.Slider, desc: "Base grid spacing between objects (meters)", params: "1 100 1", category: "Spacing")]
	float m_fSpacing;

	[Attribute("0.5", UIWidgets.Slider, desc: "Probability of placing at each candidate point (0 = empty, 1 = packed)", params: "0 1 0.05", category: "Spacing")]
	float m_fDensity;

	//==============================================================================================
	// OBJECT
	//==============================================================================================
	[Attribute("false", UIWidgets.CheckBox, desc: "Tilt objects to match terrain slope", category: "Object")]
	bool m_bAlignToSlope;

	[Attribute("0.8", UIWidgets.Slider, desc: "Smallest random scale", params: "0.1 5.0 0.05", category: "Object")]
	float m_fScaleMin;

	[Attribute("1.2", UIWidgets.Slider, desc: "Largest random scale", params: "0.1 5.0 0.05", category: "Object")]
	float m_fScaleMax;

	//==============================================================================================
	// METHODS
	//==============================================================================================

	// Returns true if at least one prefab entry has a non-empty resource path
	bool HasValidPrefabs()
	{
		if (!m_aPrefabs || m_aPrefabs.IsEmpty())
			return false;

		foreach (TerrainZonePrefab entry : m_aPrefabs)
		{
			if (entry && entry.IsValid())
				return true;
		}

		return false;
	}

	// Pick a random valid prefab from this band's prefab list
	ResourceName PickRandomPrefab()
	{
		if (!m_aPrefabs || m_aPrefabs.IsEmpty())
			return "";

		// Collect valid entries
		ref array<ResourceName> valid = new array<ResourceName>();
		foreach (TerrainZonePrefab entry : m_aPrefabs)
		{
			if (entry && entry.IsValid())
				valid.Insert(entry.m_sPrefab);
		}

		if (valid.IsEmpty())
			return "";

		return valid[Math.RandomInt(0, valid.Count())];
	}
}

//----------------------------------------------------------------------------------------------
// Main Tool
//----------------------------------------------------------------------------------------------
[WorkbenchToolAttribute(
	name: "Elevation Band",
	description: "Populate terrain by altitude bands.\n" +
		"Define bands (shore, lowland, highland, alpine) with prefabs.\n" +
		"Ctrl+Z to undo.",
	wbModules: { "WorldEditor" },
	awesomeFontCode: 0xF6FC)]
class ElevationBandTool : WorldEditorTool
{
	//==============================================================================================
	// AREA
	//==============================================================================================
	[Attribute("100", UIWidgets.Slider, desc: "How far out to fill (meters from center)", params: "10 5000 10", category: "Area")]
	protected float m_fRadius;

	[Attribute("true", UIWidgets.CheckBox, desc: "Center on selected entity (off = center on camera)", category: "Area")]
	protected bool m_bUseSelection;

	//==============================================================================================
	// BANDS
	//==============================================================================================
	[Attribute("", UIWidgets.Object, desc: "Altitude bands with prefab lists", category: "Bands")]
	protected ref array<ref ElevationBand> m_aBands;

	//==============================================================================================
	// SETTINGS
	//==============================================================================================
	[Attribute("5000", UIWidgets.Slider, desc: "Stop after this many objects (0 = no limit)", params: "0 50000 100", category: "Settings")]
	protected int m_iMaxObjects;

	[Attribute("0.05", UIWidgets.Slider, desc: "Clump size (smaller = bigger natural patches)", params: "0.005 0.3 0.005", category: "Settings")]
	protected float m_fNoiseScale;

	[Attribute("0.3", UIWidgets.Slider, desc: "How patchy the placement is (0 = even, 1 = very clumpy)", params: "0 1 0.05", category: "Settings")]
	protected float m_fNoiseInfluence;

	[Attribute("1", UIWidgets.ComboBox, desc: "Console log detail",
		enums: { ParamEnum("Silent", "0"), ParamEnum("Normal", "1"), ParamEnum("Verbose", "2") },
		category: "Settings")]
	protected int m_iVerbosity;

	//==============================================================================================
	// INTERNAL STATE
	//==============================================================================================
	protected BaseWorld m_World;
	protected ref array<IEntitySource> m_aCreatedSources;
	protected int m_iNoiseSeed;

	//==============================================================================================
	// TOOL LIFECYCLE
	//==============================================================================================
	override void OnActivate()
	{
		m_aCreatedSources = new array<IEntitySource>();

		if (m_API)
			m_World = m_API.GetWorld();

		Log("Elevation Band activated. Define bands, add prefabs, then click Generate.");
	}

	override void OnDeActivate()
	{
		// Nothing to clean up
	}

	//==============================================================================================
	// ENTRY POINTS (Buttons in panel)
	//==============================================================================================
	[ButtonAttribute("Generate by Elevation")]
	void RunGeneration()
	{
		PerformGeneration();
	}

	[ButtonAttribute("Load Default Bands")]
	void LoadDefaults()
	{
		m_aBands = new array<ref ElevationBand>();

		// Shore: 0-5m, spacing 3, density 0.7
		ElevationBand shore = new ElevationBand();
		shore.m_sBandName = "Shore";
		shore.m_fAltMin = 0;
		shore.m_fAltMax = 5;
		shore.m_fSpacing = 3;
		shore.m_fDensity = 0.7;
		m_aBands.Insert(shore);

		// Lowland: 5-50m, spacing 8, density 0.6
		ElevationBand lowland = new ElevationBand();
		lowland.m_sBandName = "Lowland";
		lowland.m_fAltMin = 5;
		lowland.m_fAltMax = 50;
		lowland.m_fSpacing = 8;
		lowland.m_fDensity = 0.6;
		m_aBands.Insert(lowland);

		// Midland: 50-200m, spacing 6, density 0.8
		ElevationBand midland = new ElevationBand();
		midland.m_sBandName = "Midland";
		midland.m_fAltMin = 50;
		midland.m_fAltMax = 200;
		midland.m_fSpacing = 6;
		midland.m_fDensity = 0.8;
		m_aBands.Insert(midland);

		// Highland: 200-500m, spacing 10, density 0.5
		ElevationBand highland = new ElevationBand();
		highland.m_sBandName = "Highland";
		highland.m_fAltMin = 200;
		highland.m_fAltMax = 500;
		highland.m_fSpacing = 10;
		highland.m_fDensity = 0.5;
		m_aBands.Insert(highland);

		// Alpine: 500-5000m, spacing 15, density 0.3
		ElevationBand alpine = new ElevationBand();
		alpine.m_sBandName = "Alpine";
		alpine.m_fAltMin = 500;
		alpine.m_fAltMax = 5000;
		alpine.m_fSpacing = 15;
		alpine.m_fDensity = 0.3;
		m_aBands.Insert(alpine);

		Log("Loaded 5 default bands. Add prefabs to each band.");
	}

	//==============================================================================================
	// MAIN LOGIC
	//==============================================================================================
	protected void PerformGeneration()
	{
		Log("=== Elevation Band: Starting Generation ===");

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

		// Get center position
		vector centerPos;
		if (!GetCenterPosition(centerPos))
			return;

		// Validate at least one band has valid prefabs
		if (!HasAnyValidBands())
		{
			Log("No bands have valid prefabs! Add prefabs to at least one elevation band.", LogLevel.ERROR);
			return;
		}

		// Find finest spacing from bands with valid prefabs
		float gridStep = GetFinestSpacing();
		if (gridStep <= 0)
		{
			Log("Could not determine grid spacing!", LogLevel.ERROR);
			return;
		}

		// Init generation state
		m_iNoiseSeed = Math.RandomInt(0, 99999);
		m_aCreatedSources = new array<IEntitySource>();

		LogVerbose(string.Format("Grid step: %1m, radius: %2m", gridStep, m_fRadius));

		// Begin undo action
		bool manageAction = m_API.BeginEntityAction("Elevation Band Generate");

		// Generation loop
		int totalSpawned = 0;
		int totalSkippedWater = 0;
		int totalSkippedNoBand = 0;
		int totalSkippedSpacing = 0;
		int totalSkippedDensity = 0;
		int totalSkippedNoise = 0;
		int totalCandidates = 0;
		bool hitMax = false;

		for (float gx = centerPos[0] - m_fRadius; gx <= centerPos[0] + m_fRadius && !hitMax; gx += gridStep)
		{
			for (float gz = centerPos[2] - m_fRadius; gz <= centerPos[2] + m_fRadius && !hitMax; gz += gridStep)
			{
				// Max objects cap
				if (m_iMaxObjects > 0 && totalSpawned >= m_iMaxObjects)
				{
					Log(string.Format("Hit max objects limit (%1).", m_iMaxObjects));
					hitMax = true;
					break;
				}

				// Jitter for natural look
				float jx = gx + Math.RandomFloat(-gridStep * 0.4, gridStep * 0.4);
				float jz = gz + Math.RandomFloat(-gridStep * 0.4, gridStep * 0.4);

				// Circle boundary check
				float dx = jx - centerPos[0];
				float dz = jz - centerPos[2];
				if (dx * dx + dz * dz > m_fRadius * m_fRadius)
					continue;

				// Water check
				if (!TerrainUtils.IsAboveWater(m_World, jx, jz))
				{
					totalSkippedWater++;
					continue;
				}

				totalCandidates++;

				// Get altitude at this point
				float altitude = m_API.GetTerrainSurfaceY(jx, jz);

				// Find matching band (first match wins)
				ElevationBand matchedBand = null;
				for (int b = 0; b < m_aBands.Count(); b++)
				{
					ElevationBand band = m_aBands[b];
					if (!band)
						continue;
					if (altitude >= band.m_fAltMin && altitude <= band.m_fAltMax && band.HasValidPrefabs())
					{
						matchedBand = band;
						break;
					}
				}

				// No matching band for this altitude
				if (!matchedBand)
				{
					totalSkippedNoBand++;
					continue;
				}

				// Spacing probability — if band wants wider spacing than grid, skip proportionally
				if (matchedBand.m_fSpacing > gridStep)
				{
					float ratio = (gridStep * gridStep) / (matchedBand.m_fSpacing * matchedBand.m_fSpacing);
					if (Math.RandomFloat(0, 1) > ratio)
					{
						totalSkippedSpacing++;
						continue;
					}
				}

				// Density check
				if (Math.RandomFloat(0, 1) > matchedBand.m_fDensity)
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

				// Pick prefab from band
				ResourceName chosenPrefab = matchedBand.PickRandomPrefab();
				if (chosenPrefab == "")
					continue;

				// Scale
				float scale = TerrainUtils.GetRandomScale(matchedBand.m_fScaleMin, matchedBand.m_fScaleMax);

				// Random yaw
				float yaw = Math.RandomFloat(0, 360);

				// Compute spawn position with terrain height
				float terrainY = m_API.GetTerrainSurfaceY(jx, jz);
				vector spawnPos = Vector(jx, terrainY, jz);

				// Spawn entity
				IEntitySource src = TerrainUtils.SpawnEntity(m_API, chosenPrefab, spawnPos, yaw, scale, matchedBand.m_bAlignToSlope);
				if (src)
				{
					m_aCreatedSources.Insert(src);
					totalSpawned++;
				}
			}
		}

		// End undo action
		if (manageAction)
			m_API.EndEntityAction();

		// Select all created entities
		if (m_aCreatedSources.Count() > 0)
		{
			m_API.ClearEntitySelection();
			foreach (IEntitySource src : m_aCreatedSources)
			{
				if (src)
					m_API.AddToEntitySelection(src);
			}
		}

		// Log results
		Log(string.Format("=== Complete! Placed %1 objects by elevation ===", totalSpawned));
		LogVerbose(string.Format("Candidates: %1, Skipped — water: %2, no band: %3, spacing: %4, density: %5, noise: %6",
			totalCandidates, totalSkippedWater, totalSkippedNoBand, totalSkippedSpacing, totalSkippedDensity, totalSkippedNoise));
	}

	//==============================================================================================
	// HELPER: Check if any band has valid prefabs
	//==============================================================================================
	protected bool HasAnyValidBands()
	{
		if (!m_aBands || m_aBands.IsEmpty())
			return false;

		foreach (ElevationBand band : m_aBands)
		{
			if (band && band.HasValidPrefabs())
				return true;
		}

		return false;
	}

	//==============================================================================================
	// HELPER: Get finest spacing from all bands that have valid prefabs
	//==============================================================================================
	protected float GetFinestSpacing()
	{
		float finest = 9999;

		foreach (ElevationBand band : m_aBands)
		{
			if (band && band.HasValidPrefabs() && band.m_fSpacing < finest)
				finest = band.m_fSpacing;
		}

		if (finest >= 9999)
			return 0;

		return finest;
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
				LogVerbose(string.Format("Center: selected entity at (%1, %2, %3)", centerPos[0], centerPos[1], centerPos[2]));
				m_API.ClearEntitySelection();
				return true;
			}
			Log("No selection found — falling back to camera.", LogLevel.WARNING);
		}

		vector camMat[4];
		m_World.GetCurrentCamera(camMat);
		centerPos = camMat[3];
		centerPos[1] = m_API.GetTerrainSurfaceY(centerPos[0], centerPos[2]);
		LogVerbose(string.Format("Center: camera at (%1, %2, %3)", centerPos[0], centerPos[1], centerPos[2]));
		return true;
	}

	//==============================================================================================
	// LOGGING
	//==============================================================================================
	protected void Log(string message, LogLevel level = LogLevel.NORMAL)
	{
		int minVerb = 1;
		if (level == LogLevel.VERBOSE)
			minVerb = 2;
		TerrainUtils.Log("ElevationBand", message, m_iVerbosity, minVerb, level);
	}

	protected void LogVerbose(string message)
	{
		TerrainUtils.Log("ElevationBand", message, m_iVerbosity, 2);
	}
}

#endif // WORKBENCH
