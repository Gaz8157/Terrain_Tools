//==================================================================================================
// Advanced Auto-Decorator Tool v3.0
//==================================================================================================
// Professional terrain decoration tool for Arma Reforger World Editor
//
// Features:
//   - Weighted prefab palette with per-item scale, spacing, slope, alignment
//   - Poisson disk distribution for natural placement
//   - Slope & altitude filtering
//   - Circle, Rectangle, and Selection Box area modes
//   - Density falloff curves (Uniform, Center Dense, Edge Dense, Gaussian)
//   - Terrain-aligned rotation for rocks/ground clutter
//   - Existing entity collision avoidance
//   - Undo batching for large generations
//   - Preset save/load with full settings persistence
//
// Uses: WorldEditorTool (side-panel with thumbnail prefab pickers)
//==================================================================================================

#ifdef WORKBENCH

[WorkbenchToolAttribute(
	name: "Auto-Decorator",
	description: "Scatter prefabs across an area with natural spacing.\n" +
		"Supports weighted palettes, slope filtering, and presets.\n" +
		"Ctrl+Z to undo.",
	wbModules: { "WorldEditor" },
	awesomeFontCode: 0xF1BB)]
class AutoDecoratorPlugin : WorldEditorTool
{
	//==============================================================================================
	// CONSTANTS
	//==============================================================================================
	private static const float MIN_TERRAIN_CHECK_HEIGHT = 0.1;
	private static const int POISSON_ATTEMPTS = 30;

	//==============================================================================================
	// 0. QUICK PRESETS (legacy built-in prefab slots)
	//==============================================================================================
	[Attribute("", UIWidgets.ResourcePickerThumbnail, desc: "Tree prefab used by the Forest quick preset", params: "et", category: "Quick Presets")]
	protected ResourceName m_ForestMedium;

	[Attribute("", UIWidgets.ResourcePickerThumbnail, desc: "Small tree/bush used by the Forest quick preset", params: "et", category: "Quick Presets")]
	protected ResourceName m_ForestSmall;

	[Attribute("", UIWidgets.ResourcePickerThumbnail, desc: "Rock prefab used by the Rocks quick preset", params: "et", category: "Quick Presets")]
	protected ResourceName m_RockBoulder;

	[Attribute("", UIWidgets.ResourcePickerThumbnail, desc: "Building prefab used by the Village quick preset", params: "et", category: "Quick Presets")]
	protected ResourceName m_VillageBuilding;

	//==============================================================================================
	// GENERAL
	//==============================================================================================
	[Attribute("0", UIWidgets.ComboBox, desc: "Pick a quick preset or use Palette for full control over each prefab",
		enums: { ParamEnum("Forest (Generic)", "0"), ParamEnum("Rocks (Cliffs)", "1"), ParamEnum("Village (Flat)", "2"), ParamEnum("Custom List", "3"), ParamEnum("Palette (Advanced)", "4") },
		category: "General")]
	protected int m_iPreset;

	[Attribute("-1", UIWidgets.Slider, desc: "Stop after this many objects (-1 = no limit)", params: "-1 5000 1", category: "General")]
	protected int m_iMaxCount;

	[Attribute("true", UIWidgets.CheckBox, desc: "Center on selected entity (off = center on camera)", category: "General")]
	protected bool m_bUseSelection;

	[Attribute("1", UIWidgets.ComboBox, desc: "How much info to print in the console",
		enums: { ParamEnum("Silent", "0"), ParamEnum("Normal", "1"), ParamEnum("Verbose", "2") },
		category: "General")]
	protected int m_iVerbosity;

	//==============================================================================================
	// AREA
	//==============================================================================================
	[Attribute("0", UIWidgets.ComboBox, desc: "Shape of the area to fill",
		enums: { ParamEnum("Circle", "0"), ParamEnum("Rectangle", "1"), ParamEnum("Selection Box", "2") },
		category: "Area")]
	protected int m_iAreaMode;

	[Attribute("50.0", UIWidgets.Slider, desc: "Circle radius in meters", params: "5 5000 1", category: "Area")]
	protected float m_fRadius;

	[Attribute("100.0", UIWidgets.Slider, desc: "Rectangle width in meters (X axis)", params: "5 5000 1", category: "Area")]
	protected float m_fRectWidth;

	[Attribute("100.0", UIWidgets.Slider, desc: "Rectangle length in meters (Z axis)", params: "5 5000 1", category: "Area")]
	protected float m_fRectLength;

	//==============================================================================================
	// SPACING
	//==============================================================================================
	[Attribute("5.0", UIWidgets.Slider, desc: "Min gap between objects in meters (lower = denser)", params: "1 200 1", category: "Spacing")]
	protected float m_fMinDistance;

	[Attribute("true", UIWidgets.CheckBox, desc: "Place objects on the ground", category: "Spacing")]
	protected bool m_bGroundSnap;

	[Attribute("false", UIWidgets.CheckBox, desc: "Use camera height instead of terrain height", category: "Spacing")]
	protected bool m_bUseCameraHeight;

	[Attribute("-1.0", UIWidgets.Slider, desc: "Push objects up or down (negative = sink into ground)", params: "-10 10 0.1", category: "Spacing")]
	protected float m_fHeightOffset;

	[Attribute("true", UIWidgets.CheckBox, desc: "Auto-fix floating objects based on their scale", category: "Spacing")]
	protected bool m_bAutoAdjustHeight;

	[Attribute("false", UIWidgets.CheckBox, desc: "Skip spots where something already exists", category: "Spacing")]
	protected bool m_bAvoidExisting;

	//==============================================================================================
	// TERRAIN FILTER
	//==============================================================================================
	[Attribute("0", UIWidgets.Slider, desc: "Only place on slopes steeper than this (0 = flat)", params: "0 90 1", category: "Terrain Filter")]
	protected float m_fSlopeMin;

	[Attribute("45", UIWidgets.Slider, desc: "Only place on slopes gentler than this (90 = cliff)", params: "0 90 1", category: "Terrain Filter")]
	protected float m_fSlopeMax;

	[Attribute("-500", UIWidgets.Slider, desc: "Only place above this altitude", params: "-500 5000 1", category: "Terrain Filter")]
	protected float m_fAltitudeMin;

	[Attribute("5000", UIWidgets.Slider, desc: "Only place below this altitude", params: "-500 5000 1", category: "Terrain Filter")]
	protected float m_fAltitudeMax;

	//==============================================================================================
	// DENSITY
	//==============================================================================================
	[Attribute("0", UIWidgets.ComboBox, desc: "Where objects cluster within the area",
		enums: { ParamEnum("Uniform (even spread)", "0"), ParamEnum("Dense in Center", "1"), ParamEnum("Dense at Edges", "2"), ParamEnum("Gaussian (natural fade)", "3") },
		category: "Density")]
	protected int m_iFalloffMode;

	//==============================================================================================
	// SCALE
	//==============================================================================================
	[Attribute("0.8", UIWidgets.Slider, desc: "Smallest random scale", params: "0.1 5.0 0.05", category: "Scale")]
	protected float m_fScaleMin;

	[Attribute("1.2", UIWidgets.Slider, desc: "Largest random scale", params: "0.1 5.0 0.05", category: "Scale")]
	protected float m_fScaleMax;

	//==============================================================================================
	// CUSTOM LIST
	//==============================================================================================
	[Attribute("", UIWidgets.Object, desc: "Prefabs to scatter (used in Custom List mode)", category: "Custom List")]
	protected ref array<ref AutoDecoratorCustomPrefab> m_aCustomPrefabs = {};

	//==============================================================================================
	// PALETTE
	//==============================================================================================
	[Attribute("", UIWidgets.Object, desc: "Advanced palette — each prefab gets its own weight, scale, spacing, and slope rules", category: "Palette")]
	protected ref array<ref AutoDecoratorPaletteEntry> m_aPalette = {};

	//==============================================================================================
	// ADVANCED
	//==============================================================================================
	[Attribute("0", UIWidgets.Slider, desc: "Split undo into chunks of N objects (0 = one big undo step)", params: "0 500 50", category: "Advanced")]
	protected int m_iBatchSize;

	//==============================================================================================
	// PRESETS
	//==============================================================================================
	[Attribute("", UIWidgets.EditBox, desc: "Type a name, then click Save Preset", category: "Presets")]
	protected string m_sNewPresetName;

	[Attribute("0", UIWidgets.EditBox, desc: "Preset number to load or delete (click List Presets to see numbers)", category: "Presets")]
	protected int m_iSelectedUserPreset;

	//==============================================================================================
	// INTERNAL STATE
	//==============================================================================================
	protected ref array<string> m_aActivePrefabs = {};
	protected BaseWorld m_World;
	protected ref array<ref AutoDecoratorPreset> m_aUserPresets = {};
	protected string m_sPresetsFilePath;
	protected bool m_bCollisionDetected;

	// Reusable arrays for SpawnFromPalette (avoids per-point allocation)
	protected ref array<int> m_aEligibleIndices = new array<int>();
	protected ref array<float> m_aEligibleWeights = new array<float>();

	// Cached selection bounds (fixes double-read bug where ClearEntitySelection
	// in GetCenterPosition caused GetEffectiveAreaDimensions to get empty bounds)
	protected bool m_bHasCachedBounds;
	protected vector m_vCachedMins;
	protected vector m_vCachedMaxs;

	//==============================================================================================
	// TOOL LIFECYCLE
	//==============================================================================================
	override void OnActivate()
	{
		if (m_API)
			m_World = m_API.GetWorld();

		m_aUserPresets = {};
		LoadPresetsFromFile();

		LogMessage("Auto-Decorator activated. Set your prefabs, area, and click Generate.");
	}

	override void OnDeActivate()
	{
		// Nothing to clean up
	}

	//==============================================================================================
	// ENTRY POINTS (Buttons in panel)
	//==============================================================================================
	[ButtonAttribute("Generate Decoration")]
	void RunGeneratorButton()
	{
		PerformGeneration();
	}

	//==============================================================================================
	// PRESET MANAGEMENT BUTTONS
	//==============================================================================================
	[ButtonAttribute("Save Preset")]
	void SaveCurrentAsPreset()
	{
		if (m_sNewPresetName == "")
		{
			LogMessage("Please enter a preset name first!", LogLevel.WARNING);
			return;
		}

		AutoDecoratorPreset preset = new AutoDecoratorPreset();
		preset.Name = m_sNewPresetName;
		preset.Radius = m_fRadius;
		preset.MinDistance = m_fMinDistance;
		preset.AreaMode = m_iAreaMode;
		preset.RectWidth = m_fRectWidth;
		preset.RectLength = m_fRectLength;
		preset.SlopeMin = m_fSlopeMin;
		preset.SlopeMax = m_fSlopeMax;
		preset.AltitudeMin = m_fAltitudeMin;
		preset.AltitudeMax = m_fAltitudeMax;
		preset.ScaleMin = m_fScaleMin;
		preset.ScaleMax = m_fScaleMax;
		preset.HeightOffset = m_fHeightOffset;
		preset.AutoAdjustHeight = m_bAutoAdjustHeight;
		preset.GroundSnap = m_bGroundSnap;
		preset.FalloffMode = m_iFalloffMode;
		preset.MaxCount = m_iMaxCount;
		preset.BatchSize = m_iBatchSize;

		// Save palette entries
		if (m_aPalette)
		{
			foreach (AutoDecoratorPaletteEntry palEntry : m_aPalette)
			{
				if (!palEntry || !palEntry.IsValid()) continue;
				AutoDecoratorPresetPaletteEntry presetEntry = new AutoDecoratorPresetPaletteEntry();
				presetEntry.Prefab = palEntry.m_sPrefab;
				presetEntry.Weight = palEntry.m_fWeight;
				presetEntry.ScaleMin = palEntry.m_fScaleMin;
				presetEntry.ScaleMax = palEntry.m_fScaleMax;
				presetEntry.MinDistOverride = palEntry.m_fMinDistanceOverride;
				presetEntry.HeightOffset = palEntry.m_fHeightOffset;
				presetEntry.AlignToSlope = palEntry.m_bAlignToSlope;
				presetEntry.SlopeMin = palEntry.m_fSlopeMin;
				presetEntry.SlopeMax = palEntry.m_fSlopeMax;
				preset.PaletteEntries.Insert(presetEntry);
			}
		}

		m_aUserPresets.Insert(preset);
		SavePresetsToFile();

		int paletteCount = preset.PaletteEntries.Count();
		LogMessage(string.Format("Saved preset '%1' (palette: %2 entries).", preset.Name, paletteCount));
		m_sNewPresetName = "";
	}

	[ButtonAttribute("Load Preset")]
	void LoadPresetButton()
	{
		if (m_iSelectedUserPreset < 0 || m_iSelectedUserPreset >= m_aUserPresets.Count())
		{
			LogMessage("Invalid preset index! Use 'List Presets' to see available indices.", LogLevel.WARNING);
			return;
		}

		AutoDecoratorPreset preset = m_aUserPresets[m_iSelectedUserPreset];
		LoadPreset(preset);
		LogMessage(string.Format("Loaded preset '%1'.", preset.Name));
	}

	[ButtonAttribute("Delete Preset")]
	void DeletePresetButton()
	{
		if (m_iSelectedUserPreset < 0 || m_iSelectedUserPreset >= m_aUserPresets.Count())
		{
			LogMessage("Invalid preset index! Use 'List Presets' to see available indices.", LogLevel.WARNING);
			return;
		}

		string name = m_aUserPresets[m_iSelectedUserPreset].Name;
		m_aUserPresets.Remove(m_iSelectedUserPreset);
		SavePresetsToFile();
		m_iSelectedUserPreset = 0;

		LogMessage(string.Format("Deleted preset '%1'.", name));
	}

	[ButtonAttribute("List Presets")]
	void ListPresetsButton()
	{
		Print("=== User Presets ===");
		for (int i = 0; i < m_aUserPresets.Count(); i++)
		{
			AutoDecoratorPreset preset = m_aUserPresets[i];
			Print(string.Format("[%1] %2 (palette: %3 entries)", i, preset.Name, preset.PaletteEntries.Count()));
		}
		Print("===================");
	}

	//==============================================================================================
	// MAIN GENERATION LOGIC
	//==============================================================================================
	protected void PerformGeneration()
	{
		// Reset cached selection bounds from previous run
		m_bHasCachedBounds = false;

		LogMessage("=== Auto-Decorator v3.0: Starting Generation ===", LogLevel.NORMAL, true);

		if (!m_API)
		{
			LogMessage("No API available!", LogLevel.ERROR);
			return;
		}

		if (!m_World)
			m_World = m_API.GetWorld();

		if (!m_World)
		{
			LogMessage("Failed to get BaseWorld!", LogLevel.ERROR);
			return;
		}

		// Prepare configuration
		if (!PrepareConfiguration())
			return;

		// Validate configuration
		if (!ValidateConfiguration())
			return;

		// Get center position and area bounds
		vector centerPos;
		if (!GetCenterPosition(centerPos))
			return;

		// Determine effective area dimensions for Poisson sampling
		float effectiveRadius;
		float halfWidth, halfLength;
		GetEffectiveAreaDimensions(centerPos, effectiveRadius, halfWidth, halfLength);

		// Generate spawn points
		LogMessage(string.Format("Generating points (Mode: %1, MinDist: %2m)...",
			GetAreaModeName(), m_fMinDistance), LogLevel.VERBOSE);

		array<vector> points;
		if (m_iAreaMode == 0) // Circle
			points = GeneratePoissonPointsCircle(centerPos, effectiveRadius, m_fMinDistance);
		else // Rectangle or Selection Box
			points = GeneratePoissonPointsRect(centerPos, halfWidth, halfLength, m_fMinDistance);

		LogMessage(string.Format("Generated %1 candidate points.", points.Count()), LogLevel.VERBOSE);

		// Apply density falloff
		if (m_iFalloffMode != 0)
		{
			int beforeCount = points.Count();
			points = ApplyDensityFalloff(points, centerPos, effectiveRadius, halfWidth, halfLength);
			LogMessage(string.Format("Density falloff: %1 -> %2 points (%3 mode).",
				beforeCount, points.Count(), GetFalloffModeName()), LogLevel.VERBOSE);
		}

		// Spawn entities
		int successCount = SpawnEntities(points, centerPos);

		// Final report
		string report = string.Format("=== Complete. Placed: %1 objects ===", successCount);
		if (m_iMaxCount != -1 && successCount >= m_iMaxCount)
			report += string.Format("\nReached Max Count limit (%1).", m_iMaxCount);

		LogMessage(report, LogLevel.NORMAL, true);
	}

	//==============================================================================================
	// CONFIGURATION
	//==============================================================================================
	protected bool PrepareConfiguration()
	{
		m_aActivePrefabs.Clear();

		// For Palette mode, we don't use m_aActivePrefabs — spawning uses palette directly
		if (m_iPreset == 4)
		{
			if (!m_aPalette || m_aPalette.IsEmpty())
			{
				LogMessage("Palette mode selected but no palette entries defined!", LogLevel.ERROR);
				return false;
			}

			// Validate at least one entry has a prefab
			int validCount = 0;
			foreach (AutoDecoratorPaletteEntry entry : m_aPalette)
			{
				if (entry && entry.IsValid())
					validCount++;
			}

			if (validCount == 0)
			{
				LogMessage("Palette has entries but none have prefabs assigned!", LogLevel.ERROR);
				return false;
			}

			LogMessage(string.Format("Palette mode: %1 valid entries.", validCount), LogLevel.VERBOSE);
			return true;
		}

		// Legacy preset modes
		switch (m_iPreset)
		{
			case 0: // Forest
				if (m_ForestMedium) m_aActivePrefabs.Insert(m_ForestMedium);
				if (m_ForestSmall) m_aActivePrefabs.Insert(m_ForestSmall);
				if (m_aActivePrefabs.IsEmpty())
				{
					LogMessage("Forest Preset has no valid prefabs assigned!", LogLevel.ERROR);
					return false;
				}
				break;

			case 1: // Rocks
				if (m_RockBoulder)
					m_aActivePrefabs.Insert(m_RockBoulder);
				else
				{
					LogMessage("Rock Preset missing prefab!", LogLevel.ERROR);
					return false;
				}
				break;

			case 2: // Village
				if (m_VillageBuilding)
					m_aActivePrefabs.Insert(m_VillageBuilding);
				else
				{
					LogMessage("Village Preset missing prefab!", LogLevel.ERROR);
					return false;
				}
				break;

			case 3: // Custom List
				if (m_aCustomPrefabs && !m_aCustomPrefabs.IsEmpty())
				{
					foreach (AutoDecoratorCustomPrefab entry : m_aCustomPrefabs)
					{
						if (entry && entry.IsValid())
							m_aActivePrefabs.Insert(entry.m_sPrefab);
					}

					if (m_aActivePrefabs.IsEmpty())
					{
						LogMessage("Custom List: All prefabs are empty!", LogLevel.ERROR);
						return false;
					}

					LogMessage(string.Format("Custom List loaded %1 prefabs.", m_aActivePrefabs.Count()), LogLevel.VERBOSE);
				}
				else
				{
					LogMessage("Custom List selected but 'Custom Prefabs' list is empty!", LogLevel.ERROR);
					return false;
				}
				break;
		}

		return true;
	}

	protected bool ValidateConfiguration()
	{
		// Check scale range
		if (m_fScaleMin > m_fScaleMax)
		{
			LogMessage("WARNING! Scale Min > Scale Max. Swapping values.", LogLevel.WARNING);
			float temp = m_fScaleMin;
			m_fScaleMin = m_fScaleMax;
			m_fScaleMax = temp;
		}

		// Check slope range
		if (m_fSlopeMin > m_fSlopeMax)
		{
			LogMessage("WARNING! Slope Min > Slope Max. Swapping values.", LogLevel.WARNING);
			float temp = m_fSlopeMin;
			m_fSlopeMin = m_fSlopeMax;
			m_fSlopeMax = temp;
		}

		// Warn about tight constraints
		float areaSize = m_fRadius;
		if (m_iAreaMode == 1)
			areaSize = Math.Max(m_fRectWidth, m_fRectLength) * 0.5;

		if (m_fMinDistance >= areaSize)
		{
			LogMessage(string.Format("WARNING! Min Distance (%1m) >= effective area size (%2m). Very few objects will spawn!",
				m_fMinDistance, areaSize), LogLevel.WARNING);
		}

		return true;
	}

	protected bool GetCenterPosition(out vector centerPos)
	{
		// Selection Box mode: derive center from selected entities
		if (m_iAreaMode == 2)
		{
			vector mins, maxs;
			if (TerrainUtils.GetSelectionBounds(m_API, mins, maxs))
			{
				// Cache bounds so GetEffectiveAreaDimensions can use them after selection is cleared
				m_vCachedMins = mins;
				m_vCachedMaxs = maxs;
				m_bHasCachedBounds = true;

				centerPos = Vector(
					(mins[0] + maxs[0]) * 0.5,
					(mins[1] + maxs[1]) * 0.5,
					(mins[2] + maxs[2]) * 0.5
				);
				LogMessage(string.Format("Selection Box center: (%1, %2, %3)",
					centerPos[0], centerPos[1], centerPos[2]), LogLevel.VERBOSE);
				m_API.ClearEntitySelection();
				return true;
			}
			LogMessage("Selection Box mode requires selected entities! Falling back to Camera.", LogLevel.WARNING);
		}

		// Try to use selected entity as center
		if (m_bUseSelection && m_iAreaMode != 2)
		{
			IEntity selection = m_API.SourceToEntity(m_API.GetSelectedEntity(0));
			if (selection)
			{
				centerPos = selection.GetOrigin();
				LogMessage(string.Format("Using selection center: (%1, %2, %3)",
					centerPos[0], centerPos[1], centerPos[2]), LogLevel.VERBOSE);
				m_API.ClearEntitySelection();
				return true;
			}
			LogMessage("'Use Selection' is checked, but nothing is selected. Falling back to Camera.", LogLevel.WARNING);
		}

		// Use camera position
		vector camMat[4];
		m_World.GetCurrentCamera(camMat);
		vector camPos = camMat[3];

		centerPos = camPos;

		if (m_bUseCameraHeight)
		{
			centerPos[1] = camPos[1];
			LogMessage(string.Format("Using camera height (Y=%1m)", centerPos[1]), LogLevel.VERBOSE);
		}
		else
		{
			centerPos[1] = m_World.GetSurfaceY(camPos[0], camPos[2]);
			LogMessage(string.Format("Using terrain height at camera XZ (Y=%1m)", centerPos[1]), LogLevel.VERBOSE);
		}

		return true;
	}

	protected void GetEffectiveAreaDimensions(vector center, out float radius, out float halfWidth, out float halfLength)
	{
		switch (m_iAreaMode)
		{
			case 0: // Circle
				radius = m_fRadius;
				halfWidth = m_fRadius;
				halfLength = m_fRadius;
				break;

			case 1: // Rectangle
				halfWidth = m_fRectWidth * 0.5;
				halfLength = m_fRectLength * 0.5;
				radius = Math.Sqrt(halfWidth * halfWidth + halfLength * halfLength); // bounding circle
				break;

			case 2: // Selection Box — use cached bounds from GetCenterPosition
			{
				if (m_bHasCachedBounds)
				{
					halfWidth = (m_vCachedMaxs[0] - m_vCachedMins[0]) * 0.5;
					halfLength = (m_vCachedMaxs[2] - m_vCachedMins[2]) * 0.5;
					halfWidth = Math.Max(halfWidth, 5.0);
					halfLength = Math.Max(halfLength, 5.0);
				}
				else
				{
					halfWidth = 50;
					halfLength = 50;
				}
				radius = Math.Sqrt(halfWidth * halfWidth + halfLength * halfLength);
				break;
			}
		}
	}

	//==============================================================================================
	// ENTITY SPAWNING
	//==============================================================================================
	protected int SpawnEntities(array<vector> points, vector center)
	{
		int successCount = 0;
		int waterRejections = 0;
		int slopeRejections = 0;
		int altitudeRejections = 0;
		int collisionRejections = 0;
		int paletteRejections = 0;
		int maxCount = m_iMaxCount;
		bool usePalette = (m_iPreset == 4);

		bool manageAction = m_API.BeginEntityAction("Auto-Decorate Generation");

		int batchCounter = 0;

		foreach (vector point : points)
		{
			if (maxCount != -1 && successCount >= maxCount)
				break;

			// Water check
			if (!TerrainUtils.IsAboveWater(m_World, point[0], point[2]))
			{
				waterRejections++;
				continue;
			}

			// Altitude check
			float altitude = m_API.GetTerrainSurfaceY(point[0], point[2]);
			if (altitude < m_fAltitudeMin || altitude > m_fAltitudeMax)
			{
				altitudeRejections++;
				continue;
			}

			// Slope check (global filter)
			float slope = TerrainUtils.GetSlopeAtPoint(m_API, point[0], point[2]);
			if (slope < m_fSlopeMin || slope > m_fSlopeMax)
			{
				slopeRejections++;
				continue;
			}

			// Collision avoidance
			if (m_bAvoidExisting && HasExistingEntity(point))
			{
				collisionRejections++;
				continue;
			}

			// Spawn based on mode
			bool spawned;
			if (usePalette)
			{
				spawned = SpawnFromPalette(point, slope);
				if (!spawned)
					paletteRejections++;
			}
			else
			{
				spawned = SpawnFromLegacy(point);
			}

			if (spawned)
			{
				successCount++;
				batchCounter++;

				// Undo batching
				if (manageAction && m_iBatchSize > 0 && batchCounter >= m_iBatchSize)
				{
					m_API.EndEntityAction();
					manageAction = m_API.BeginEntityAction("Auto-Decorate Batch");
					batchCounter = 0;
				}
			}

			// Progress logging
			if (m_iVerbosity >= 2 && successCount > 0 && successCount % 100 == 0)
				LogMessage(string.Format("Progress: %1 objects placed...", successCount), LogLevel.VERBOSE);
		}

		if (manageAction)
			m_API.EndEntityAction();

		// Report rejections
		if (waterRejections > 0)
			LogMessage(string.Format("Rejected: %1 (water)", waterRejections), LogLevel.VERBOSE);
		if (slopeRejections > 0)
			LogMessage(string.Format("Rejected: %1 (slope outside %2-%3 deg)", slopeRejections, m_fSlopeMin, m_fSlopeMax), LogLevel.VERBOSE);
		if (altitudeRejections > 0)
			LogMessage(string.Format("Rejected: %1 (altitude outside %2-%3m)", altitudeRejections, m_fAltitudeMin, m_fAltitudeMax), LogLevel.VERBOSE);
		if (collisionRejections > 0)
			LogMessage(string.Format("Rejected: %1 (existing entity collision)", collisionRejections), LogLevel.VERBOSE);
		if (paletteRejections > 0)
			LogMessage(string.Format("Rejected: %1 (no suitable palette entry for slope)", paletteRejections), LogLevel.VERBOSE);

		return successCount;
	}

	//----------------------------------------------------------------------------------------------
	// Spawn using weighted palette system
	//----------------------------------------------------------------------------------------------
	protected bool SpawnFromPalette(vector pos, float slopeAtPoint)
	{
		// Build list of eligible entries based on per-entry slope filter
		m_aEligibleIndices.Clear();
		m_aEligibleWeights.Clear();

		for (int i = 0; i < m_aPalette.Count(); i++)
		{
			AutoDecoratorPaletteEntry entry = m_aPalette[i];
			if (!entry || !entry.IsValid()) continue;

			// Per-entry slope filter
			if (slopeAtPoint < entry.m_fSlopeMin || slopeAtPoint > entry.m_fSlopeMax)
				continue;

			m_aEligibleIndices.Insert(i);
			m_aEligibleWeights.Insert(entry.m_fWeight);
		}

		if (m_aEligibleIndices.IsEmpty())
			return false;

		// Weighted random selection
		int selectedIdx = TerrainUtils.WeightedRandom(m_aEligibleWeights);
		if (selectedIdx < 0) return false;

		AutoDecoratorPaletteEntry entry = m_aPalette[m_aEligibleIndices[selectedIdx]];

		// Per-entry minimum distance check (if override is set)
		if (entry.m_fMinDistanceOverride > 0 && m_bAvoidExisting)
		{
			if (HasExistingEntityRadius(pos, entry.m_fMinDistanceOverride * 0.5))
				return false;
		}

		// Get per-entry scale
		float scale = entry.GetRandomScale();

		// Calculate spawn position
		vector spawnPos;
		float entryHeightOffset = m_fHeightOffset + entry.m_fHeightOffset;
		if (!CalculateSpawnPosition(pos, scale, entryHeightOffset, spawnPos))
			return false;

		// Create entity with random yaw and per-entry slope alignment
		float randomYaw = Math.RandomFloat(0, 360);
		return CreateDecoratorEntity(entry.m_sPrefab, spawnPos, randomYaw, scale, entry.m_bAlignToSlope);
	}

	//----------------------------------------------------------------------------------------------
	// Spawn using legacy flat prefab list
	//----------------------------------------------------------------------------------------------
	protected bool SpawnFromLegacy(vector pos)
	{
		string resourcePath = m_aActivePrefabs.GetRandomElement();
		if (resourcePath == "")
			return false;

		// Calculate scale
		float scale;
		if (m_fScaleMin == m_fScaleMax)
			scale = m_fScaleMin;
		else
			scale = Math.RandomFloat(m_fScaleMin, m_fScaleMax);

		// Calculate spawn position
		vector spawnPos;
		if (!CalculateSpawnPosition(pos, scale, m_fHeightOffset, spawnPos))
			return false;

		// Create entity (yaw only for legacy mode, no slope alignment)
		float randomYaw = Math.RandomFloat(0, 360);
		return CreateDecoratorEntity(resourcePath, spawnPos, randomYaw, scale, false);
	}

	//----------------------------------------------------------------------------------------------
	// Common entity creation (delegates to shared TerrainUtils.SpawnEntity)
	//----------------------------------------------------------------------------------------------
	protected bool CreateDecoratorEntity(string resourcePath, vector spawnPos, float yawDeg, float scale, bool alignToSlope)
	{
		IEntitySource src = TerrainUtils.SpawnEntity(m_API, resourcePath, spawnPos, yawDeg, scale, alignToSlope);

		if (!src)
		{
			LogMessage(string.Format("Failed to create: %1", resourcePath), LogLevel.ERROR);
			return false;
		}

		LogMessage(string.Format("Spawned at (%1, %2, %3) scale=%4",
			spawnPos[0], spawnPos[1], spawnPos[2], scale), LogLevel.VERBOSE);

		return true;
	}

	//==============================================================================================
	// POSITION CALCULATION
	//==============================================================================================
	protected bool CalculateSpawnPosition(vector pos, float scale, float heightOffset, out vector spawnPos)
	{
		float groundY;

		if (m_bGroundSnap)
			groundY = m_API.GetTerrainSurfaceY(pos[0], pos[2]);
		else
			groundY = m_World.GetSurfaceY(pos[0], pos[2]);

		// Calculate total offset
		float totalOffset = heightOffset;

		if (m_bAutoAdjustHeight)
		{
			float scaleAdjustment = -0.5 * scale;
			totalOffset += scaleAdjustment;
		}

		float finalY = groundY + totalOffset;
		spawnPos = Vector(pos[0], finalY, pos[2]);
		return true;
	}

	//==============================================================================================
	// COLLISION DETECTION
	//==============================================================================================
	protected bool HasExistingEntity(vector pos)
	{
		return HasExistingEntityRadius(pos, m_fMinDistance * 0.5);
	}

	protected bool HasExistingEntityRadius(vector pos, float radius)
	{
		m_bCollisionDetected = false;

		// Create a search sphere centered on the position
		vector searchCenter = Vector(pos[0], m_World.GetSurfaceY(pos[0], pos[2]), pos[2]);
		m_World.QueryEntitiesBySphere(searchCenter, radius, OnCollisionQuery, null, EQueryEntitiesFlags.ALL);

		return m_bCollisionDetected;
	}

	// Callback for collision query — returns false to stop on first hit
	protected bool OnCollisionQuery(IEntity ent)
	{
		m_bCollisionDetected = true;
		return false; // Stop searching, we found one
	}

	//==============================================================================================
	// DENSITY FALLOFF
	//==============================================================================================
	protected array<vector> ApplyDensityFalloff(array<vector> points, vector center, float radius, float halfWidth, float halfLength)
	{
		array<vector> filtered = {};

		foreach (vector point : points)
		{
			float distRatio;

			if (m_iAreaMode == 0) // Circle
			{
				distRatio = vector.DistanceXZ(point, center) / Math.Max(radius, 0.01);
			}
			else // Rectangle / Selection Box
			{
				// Normalized distance from center (0 at center, 1 at edge)
				float dx = Math.AbsFloat(point[0] - center[0]) / Math.Max(halfWidth, 0.01);
				float dz = Math.AbsFloat(point[2] - center[2]) / Math.Max(halfLength, 0.01);
				distRatio = Math.Max(dx, dz); // Chebyshev distance for rectangle
			}

			distRatio = Math.Clamp(distRatio, 0, 1);

			float keepProbability;
			switch (m_iFalloffMode)
			{
				case 1: // Center Dense
					keepProbability = 1.0 - distRatio;
					break;
				case 2: // Edge Dense
					keepProbability = distRatio;
					break;
				case 3: // Gaussian
					keepProbability = Math.Pow(2.71828, -3.0 * distRatio * distRatio);
					break;
				default: // Uniform
					keepProbability = 1.0;
					break;
			}

			if (Math.RandomFloat(0, 1) <= keepProbability)
				filtered.Insert(point);
		}

		return filtered;
	}

	//==============================================================================================
	// POISSON DISK SAMPLING - CIRCLE
	//==============================================================================================
	protected array<vector> GeneratePoissonPointsCircle(vector center, float radius, float minDist)
	{
		float cellSize = minDist / Math.Sqrt(2);
		int gridSize = Math.Ceil((radius * 2) / cellSize) + 1;

		array<int> grid = new array<int>();
		grid.Resize(gridSize * gridSize);
		for (int i = 0; i < grid.Count(); i++)
			grid[i] = -1;

		array<vector> processList = {};
		array<vector> samplePoints = {};

		// Initial point near center
		vector firstPoint = center;
		firstPoint[0] = firstPoint[0] + Math.RandomFloat(-0.1, 0.1);
		firstPoint[2] = firstPoint[2] + Math.RandomFloat(-0.1, 0.1);

		processList.Insert(firstPoint);
		samplePoints.Insert(firstPoint);

		int gridX = (firstPoint[0] - (center[0] - radius)) / cellSize;
		int gridY = (firstPoint[2] - (center[2] - radius)) / cellSize;

		if (gridX >= 0 && gridX < gridSize && gridY >= 0 && gridY < gridSize)
			grid[gridX + gridY * gridSize] = 0;

		while (processList.Count() > 0)
		{
			int randIndex = Math.RandomInt(0, processList.Count());
			vector point = processList[randIndex];
			bool found = false;

			for (int i = 0; i < POISSON_ATTEMPTS; i++)
			{
				float angle = Math.RandomFloat(0, Math.PI * 2);
				float dist = Math.RandomFloat(minDist, 2 * minDist);

				vector newPoint = "0 0 0";
				newPoint[0] = point[0] + Math.Cos(angle) * dist;
				newPoint[2] = point[2] + Math.Sin(angle) * dist;
				newPoint[1] = 0;

				// Circle boundary check
				if (vector.DistanceXZ(newPoint, center) > radius)
					continue;

				int nGridX = (newPoint[0] - (center[0] - radius)) / cellSize;
				int nGridY = (newPoint[2] - (center[2] - radius)) / cellSize;

				if (nGridX < 0 || nGridX >= gridSize || nGridY < 0 || nGridY >= gridSize)
					continue;

				if (!IsPoissonPointValid(newPoint, nGridX, nGridY, gridSize, minDist, grid, samplePoints))
					continue;

				found = true;
				samplePoints.Insert(newPoint);
				processList.Insert(newPoint);
				grid[nGridX + nGridY * gridSize] = samplePoints.Count() - 1;
			}

			if (!found)
				processList.Remove(randIndex);
		}

		return samplePoints;
	}

	//==============================================================================================
	// POISSON DISK SAMPLING - RECTANGLE
	//==============================================================================================
	protected array<vector> GeneratePoissonPointsRect(vector center, float halfWidth, float halfLength, float minDist)
	{
		float cellSize = minDist / Math.Sqrt(2);
		float fullWidth = halfWidth * 2;
		float fullLength = halfLength * 2;
		int gridW = Math.Ceil(fullWidth / cellSize) + 1;
		int gridH = Math.Ceil(fullLength / cellSize) + 1;

		array<int> grid = new array<int>();
		grid.Resize(gridW * gridH);
		for (int i = 0; i < grid.Count(); i++)
			grid[i] = -1;

		array<vector> processList = {};
		array<vector> samplePoints = {};

		// Origin of grid (bottom-left corner)
		float originX = center[0] - halfWidth;
		float originZ = center[2] - halfLength;

		// Initial point near center
		vector firstPoint = center;
		firstPoint[0] = firstPoint[0] + Math.RandomFloat(-0.1, 0.1);
		firstPoint[2] = firstPoint[2] + Math.RandomFloat(-0.1, 0.1);

		processList.Insert(firstPoint);
		samplePoints.Insert(firstPoint);

		int gridX = (firstPoint[0] - originX) / cellSize;
		int gridY = (firstPoint[2] - originZ) / cellSize;

		if (gridX >= 0 && gridX < gridW && gridY >= 0 && gridY < gridH)
			grid[gridX + gridY * gridW] = 0;

		while (processList.Count() > 0)
		{
			int randIndex = Math.RandomInt(0, processList.Count());
			vector point = processList[randIndex];
			bool found = false;

			for (int i = 0; i < POISSON_ATTEMPTS; i++)
			{
				float angle = Math.RandomFloat(0, Math.PI * 2);
				float dist = Math.RandomFloat(minDist, 2 * minDist);

				vector newPoint = "0 0 0";
				newPoint[0] = point[0] + Math.Cos(angle) * dist;
				newPoint[2] = point[2] + Math.Sin(angle) * dist;
				newPoint[1] = 0;

				// Rectangle boundary check
				if (!TerrainUtils.IsInsideRect(newPoint, center, halfWidth, halfLength))
					continue;

				int nGridX = (newPoint[0] - originX) / cellSize;
				int nGridY = (newPoint[2] - originZ) / cellSize;

				if (nGridX < 0 || nGridX >= gridW || nGridY < 0 || nGridY >= gridH)
					continue;

				if (!IsPoissonPointValidRect(newPoint, nGridX, nGridY, gridW, gridH, minDist, grid, samplePoints))
					continue;

				found = true;
				samplePoints.Insert(newPoint);
				processList.Insert(newPoint);
				grid[nGridX + nGridY * gridW] = samplePoints.Count() - 1;
			}

			if (!found)
				processList.Remove(randIndex);
		}

		return samplePoints;
	}

	//==============================================================================================
	// POISSON HELPERS
	//==============================================================================================
	protected bool IsPoissonPointValid(vector newPoint, int nGridX, int nGridY, int gridSize,
		float minDist, array<int> grid, array<vector> samplePoints)
	{
		// Check 5x5 neighborhood — minDist can span up to 2 cells with cellSize = minDist/sqrt(2)
		for (int x = -2; x <= 2; x++)
		{
			for (int y = -2; y <= 2; y++)
			{
				int checkX = nGridX + x;
				int checkY = nGridY + y;

				if (checkX < 0 || checkX >= gridSize || checkY < 0 || checkY >= gridSize)
					continue;

				int neighborIndex = checkX + checkY * gridSize;
				int pIndex = grid[neighborIndex];

				if (pIndex != -1)
				{
					if (vector.DistanceXZ(newPoint, samplePoints[pIndex]) < minDist)
						return false;
				}
			}
		}

		return true;
	}

	protected bool IsPoissonPointValidRect(vector newPoint, int nGridX, int nGridY, int gridW, int gridH,
		float minDist, array<int> grid, array<vector> samplePoints)
	{
		// Check 5x5 neighborhood — minDist can span up to 2 cells with cellSize = minDist/sqrt(2)
		for (int x = -2; x <= 2; x++)
		{
			for (int y = -2; y <= 2; y++)
			{
				int checkX = nGridX + x;
				int checkY = nGridY + y;

				if (checkX < 0 || checkX >= gridW || checkY < 0 || checkY >= gridH)
					continue;

				int neighborIndex = checkX + checkY * gridW;
				int pIndex = grid[neighborIndex];

				if (pIndex != -1)
				{
					if (vector.DistanceXZ(newPoint, samplePoints[pIndex]) < minDist)
						return false;
				}
			}
		}

		return true;
	}

	//==============================================================================================
	// PRESET FILE MANAGEMENT
	//==============================================================================================
	protected void SavePresetsToFile()
	{
		string profilePath = "$profile:";
		m_sPresetsFilePath = profilePath + "AutoDecoratorPresets_v2.txt";

		FileHandle file = FileIO.OpenFile(m_sPresetsFilePath, FileMode.WRITE);
		if (!file)
		{
			LogMessage("Failed to open presets file for writing!", LogLevel.ERROR);
			return;
		}

		file.WriteLine(string.Format("PresetCount=%1", m_aUserPresets.Count()));

		foreach (AutoDecoratorPreset preset : m_aUserPresets)
			preset.WriteToFile(file);

		file.Close();
		LogMessage(string.Format("Saved %1 presets to file.", m_aUserPresets.Count()), LogLevel.VERBOSE);
	}

	protected void LoadPresetsFromFile()
	{
		string profilePath = "$profile:";
		m_sPresetsFilePath = profilePath + "AutoDecoratorPresets_v2.txt";

		FileHandle file = FileIO.OpenFile(m_sPresetsFilePath, FileMode.READ);
		if (!file)
		{
			LogMessage("No presets file found. Starting fresh.", LogLevel.VERBOSE);
			return;
		}

		m_aUserPresets.Clear();

		string line;
		while (file.ReadLine(line) > 0)
		{
			line = line.Trim();
			if (line == "")
				continue;

			// Check for [Preset] section start
			if (line == "[Preset]")
			{
				AutoDecoratorPreset preset = new AutoDecoratorPreset();
				if (ReadPresetContent(file, preset))
					m_aUserPresets.Insert(preset);
			}
		}

		file.Close();
		LogMessage(string.Format("Loaded %1 presets from file.", m_aUserPresets.Count()), LogLevel.VERBOSE);
	}

	// Helper to read preset content after [Preset] header was already consumed.
	// All line reading is driven here — palette entries no longer consume lines themselves.
	protected bool ReadPresetContent(FileHandle file, AutoDecoratorPreset preset)
	{
		string line;
		AutoDecoratorPresetPaletteEntry currentEntry = null;

		while (file.ReadLine(line) > 0)
		{
			line = line.Trim();

			if (line == "[EndPreset]")
			{
				// Flush last palette entry if pending
				if (currentEntry && currentEntry.IsValid())
					preset.PaletteEntries.Insert(currentEntry);
				return preset.Name != "";
			}

			if (line == "[PaletteEntry]")
			{
				// Flush previous palette entry before starting new one
				if (currentEntry && currentEntry.IsValid())
					preset.PaletteEntries.Insert(currentEntry);
				currentEntry = new AutoDecoratorPresetPaletteEntry();
				continue;
			}

			if (line == "" || line.IndexOf("=") < 0)
				continue;

			// Route key=value to current palette entry or to preset
			if (currentEntry)
				currentEntry.ParseKeyValue(line);
			else
				preset.ParseKeyValue(line);
		}

		// Flush last entry if file ended without [EndPreset]
		if (currentEntry && currentEntry.IsValid())
			preset.PaletteEntries.Insert(currentEntry);

		return preset.Name != "";
	}

	protected void LoadPreset(AutoDecoratorPreset preset)
	{
		LogMessage(string.Format("Loading preset '%1'...", preset.Name));

		m_fRadius = preset.Radius;
		m_fMinDistance = preset.MinDistance;
		m_iAreaMode = preset.AreaMode;
		m_fRectWidth = preset.RectWidth;
		m_fRectLength = preset.RectLength;
		m_fSlopeMin = preset.SlopeMin;
		m_fSlopeMax = preset.SlopeMax;
		m_fAltitudeMin = preset.AltitudeMin;
		m_fAltitudeMax = preset.AltitudeMax;
		m_fScaleMin = preset.ScaleMin;
		m_fScaleMax = preset.ScaleMax;
		m_fHeightOffset = preset.HeightOffset;
		m_bAutoAdjustHeight = preset.AutoAdjustHeight;
		m_bGroundSnap = preset.GroundSnap;
		m_iFalloffMode = preset.FalloffMode;
		m_iMaxCount = preset.MaxCount;
		m_iBatchSize = preset.BatchSize;

		// Load palette entries into custom prefabs list as a convenience
		m_aCustomPrefabs.Clear();
		foreach (AutoDecoratorPresetPaletteEntry entry : preset.PaletteEntries)
		{
			if (entry.Prefab != "")
			{
				AutoDecoratorCustomPrefab customEntry = new AutoDecoratorCustomPrefab();
				customEntry.m_sPrefab = entry.Prefab;
				m_aCustomPrefabs.Insert(customEntry);
			}
		}

		if (preset.PaletteEntries.Count() > 0)
			m_iPreset = 4; // Switch to Palette mode
		else if (m_aCustomPrefabs.Count() > 0)
			m_iPreset = 3; // Switch to Custom List
		else
			m_iPreset = 0; // Default to Forest

		LogMessage(string.Format("Loaded preset '%1' (palette: %2 entries).",
			preset.Name, preset.PaletteEntries.Count()));
	}

	//==============================================================================================
	// HELPERS
	//==============================================================================================
	protected string GetAreaModeName()
	{
		switch (m_iAreaMode)
		{
			case 0: return "Circle";
			case 1: return "Rectangle";
			case 2: return "Selection Box";
		}
		return "Unknown";
	}

	protected string GetFalloffModeName()
	{
		switch (m_iFalloffMode)
		{
			case 0: return "Uniform";
			case 1: return "Center Dense";
			case 2: return "Edge Dense";
			case 3: return "Gaussian";
		}
		return "Unknown";
	}

	//==============================================================================================
	// LOGGING
	//==============================================================================================
	protected void LogMessage(string message, LogLevel level = LogLevel.NORMAL, bool forceShow = false)
	{
		int minVerb = 1;
		if (level == LogLevel.VERBOSE)
			minVerb = 2;
		TerrainUtils.Log("AutoDecorator", message, m_iVerbosity, minVerb, level, forceShow);
	}
}

#endif
