//==================================================================================================
// BiomePainterTool - Interactive Biome Painting for Terrain Decoration
//==================================================================================================
// Paint biomes onto terrain with a visual brush. Select a biome type (Forest,
// Meadow, Rocky Hillside, etc.), click and drag to populate the area with
// contextually appropriate vegetation based on slope, altitude, and density rules.
//
// Controls:
//   Left Click + Drag  = Paint biome
//   Ctrl + Scroll       = Adjust brush radius
//   Shift + Scroll      = Adjust density multiplier
//   Hold SPACE           = Erase mode (delete entities in brush)
//   Keys 1-6            = Quick-switch biome template
//==================================================================================================

#ifdef WORKBENCH

[WorkbenchToolAttribute(
	name: "Biome Painter",
	description: "Click and drag to paint vegetation onto terrain.\n" +
		"Ctrl+Scroll = brush size, Space = erase, 1-6 = biome presets.",
	wbModules: { "WorldEditor" },
	awesomeFontCode: 0xF5A7)] // paint-roller icon
class BiomePainterTool : WorldEditorTool
{
	//==============================================================================================
	// CONSTANTS
	//==============================================================================================
	protected static const float RADIUS_MIN = 5.0;
	protected static const float RADIUS_MAX = 500.0;
	protected static const float RADIUS_STEP = 2.0;
	protected static const float DENSITY_MIN = 0.1;
	protected static const float DENSITY_MAX = 3.0;
	protected static const float DENSITY_STEP = 0.1;
	protected static const int POISSON_ATTEMPTS = 20;
	protected static const float PAINT_SPACING_RATIO = 0.4; // Paint every 40% of brush radius movement

	//==============================================================================================
	// BRUSH
	//==============================================================================================
	[Attribute("30", UIWidgets.Slider, desc: "Brush size in meters (Ctrl+Scroll to adjust)", params: "5 500 1", category: "Brush")]
	protected float m_fBrushRadius;

	[Attribute("1.0", UIWidgets.Slider, desc: "How packed the results are (Shift+Scroll to adjust)", params: "0.1 3.0 0.1", category: "Brush")]
	protected float m_fBrushDensity;

	[Attribute("1", UIWidgets.ComboBox, desc: "How the brush fades at the edges",
		enums: { ParamEnum("Hard Edge", "0"), ParamEnum("Soft Fade", "1"), ParamEnum("Natural Fade", "2") },
		category: "Brush")]
	protected int m_iBrushFalloff;

	//==============================================================================================
	// BIOME
	//==============================================================================================
	[Attribute("0", UIWidgets.ComboBox, desc: "Pick a biome style, then assign your prefabs to the layers below (keys 1-6 to quick-switch)",
		enums: { ParamEnum("Dense Forest", "0"), ParamEnum("Light Woodland", "1"), ParamEnum("Rocky Hillside", "2"),
				 ParamEnum("Meadow / Grassland", "3"), ParamEnum("Riverside", "4"), ParamEnum("Village Edge", "5"),
				 ParamEnum("Custom (make your own)", "6") },
		category: "Biome")]
	protected int m_iBiomeType;

	//==============================================================================================
	// LAYERS
	//==============================================================================================
	[Attribute("", UIWidgets.Object, desc: "Each layer is a vegetation type (trees, bushes, ground cover). Add your prefabs to each layer.", category: "Layers")]
	protected ref array<ref BiomeLayer> m_aLayers;

	//==============================================================================================
	// SETTINGS
	//==============================================================================================
	[Attribute("true", UIWidgets.CheckBox, desc: "Skip spots where something already exists", category: "Settings")]
	protected bool m_bAvoidExisting;

	[Attribute("0.02", UIWidgets.Slider, desc: "Clump size (smaller = bigger natural patches)", params: "0.005 0.2 0.005", category: "Settings")]
	protected float m_fNoiseScale;

	[Attribute("0.3", UIWidgets.Slider, desc: "How much clumping affects placement (0 = even, 1 = very patchy)", params: "0 1 0.05", category: "Settings")]
	protected float m_fNoiseInfluence;

	[Attribute("200", UIWidgets.Slider, desc: "Safety cap per paint stroke", params: "10 2000 10", category: "Settings")]
	protected int m_iMaxPerStroke;

	[Attribute("1", UIWidgets.ComboBox, desc: "Console log detail",
		enums: { ParamEnum("Silent", "0"), ParamEnum("Normal", "1"), ParamEnum("Verbose", "2") },
		category: "Settings")]
	protected int m_iVerbosity;

	//==============================================================================================
	// INTERNAL STATE
	//==============================================================================================
	protected ref Shape m_BrushShape;
	protected ref array<ref Shape> m_aDebugShapes;
	protected bool m_bMouseHeld;
	protected bool m_bEraseMode;
	protected bool m_bManageEditAction;
	protected vector m_vLastMousePos;
	protected vector m_vLastPaintPos;
	protected int m_iBrushColor;
	protected int m_iStrokeEntityCount;
	protected int m_iNoiseSeed;
	protected ref array<IEntitySource> m_aCreatedSources;
	protected BaseWorld m_World;
	protected bool m_bCollisionDetected;

	//==============================================================================================
	// TOOL LIFECYCLE
	//==============================================================================================
	override void OnActivate()
	{
		m_aDebugShapes = new array<ref Shape>();
		m_aCreatedSources = new array<IEntitySource>();
		m_iBrushColor = ARGB(255, 0, 200, 0);
		m_bEraseMode = false;
		m_bMouseHeld = false;
		m_iNoiseSeed = Math.RandomInt(0, 99999);

		if (m_API)
			m_World = m_API.GetWorld();

		// Initialize layers from template if empty
		if (!m_aLayers || m_aLayers.IsEmpty())
			ApplyBiomeTemplate(m_iBiomeType);

		Log("Biome Painter activated. Left-click to paint, Ctrl+Scroll for radius, SPACE for erase.");
	}

	//----------------------------------------------------------------------------------------------
	override void OnDeActivate()
	{
		m_BrushShape = null;
		if (m_aDebugShapes)
			m_aDebugShapes.Clear();
		m_aDebugShapes = null;
		m_bMouseHeld = false;

		if (m_bManageEditAction && m_API)
		{
			m_API.EndEntityAction();
			m_bManageEditAction = false;
		}
	}

	//==============================================================================================
	// MOUSE EVENTS
	//==============================================================================================
	override void OnMouseMoveEvent(float x, float y)
	{
		if (!m_API)
			return;

		// Get world position under cursor
		vector traceStart, traceEnd, traceDir;
		if (!m_API.TraceWorldPos(x, y, TraceFlags.WORLD, traceStart, traceEnd, traceDir))
			return;

		m_vLastMousePos = traceEnd;

		// Update brush preview circle
		UpdateBrushPreview(traceEnd);

		// Paint while dragging
		if (m_bMouseHeld)
		{
			float paintSpacing = m_fBrushRadius * PAINT_SPACING_RATIO;
			if (vector.DistanceXZ(traceEnd, m_vLastPaintPos) >= paintSpacing)
			{
				if (m_bEraseMode)
					EraseAtPosition(traceEnd);
				else
					PaintAtPosition(traceEnd);

				m_vLastPaintPos = traceEnd;
			}
		}
	}

	//----------------------------------------------------------------------------------------------
	override void OnMousePressEvent(float x, float y, WETMouseButtonFlag buttons)
	{
		if (buttons != WETMouseButtonFlag.LEFT)
			return;

		if (!m_API)
			return;

		vector traceStart, traceEnd, traceDir;
		if (!m_API.TraceWorldPos(x, y, TraceFlags.WORLD, traceStart, traceEnd, traceDir))
			return;

		m_bMouseHeld = true;
		m_vLastPaintPos = traceEnd;
		m_iStrokeEntityCount = 0;
		m_aCreatedSources.Clear();

		// Begin undo action — try to start our own action.
		// If one is already in progress, BeginEntityAction returns false safely.
		// We only call EndEntityAction if Begin returned true (we own it).
		m_bManageEditAction = m_API.BeginEntityAction("Biome Painter Stroke");

		// Paint/erase at click position
		if (m_bEraseMode)
			EraseAtPosition(traceEnd);
		else
			PaintAtPosition(traceEnd);
	}

	//----------------------------------------------------------------------------------------------
	override void OnMouseReleaseEvent(float x, float y, WETMouseButtonFlag buttons)
	{
		if (buttons != WETMouseButtonFlag.LEFT)
			return;

		m_bMouseHeld = false;

		// End undo action
		if (m_bManageEditAction)
		{
			m_API.EndEntityAction();
			m_bManageEditAction = false;
		}

		// Select all created entities
		if (m_aCreatedSources.Count() > 0)
		{
			m_API.ClearEntitySelection();
			foreach (IEntitySource src : m_aCreatedSources)
			{
				if (src)
					m_API.AddToEntitySelection(src);
			}

			Log(string.Format("Painted %1 entities.", m_aCreatedSources.Count()));
		}
		else if (m_bEraseMode)
		{
			Log("Erased 0 entities (nothing in brush area).");
		}
		else
		{
			TerrainUtils.Log("BiomePainter", "Painted 0 entities. Check: active entity layer selected+unlocked, prefab slots filled, slope/altitude filters match this terrain.", m_iVerbosity, 1, LogLevel.WARNING, true);
		}
	}

	//==============================================================================================
	// SCROLL WHEEL
	//==============================================================================================
	override void OnWheelEvent(int delta)
	{
		float steps = delta / 120.0;

		if (GetModifierKeyState(ModifierKey.CONTROL))
		{
			// Ctrl + Scroll = adjust radius
			m_fBrushRadius = Math.Clamp(m_fBrushRadius + steps * RADIUS_STEP, RADIUS_MIN, RADIUS_MAX);
			UpdateBrushPreview(m_vLastMousePos);
			UpdatePropertyPanel();
		}
		else if (GetModifierKeyState(ModifierKey.SHIFT))
		{
			// Shift + Scroll = adjust density
			m_fBrushDensity = Math.Clamp(m_fBrushDensity + steps * DENSITY_STEP, DENSITY_MIN, DENSITY_MAX);
			UpdatePropertyPanel();
		}
	}

	//==============================================================================================
	// KEY EVENTS
	//==============================================================================================
	override void OnKeyPressEvent(KeyCode key, bool isAutoRepeat)
	{
		// SPACE = toggle erase mode
		if (key == KeyCode.KC_SPACE)
		{
			m_bEraseMode = true;
			m_iBrushColor = ARGB(255, 255, 50, 50); // Red for erase
			UpdateBrushPreview(m_vLastMousePos);
		}

		// Number keys 1-6 = quick-switch biome
		if (key >= KeyCode.KC_1 && key <= KeyCode.KC_6)
		{
			int biomeIdx = key - KeyCode.KC_1;
			m_iBiomeType = biomeIdx;
			ApplyBiomeTemplate(biomeIdx);
			UpdatePropertyPanel();
			Log(string.Format("Switched to biome: %1", GetBiomeName(biomeIdx)));
		}
	}

	//----------------------------------------------------------------------------------------------
	override void OnKeyReleaseEvent(KeyCode key, bool isAutoRepeat)
	{
		if (key == KeyCode.KC_SPACE)
		{
			m_bEraseMode = false;
			m_iBrushColor = ARGB(255, 0, 200, 0); // Green for paint
			UpdateBrushPreview(m_vLastMousePos);
		}
	}

	//==============================================================================================
	// BRUSH PREVIEW
	//==============================================================================================
	protected void UpdateBrushPreview(vector pos)
	{
		// Clear old shapes
		m_BrushShape = null;

		if (pos == vector.Zero)
			return;

		// Lift circle slightly above terrain to avoid z-fighting
		vector drawPos = pos;
		drawPos[1] = drawPos[1] + 0.3;

		// Main brush circle
		m_BrushShape = CreateCircle(drawPos, vector.Up, m_fBrushRadius, m_iBrushColor, 50, ShapeFlags.NOZBUFFER);
	}

	//==============================================================================================
	// PAINT LOGIC
	//==============================================================================================
	protected void PaintAtPosition(vector center)
	{
		if (!m_aLayers || m_aLayers.IsEmpty())
			return;

		if (!m_World)
			m_World = m_API.GetWorld();

		int totalSpawned = 0;

		// Process each layer independently
		foreach (BiomeLayer layer : m_aLayers)
		{
			if (!layer || !layer.HasValidPrefabs())
				continue;

			// Check stroke limit
			if (m_iStrokeEntityCount >= m_iMaxPerStroke)
				break;

			int layerSpawned = PaintLayer(center, layer);
			totalSpawned += layerSpawned;
		}

	}

	//----------------------------------------------------------------------------------------------
	// Paint a single layer within the brush area
	//----------------------------------------------------------------------------------------------
	protected int PaintLayer(vector center, BiomeLayer layer)
	{
		float minDist = layer.m_fMinDistance;
		float density = layer.m_fDensityMultiplier * m_fBrushDensity;

		// Calculate how many points to try
		float area = Math.PI * m_fBrushRadius * m_fBrushRadius;
		float cellArea = minDist * minDist;
		int maxPoints = area / cellArea * density;
		maxPoints = Math.Clamp(maxPoints, 1, m_iMaxPerStroke - m_iStrokeEntityCount);

		if (maxPoints <= 0)
			return 0;

		// Set up spatial grid for O(1) min-distance checking
		// cellSize = minDist / sqrt(2) ensures no two points within minDist share a cell
		float cellSize = minDist / Math.Sqrt(2);
		float gridExtent = m_fBrushRadius * 2 + minDist * 2;
		int gridW = Math.Ceil(gridExtent / cellSize) + 1;
		int gridH = gridW;
		float originX = center[0] - m_fBrushRadius - minDist;
		float originZ = center[2] - m_fBrushRadius - minDist;

		ref array<int> grid = new array<int>();
		grid.Resize(gridW * gridH);
		for (int g = 0; g < grid.Count(); g++)
			grid[g] = -1;

		ref array<vector> spawnedPoints = new array<vector>();
		int spawned = 0;
		int attempts = maxPoints * 3; // Try 3x to fill the area

		for (int i = 0; i < attempts; i++)
		{
			if (spawned >= maxPoints)
				break;
			if (m_iStrokeEntityCount >= m_iMaxPerStroke)
				break;

			// Random point in circle
			float angle = Math.RandomFloat(0, Math.PI * 2.0);
			float dist = Math.Sqrt(Math.RandomFloat(0, 1)) * m_fBrushRadius;
			vector point = Vector(
				center[0] + Math.Cos(angle) * dist,
				0,
				center[2] + Math.Sin(angle) * dist
			);

			// Apply brush falloff — reject points at edges based on falloff mode
			if (!PassesBrushFalloff(point, center, dist))
				continue;

			// Apply noise-based density variation
			if (m_fNoiseInfluence > 0)
			{
				float noiseVal = TerrainUtils.FBM(
					point[0] * m_fNoiseScale,
					point[2] * m_fNoiseScale,
					3, 2.0, 0.5, m_iNoiseSeed);
				float noiseFactor = (noiseVal + 1.0) * 0.5;
				float threshold = 1.0 - (m_fNoiseInfluence * (1.0 - noiseFactor));
				if (Math.RandomFloat(0, 1) > threshold)
					continue;
			}

			// Water check
			if (!TerrainUtils.IsAboveWater(m_World, point[0], point[2]))
				continue;

			// Get terrain properties
			float terrainY = m_API.GetTerrainSurfaceY(point[0], point[2]);
			float slope = TerrainUtils.GetSlopeAtPoint(m_API, point[0], point[2]);

			// Layer terrain filter
			if (!layer.IsTerrainValidForLayer(slope, terrainY))
				continue;

			// Min distance check using spatial grid (5x5 neighbor check)
			int gx = (point[0] - originX) / cellSize;
			int gz = (point[2] - originZ) / cellSize;
			bool tooClose = false;

			if (gx >= 0 && gx < gridW && gz >= 0 && gz < gridH)
			{
				for (int nx = -2; nx <= 2 && !tooClose; nx++)
				{
					for (int nz = -2; nz <= 2 && !tooClose; nz++)
					{
						int cx = gx + nx;
						int cz = gz + nz;
						if (cx < 0 || cx >= gridW || cz < 0 || cz >= gridH)
							continue;
						int idx = grid[cx + cz * gridW];
						if (idx != -1 && vector.DistanceXZ(point, spawnedPoints[idx]) < minDist)
							tooClose = true;
					}
				}
			}
			else
			{
				// Point outside grid bounds — shouldn't happen with our padding, skip it
				continue;
			}

			if (tooClose)
				continue;

			// Collision avoidance with existing world entities
			if (m_bAvoidExisting && HasExistingEntity(point, minDist * 0.5))
				continue;

			// All checks passed — spawn entity
			ResourceName prefab = layer.GetWeightedRandomPrefab();
			if (prefab == "")
				continue;

			float scale = layer.GetRandomScale();
			float yawDeg = Math.RandomFloat(0, 360);

			if (SpawnEntity(prefab, point, yawDeg, scale, layer.m_bAlignToSlope, layer.m_fHeightOffset))
			{
				spawnedPoints.Insert(point);
				// Update spatial grid
				if (gx >= 0 && gx < gridW && gz >= 0 && gz < gridH)
					grid[gx + gz * gridW] = spawnedPoints.Count() - 1;
				spawned++;
				m_iStrokeEntityCount++;
			}
		}

		return spawned;
	}

	//----------------------------------------------------------------------------------------------
	// Brush falloff test — probability of keeping a point based on distance from center
	//----------------------------------------------------------------------------------------------
	protected bool PassesBrushFalloff(vector point, vector center, float dist)
	{
		float ratio = dist / m_fBrushRadius;

		switch (m_iBrushFalloff)
		{
			case 0: // Hard Edge — everything inside radius passes
				return true;

			case 1: // Soft Edge (Linear) — probability decreases toward edge
			{
				float keepProb = 1.0 - ratio;
				return Math.RandomFloat(0, 1) <= keepProb;
			}

			case 2: // Gaussian — steep falloff at edges
			{
				float keepProb = Math.Pow(2.71828, -3.0 * ratio * ratio);
				return Math.RandomFloat(0, 1) <= keepProb;
			}
		}

		return true;
	}

	//----------------------------------------------------------------------------------------------
	// Spawn a single entity using shared TerrainUtils pattern
	//----------------------------------------------------------------------------------------------
	protected bool SpawnEntity(string resourcePath, vector pos, float yawDeg, float scale, bool alignToSlope, float heightOffset)
	{
		// Compute final spawn position with terrain height + offset
		float terrainY = m_API.GetTerrainSurfaceY(pos[0], pos[2]);
		vector spawnPos = Vector(pos[0], terrainY + heightOffset, pos[2]);

		IEntitySource src = TerrainUtils.SpawnEntity(m_API, resourcePath, spawnPos, yawDeg, scale, alignToSlope);

		if (!src)
			return false;

		// Track for selection
		m_aCreatedSources.Insert(src);
		return true;
	}

	//==============================================================================================
	// ERASE MODE
	//==============================================================================================
	protected void EraseAtPosition(vector center)
	{
		if (!m_World)
			return;

		// Query entities in brush radius
		array<IEntity> entities = SCR_WorldEditorToolHelper.QueryEntitiesBySphere(m_World, center, m_fBrushRadius);
		if (!entities || entities.IsEmpty())
			return;

		ref array<IEntitySource> toDelete = new array<IEntitySource>();

		foreach (IEntity ent : entities)
		{
			if (!ent)
				continue;

			// Skip terrain entity
			if (ent.IsInherited(GenericTerrainEntity))
				continue;

			// Get entity source for deletion
			IEntitySource src = m_API.EntityToSource(ent);
			if (src)
				toDelete.Insert(src);
		}

		if (toDelete.IsEmpty())
			return;

		// Delete entities
		foreach (IEntitySource src : toDelete)
		{
			m_API.DeleteEntity(src);
		}
	}

	//==============================================================================================
	// COLLISION DETECTION (callback-based for performance)
	//==============================================================================================
	protected bool HasExistingEntity(vector pos, float radius)
	{
		if (!m_World)
			return false;

		m_bCollisionDetected = false;
		vector searchCenter = Vector(pos[0], m_World.GetSurfaceY(pos[0], pos[2]), pos[2]);
		m_World.QueryEntitiesBySphere(searchCenter, radius, OnCollisionQuery, null, EQueryEntitiesFlags.ALL);
		return m_bCollisionDetected;
	}

	protected bool OnCollisionQuery(IEntity ent)
	{
		if (!ent)
			return true;

		if (ent.IsInherited(GenericTerrainEntity))
			return true;

		// Skip non-physical entities (triggers, zone managers, lights, game mode actors, etc.)
		// that exist in map projects but don't physically occupy space.
		if (!ent.GetPhysics())
			return true;

		m_bCollisionDetected = true;
		return false;
	}

	//==============================================================================================
	// BIOME TEMPLATE APPLICATION
	//==============================================================================================
	protected void ApplyBiomeTemplate(int biomeType)
	{
		// For Custom mode (6), don't override existing layers
		if (biomeType == 6)
			return;

		BiomeDefinition def = BiomePainterConfig.CreateTemplate(biomeType);
		if (!def)
			return;

		// Only apply template rules if layers are empty (don't overwrite user's prefabs)
		if (!m_aLayers)
			m_aLayers = new array<ref BiomeLayer>();

		if (m_aLayers.IsEmpty())
		{
			// Copy layers from template
			foreach (BiomeLayer templateLayer : def.m_aLayers)
			{
				BiomeLayer newLayer = new BiomeLayer();
				newLayer.m_sLayerName = templateLayer.m_sLayerName;
				newLayer.m_fMinDistance = templateLayer.m_fMinDistance;
				newLayer.m_fDensityMultiplier = templateLayer.m_fDensityMultiplier;
				newLayer.m_fSlopeMin = templateLayer.m_fSlopeMin;
				newLayer.m_fSlopeMax = templateLayer.m_fSlopeMax;
				newLayer.m_fAltMin = templateLayer.m_fAltMin;
				newLayer.m_fAltMax = templateLayer.m_fAltMax;
				newLayer.m_fScaleMin = templateLayer.m_fScaleMin;
				newLayer.m_fScaleMax = templateLayer.m_fScaleMax;
				newLayer.m_bAlignToSlope = templateLayer.m_bAlignToSlope;
				newLayer.m_fHeightOffset = templateLayer.m_fHeightOffset;
				newLayer.m_aPrefabs = new array<ResourceName>();
				newLayer.m_aWeights = new array<float>();
				m_aLayers.Insert(newLayer);
			}
		}
	}

	//==============================================================================================
	// HELPERS
	//==============================================================================================
	protected string GetBiomeName(int biomeType)
	{
		switch (biomeType)
		{
			case 0: return "Dense Forest";
			case 1: return "Light Woodland";
			case 2: return "Rocky Hillside";
			case 3: return "Meadow / Grassland";
			case 4: return "Riverside";
			case 5: return "Village Edge";
			case 6: return "Custom";
		}
		return "Unknown";
	}

	//----------------------------------------------------------------------------------------------
	protected void Log(string message)
	{
		TerrainUtils.Log("BiomePainter", message, m_iVerbosity);
	}

	//----------------------------------------------------------------------------------------------
	protected void LogVerbose(string message)
	{
		TerrainUtils.Log("BiomePainter", message, m_iVerbosity, 2);
	}
}

#endif // WORKBENCH
