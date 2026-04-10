//==================================================================================================
// Path Decorator Tool
//==================================================================================================
// Click waypoints to define a path, then scatter prefabs along the corridor.
// Supports two modes:
//   Spline Mode  - Catmull-Rom spline interpolation for smooth organic scattering
//   Wall Mode    - Straight-line segments with auto-spacing from prefab bounding box
//
// Controls:
//   Left Click   = Place waypoint
//   Right Click   = Remove last waypoint
//   Delete/Backspace = Remove last waypoint
//   Generate      = Scatter prefabs along the path
//   Clear Path    = Remove all waypoints
//   Ctrl+Z        = Undo generation
//==================================================================================================

#ifdef WORKBENCH

[WorkbenchToolAttribute(
	name: "Path Decorator",
	description: "Click waypoints to define a path, then scatter prefabs along it.\n" +
		"Left-click = place waypoint, Right-click = remove last.\n" +
		"Ctrl+Z to undo generation.",
	wbModules: { "WorldEditor" },
	awesomeFontCode: 0xF55B)] // route icon
class PathDecoratorTool : WorldEditorTool
{
	//==============================================================================================
	// CONSTANTS
	//==============================================================================================
	protected static const int SPLINE_PREVIEW_SUBDIVISIONS = 20;
	protected static const int SPLINE_LENGTH_SUBDIVISIONS = 16;
	protected static const float WAYPOINT_MARKER_RADIUS = 1.5;
	protected static const int COLOR_PATH = 0xFF00CC44;       // green path line
	protected static const int COLOR_WAYPOINT = 0xFFFFAA00;   // orange waypoint markers
	protected static const int COLOR_CORRIDOR = 0x8800CC44;   // semi-transparent green corridor
	protected static const int COLOR_CURSOR = 0xFFFFFF00;     // yellow cursor preview

	//==============================================================================================
	// PATH
	//==============================================================================================
	[Attribute("0", UIWidgets.ComboBox, desc: "Path mode:\n  Spline = smooth curved scatter\n  Wall = straight-line with auto bounding-box spacing",
		enums: { ParamEnum("Spline", "0"), ParamEnum("Wall", "1") },
		category: "Path")]
	protected int m_iPathMode;

	[Attribute("4.5", UIWidgets.Slider, desc: "Width of the scatter corridor (meters, total width). Ignored in Wall mode.", params: "0.5 100 0.5", category: "Path")]
	protected float m_fPathWidth;

	[Attribute("4.0", UIWidgets.Slider, desc: "Distance between scatter points along the path (meters). In Wall mode with Auto Spacing, this is overridden by the prefab bounding box.", params: "0.5 50 0.5", category: "Path")]
	protected float m_fSpacing;

	[Attribute("0.8", UIWidgets.Slider, desc: "Chance of placing a prefab at each candidate point. Wall mode forces 1.0.", params: "0 1 0.05", category: "Path")]
	protected float m_fDensity;

	[Attribute("0", UIWidgets.Slider, desc: "Adjust gap between auto-spaced pieces (meters). Negative = overlap, Positive = gap. Only used when Auto Spacing is active (Wall mode).", params: "-5 5 0.05", category: "Path")]
	protected float m_fBBoxOffset;

	//==============================================================================================
	// PREFABS
	//==============================================================================================
	[Attribute("", UIWidgets.Object, desc: "Prefabs to scatter along the path (weighted random selection)", category: "Prefabs")]
	protected ref array<ref PathToolPrefab> m_aPrefabs;

	//==============================================================================================
	// ORIENTATION
	//==============================================================================================
	[Attribute("0", UIWidgets.ComboBox, desc: "Base rotation of spawned objects relative to path direction. Wall mode forces Perpendicular.",
		enums: { ParamEnum("Along Path", "0"), ParamEnum("Perpendicular", "1"), ParamEnum("Random", "2") },
		category: "Orientation")]
	protected int m_iRotationMode;

	[Attribute("0", UIWidgets.Slider, desc: "Random yaw jitter added on top of base rotation (degrees). Wall mode forces 0.", params: "0 180 1", category: "Orientation")]
	protected float m_fYawJitter;

	[Attribute("false", UIWidgets.CheckBox, desc: "Tilt objects to match terrain slope (good for rocks, ground clutter). Wall mode forces off.", category: "Orientation")]
	protected bool m_bAlignToSlope;

	//==============================================================================================
	// SCALE
	//==============================================================================================
	[Attribute("0.8", UIWidgets.Slider, desc: "Minimum global scale multiplier. Wall mode forces 1.0.", params: "0.1 5.0 0.05", category: "Scale")]
	protected float m_fScaleMin;

	[Attribute("1.2", UIWidgets.Slider, desc: "Maximum global scale multiplier. Wall mode forces 1.0.", params: "0.1 5.0 0.05", category: "Scale")]
	protected float m_fScaleMax;

	//==============================================================================================
	// ADVANCED
	//==============================================================================================
	[Attribute("0", UIWidgets.Slider, desc: "Vertical offset for all spawned objects", params: "-10 10 0.1", category: "Advanced")]
	protected float m_fHeightOffset;

	[Attribute("1", UIWidgets.Slider, desc: "Parallel rows across the path width (1 = center only). Wall mode forces 1.", params: "1 7 1", category: "Advanced")]
	protected int m_iRows;

	[Attribute("0", UIWidgets.Slider, desc: "Random lateral offset for each row position (meters). Wall mode forces 0.", params: "0 5 0.1", category: "Advanced")]
	protected float m_fRowJitter;

	[Attribute("0", UIWidgets.Slider, desc: "Minimum terrain slope for placement (degrees)", params: "0 90 1", category: "Advanced")]
	protected float m_fSlopeMin;

	[Attribute("45", UIWidgets.Slider, desc: "Maximum terrain slope for placement (degrees)", params: "0 90 1", category: "Advanced")]
	protected float m_fSlopeMax;

	[Attribute("true", UIWidgets.CheckBox, desc: "Skip spots that are in water", category: "Advanced")]
	protected bool m_bAvoidWater;

	[Attribute("1", UIWidgets.ComboBox, desc: "Console log detail",
		enums: { ParamEnum("Silent", "0"), ParamEnum("Normal", "1"), ParamEnum("Verbose", "2") },
		category: "Advanced")]
	protected int m_iVerbosity;

	//==============================================================================================
	// INTERNAL STATE
	//==============================================================================================
	protected ref array<vector> m_aWaypoints;
	protected ref array<ref Shape> m_aPreviewShapes;
	protected ref array<IEntitySource> m_aCreatedSources;
	protected BaseWorld m_World;
	protected vector m_vCursorPos;
	protected bool m_bHasCursorPos;

	//==============================================================================================
	// TOOL LIFECYCLE
	//==============================================================================================
	override void OnActivate()
	{
		m_aWaypoints = new array<vector>();
		m_aPreviewShapes = new array<ref Shape>();
		m_aCreatedSources = new array<IEntitySource>();
		m_bHasCursorPos = false;

		if (m_API)
			m_World = m_API.GetWorld();

		Log("Path Decorator activated. Left-click to place waypoints, then click Generate Along Path.");
	}

	override void OnDeActivate()
	{
		ClearPreview();
		m_aWaypoints = null;
		m_aPreviewShapes = null;
		m_aCreatedSources = null;
	}

	//==============================================================================================
	// MOUSE INTERACTION
	//==============================================================================================
	override void OnMousePressEvent(float x, float y, WETMouseButtonFlag buttons)
	{
		if (!m_API)
			return;

		vector traceStart, traceEnd, traceDir;
		if (!m_API.TraceWorldPos(x, y, TraceFlags.WORLD, traceStart, traceEnd, traceDir))
			return;

		if (buttons == WETMouseButtonFlag.LEFT)
		{
			// Place waypoint at traced world position
			m_aWaypoints.Insert(traceEnd);
			Log(string.Format("Waypoint %1 placed at (%2, %3, %4)",
				m_aWaypoints.Count(), traceEnd[0], traceEnd[1], traceEnd[2]), LogLevel.VERBOSE);
			RebuildPreview();
		}
		else if (buttons == WETMouseButtonFlag.RIGHT)
		{
			RemoveLastWaypoint();
		}
	}

	override void OnMouseMoveEvent(float x, float y)
	{
		if (!m_API)
			return;

		vector traceStart, traceEnd, traceDir;
		if (m_API.TraceWorldPos(x, y, TraceFlags.WORLD, traceStart, traceEnd, traceDir))
		{
			m_vCursorPos = traceEnd;
			m_bHasCursorPos = true;
			RebuildPreview();
		}
	}

	override void OnKeyPressEvent(KeyCode key, bool isAutoRepeat)
	{
		if (key == KeyCode.KC_DELETE || key == KeyCode.KC_BACK)
		{
			RemoveLastWaypoint();
		}
	}

	//==============================================================================================
	// WAYPOINT MANAGEMENT
	//==============================================================================================
	protected void RemoveLastWaypoint()
	{
		if (m_aWaypoints.Count() > 0)
		{
			m_aWaypoints.Remove(m_aWaypoints.Count() - 1);
			Log(string.Format("Removed waypoint. %1 remaining.", m_aWaypoints.Count()), LogLevel.VERBOSE);
			RebuildPreview();
		}
	}

	//==============================================================================================
	// BUTTONS
	//==============================================================================================
	[ButtonAttribute("Generate Along Path")]
	void GenerateAlongPath()
	{
		if (IsWallMode())
			PerformWallGeneration();
		else
			PerformGeneration();
	}

	[ButtonAttribute("Clear Path")]
	void ClearPath()
	{
		m_aWaypoints.Clear();
		ClearPreview();
		Log("Path cleared.");
	}

	//==============================================================================================
	// MODE HELPERS
	//==============================================================================================
	protected bool IsWallMode()
	{
		return m_iPathMode == 1;
	}

	//==============================================================================================
	// PREVIEW DRAWING
	//==============================================================================================
	protected void ClearPreview()
	{
		if (m_aPreviewShapes)
			m_aPreviewShapes.Clear();
	}

	protected void RebuildPreview()
	{
		ClearPreview();

		if (!m_API || !m_aWaypoints)
			return;

		// Draw waypoint markers as small circles
		for (int i = 0; i < m_aWaypoints.Count(); i++)
		{
			vector wp = m_aWaypoints[i];
			vector drawPos = wp;
			drawPos[1] = m_API.GetTerrainSurfaceY(drawPos[0], drawPos[2]) + 0.3;
			m_aPreviewShapes.Insert(
				CreateCircle(drawPos, vector.Up, WAYPOINT_MARKER_RADIUS, COLOR_WAYPOINT, 16, ShapeFlags.NOZBUFFER));
		}

		// Draw cursor preview — line from last waypoint to cursor + cursor marker
		if (m_bHasCursorPos && m_aWaypoints.Count() > 0)
		{
			vector lastWp = m_aWaypoints[m_aWaypoints.Count() - 1];
			DrawLineBetween(lastWp, m_vCursorPos, COLOR_CURSOR);

			vector cursorDraw = m_vCursorPos;
			cursorDraw[1] = m_API.GetTerrainSurfaceY(cursorDraw[0], cursorDraw[2]) + 0.3;
			m_aPreviewShapes.Insert(
				CreateCircle(cursorDraw, vector.Up, WAYPOINT_MARKER_RADIUS * 0.7, COLOR_CURSOR, 12, ShapeFlags.NOZBUFFER));
		}

		// Draw path if 2+ waypoints
		if (m_aWaypoints.Count() >= 2)
		{
			if (IsWallMode())
				DrawStraightLinePreview();
			else
				DrawSplinePreview();
		}
	}

	//----------------------------------------------------------------------------------------------
	// Draw straight lines between waypoints for Wall mode
	//----------------------------------------------------------------------------------------------
	protected void DrawStraightLinePreview()
	{
		int count = m_aWaypoints.Count();
		if (count < 2)
			return;

		for (int i = 0; i < count - 1; i++)
		{
			DrawLineBetween(m_aWaypoints[i], m_aWaypoints[i + 1], COLOR_PATH);
		}
	}

	//----------------------------------------------------------------------------------------------
	// Draw the spline path with corridor width indicators
	//----------------------------------------------------------------------------------------------
	protected void DrawSplinePreview()
	{
		int count = m_aWaypoints.Count();
		if (count < 2)
			return;

		float halfWidth = m_fPathWidth * 0.5;

		for (int seg = 0; seg < count - 1; seg++)
		{
			// Get 4 control points (duplicate endpoints at boundaries)
			vector p0, p1, p2, p3;
			if (seg > 0)
				p0 = m_aWaypoints[seg - 1];
			else
				p0 = m_aWaypoints[seg];
			p1 = m_aWaypoints[seg];
			p2 = m_aWaypoints[seg + 1];
			if (seg + 2 < count)
				p3 = m_aWaypoints[seg + 2];
			else
				p3 = m_aWaypoints[seg + 1];

			vector prevPoint = p1;
			prevPoint[1] = m_API.GetTerrainSurfaceY(prevPoint[0], prevPoint[2]) + 0.3;

			for (int i = 1; i <= SPLINE_PREVIEW_SUBDIVISIONS; i++)
			{
				float t = i / (SPLINE_PREVIEW_SUBDIVISIONS * 1.0);
				vector curPoint = TerrainUtils.CatmullRom(p0, p1, p2, p3, t);
				curPoint[1] = m_API.GetTerrainSurfaceY(curPoint[0], curPoint[2]) + 0.3;

				// Draw center line segment
				DrawLineBetween(prevPoint, curPoint, COLOR_PATH);

				// Draw corridor width tick marks at quarter intervals
				if (halfWidth > 0.5)
				{
					int tickInterval = SPLINE_PREVIEW_SUBDIVISIONS / 4;
					if (tickInterval < 1)
						tickInterval = 1;
					int remainder = i - (i / tickInterval) * tickInterval;

					if (remainder == 0)
					{
						vector tangent = TerrainUtils.CatmullRomTangent(p0, p1, p2, p3, t);
						float tangentLen = tangent.Length();
						if (tangentLen > 0.001)
						{
							tangent[0] = tangent[0] / tangentLen;
							tangent[2] = tangent[2] / tangentLen;
						}
						else
						{
							tangent = Vector(0, 0, 1);
						}

						// Perpendicular on XZ plane
						vector perp = Vector(-tangent[2], 0, tangent[0]);

						vector leftEdge = Vector(
							curPoint[0] + perp[0] * halfWidth,
							curPoint[1],
							curPoint[2] + perp[2] * halfWidth);
						vector rightEdge = Vector(
							curPoint[0] - perp[0] * halfWidth,
							curPoint[1],
							curPoint[2] - perp[2] * halfWidth);

						DrawLineBetween(leftEdge, rightEdge, COLOR_CORRIDOR);
					}
				}

				prevPoint = curPoint;
			}
		}
	}

	//----------------------------------------------------------------------------------------------
	// Helper to draw a line segment between two world positions
	//----------------------------------------------------------------------------------------------
	protected void DrawLineBetween(vector from, vector to, int color)
	{
		from[1] = m_API.GetTerrainSurfaceY(from[0], from[2]) + 0.3;
		to[1] = m_API.GetTerrainSurfaceY(to[0], to[2]) + 0.3;

		vector points[2];
		points[0] = from;
		points[1] = to;
		m_aPreviewShapes.Insert(
			Shape.CreateLines(color, ShapeFlags.NOZBUFFER, points, 2));
	}

	//==============================================================================================
	// WALL GENERATION
	//==============================================================================================
	protected void PerformWallGeneration()
	{
		Log("=== Path Decorator: Starting Wall Generation ===");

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

		if (m_aWaypoints.Count() < 2)
		{
			Log("Need at least 2 waypoints to generate a wall.", LogLevel.WARNING);
			return;
		}

		if (!HasValidPrefabs())
		{
			Log("No valid prefabs assigned! Add at least one prefab.", LogLevel.ERROR);
			return;
		}

		// Build weight array from valid prefabs
		ref array<int> validIndices = new array<int>();
		ref array<float> weights = new array<float>();
		BuildPrefabWeights(validIndices, weights);

		if (validIndices.IsEmpty())
		{
			Log("All prefab entries are empty!", LogLevel.ERROR);
			return;
		}

		// Begin undo action
		bool manageEditAction = m_API.BeginEntityAction("Path Decorate Wall");

		m_aCreatedSources.Clear();
		int totalSpawned = 0;
		int waypointCount = m_aWaypoints.Count();

		// Measure prefab bounding box by spawning first piece
		float autoSpacing = m_fSpacing;
		float measuredLength = 0;
		bool hasMeasured = false;

		// Walk straight-line segments between waypoints
		for (int seg = 0; seg < waypointCount - 1; seg++)
		{
			vector segStart = m_aWaypoints[seg];
			vector segEnd = m_aWaypoints[seg + 1];

			// Compute segment direction on XZ plane
			float dx = segEnd[0] - segStart[0];
			float dz = segEnd[2] - segStart[2];
			float segLength = Math.Sqrt(dx * dx + dz * dz);
			if (segLength < 0.01)
				continue;

			// Normalized direction
			float dirX = dx / segLength;
			float dirZ = dz / segLength;

			// Yaw from direction (perpendicular to path for walls)
			float pathYaw = Math.Atan2(dirX, dirZ) * Math.RAD2DEG;
			float wallYaw = pathYaw + 90;

			// Determine spacing for this segment
			float stepSize = autoSpacing;

			// If we haven't measured yet, spawn the first piece and measure it
			if (!hasMeasured)
			{
				// Spawn first entity to measure bounding box
				vector firstPos = Vector(segStart[0], 0, segStart[2]);
				int prefabIdx = TerrainUtils.WeightedRandom(weights);
				if (prefabIdx < 0)
					continue;

				PathToolPrefab entry = m_aPrefabs[validIndices[prefabIdx]];
				if (SpawnEntity(entry.m_sPrefab, firstPos, wallYaw, 1.0))
				{
					totalSpawned++;

					// Measure the spawned entity's bounding box
					IEntitySource lastSrc = m_aCreatedSources[m_aCreatedSources.Count() - 1];
					IEntity spawnedEnt = m_API.SourceToEntity(lastSrc);
					if (spawnedEnt)
					{
						vector mins, maxs;
						spawnedEnt.GetBounds(mins, maxs);

						// Use the longer axis as the wall piece length
						float extentX = maxs[0] - mins[0];
						float extentZ = maxs[2] - mins[2];
						measuredLength = Math.Max(extentX, extentZ);

						if (measuredLength > 0.01)
						{
							autoSpacing = measuredLength + m_fBBoxOffset;
							stepSize = autoSpacing;
							Log(string.Format("Auto-spacing from bounding box: prefab length = %1m, spacing = %2m", measuredLength, autoSpacing), LogLevel.VERBOSE);
						}
					}

					hasMeasured = true;
				}

				// Calculate how far along the segment we are after the first piece
				// First piece is at the start, so next piece starts at stepSize
				float dist = stepSize;

				while (dist < segLength)
				{
					float posX = segStart[0] + dirX * dist;
					float posZ = segStart[2] + dirZ * dist;

					vector spawnPos = Vector(posX, 0, posZ);

					prefabIdx = TerrainUtils.WeightedRandom(weights);
					if (prefabIdx < 0)
					{
						dist += stepSize;
						continue;
					}

					entry = m_aPrefabs[validIndices[prefabIdx]];

					if (SpawnEntity(entry.m_sPrefab, spawnPos, wallYaw, 1.0))
						totalSpawned++;

					dist += stepSize;
				}
			}
			else
			{
				// Subsequent segments: start from the beginning of the segment
				// Skip t=0 on segments after the first to avoid overlap at waypoint junctions
				float startDist = 0;
				if (seg > 0)
					startDist = stepSize * 0.5; // offset slightly from junction to avoid doubling up

				float dist = startDist;

				while (dist < segLength)
				{
					float posX = segStart[0] + dirX * dist;
					float posZ = segStart[2] + dirZ * dist;

					vector spawnPos = Vector(posX, 0, posZ);

					int prefabIdx = TerrainUtils.WeightedRandom(weights);
					if (prefabIdx < 0)
					{
						dist += stepSize;
						continue;
					}

					PathToolPrefab entry = m_aPrefabs[validIndices[prefabIdx]];

					if (SpawnEntity(entry.m_sPrefab, spawnPos, wallYaw, 1.0))
						totalSpawned++;

					dist += stepSize;
				}
			}

			Log(string.Format("Wall segment %1: length=%2m, spacing=%3m", seg, segLength, stepSize), LogLevel.VERBOSE);
		}

		if (manageEditAction)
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

		Log(string.Format("=== Complete! Placed %1 wall pieces ===", totalSpawned));
	}

	//==============================================================================================
	// SPLINE GENERATION
	//==============================================================================================
	protected void PerformGeneration()
	{
		Log("=== Path Decorator: Starting Generation ===");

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

		if (m_aWaypoints.Count() < 2)
		{
			Log("Need at least 2 waypoints to generate along a path.", LogLevel.WARNING);
			return;
		}

		if (!HasValidPrefabs())
		{
			Log("No valid prefabs assigned! Add at least one prefab.", LogLevel.ERROR);
			return;
		}

		// Build weight array from valid prefabs
		ref array<int> validIndices = new array<int>();
		ref array<float> weights = new array<float>();
		BuildPrefabWeights(validIndices, weights);

		if (validIndices.IsEmpty())
		{
			Log("All prefab entries are empty!", LogLevel.ERROR);
			return;
		}

		// Begin undo action — try to start our own, store result
		bool manageEditAction = m_API.BeginEntityAction("Path Decorate");

		m_aCreatedSources.Clear();
		int totalSpawned = 0;
		int totalSkipped = 0;
		int waypointCount = m_aWaypoints.Count();
		float halfWidth = m_fPathWidth * 0.5;

		// Walk each spline segment
		for (int seg = 0; seg < waypointCount - 1; seg++)
		{
			// Get 4 control points (duplicate endpoints at boundaries)
			vector p0, p1, p2, p3;
			if (seg > 0)
				p0 = m_aWaypoints[seg - 1];
			else
				p0 = m_aWaypoints[seg];
			p1 = m_aWaypoints[seg];
			p2 = m_aWaypoints[seg + 1];
			if (seg + 2 < waypointCount)
				p3 = m_aWaypoints[seg + 2];
			else
				p3 = m_aWaypoints[seg + 1];

			// Estimate segment arc length
			float segLength = TerrainUtils.CatmullRomSegmentLength(p0, p1, p2, p3, SPLINE_LENGTH_SUBDIVISIONS);
			if (segLength < 0.01)
				continue;

			// Number of steps along this segment
			int steps = Math.Max(1, Math.Floor(segLength / m_fSpacing));

			Log(string.Format("Segment %1: length=%2m, steps=%3", seg, segLength, steps), LogLevel.VERBOSE);

			for (int step = 0; step <= steps; step++)
			{
				// Skip t=0 for segments after the first (avoid duplicate at junction)
				if (seg > 0 && step == 0)
					continue;

				float t = step / (steps * 1.0);
				if (t > 1.0)
					t = 1.0;

				vector pathPos = TerrainUtils.CatmullRom(p0, p1, p2, p3, t);
				vector tangent = TerrainUtils.CatmullRomTangent(p0, p1, p2, p3, t);

				// Normalize tangent on XZ plane
				float tangentLenXZ = Math.Sqrt(tangent[0] * tangent[0] + tangent[2] * tangent[2]);
				if (tangentLenXZ > 0.001)
				{
					tangent[0] = tangent[0] / tangentLenXZ;
					tangent[2] = tangent[2] / tangentLenXZ;
				}
				else
				{
					tangent = Vector(0, 0, 1);
				}

				// Perpendicular direction on XZ plane
				vector perp = Vector(-tangent[2], 0, tangent[0]);

				// Path direction yaw (degrees)
				float pathYaw = Math.Atan2(tangent[0], tangent[2]) * Math.RAD2DEG;

				// Generate for each row across the width
				for (int row = 0; row < m_iRows; row++)
				{
					// Distribute rows evenly across width
					float lateralOffset = 0;
					if (m_iRows > 1)
						lateralOffset = -halfWidth + (row * m_fPathWidth) / (m_iRows - 1);

					// Apply row jitter
					if (m_fRowJitter > 0)
						lateralOffset += Math.RandomFloat(-m_fRowJitter, m_fRowJitter);

					// Final spawn position
					float spawnX = pathPos[0] + perp[0] * lateralOffset;
					float spawnZ = pathPos[2] + perp[2] * lateralOffset;

					// Density check
					if (m_fDensity < 1.0)
					{
						if (Math.RandomFloat(0, 1) > m_fDensity)
						{
							totalSkipped++;
							continue;
						}
					}

					// Water check
					if (m_bAvoidWater && !TerrainUtils.IsAboveWater(m_World, spawnX, spawnZ))
					{
						totalSkipped++;
						continue;
					}

					// Slope check
					float slope = TerrainUtils.GetSlopeAtPoint(m_API, spawnX, spawnZ);
					if (slope < m_fSlopeMin || slope > m_fSlopeMax)
					{
						totalSkipped++;
						continue;
					}

					// Select prefab via weighted random
					int prefabIdx = TerrainUtils.WeightedRandom(weights);
					if (prefabIdx < 0)
						continue;

					PathToolPrefab entry = m_aPrefabs[validIndices[prefabIdx]];

					// Compute scale: per-prefab scale * global scale
					float entryScale = entry.GetRandomScale();
					float globalScale;
					if (m_fScaleMin == m_fScaleMax)
						globalScale = m_fScaleMin;
					else
						globalScale = Math.RandomFloat(m_fScaleMin, m_fScaleMax);
					float finalScale = entryScale * globalScale;

					// Compute yaw based on rotation mode
					float yawDeg = 0;
					switch (m_iRotationMode)
					{
						case 0: // Along Path
							yawDeg = pathYaw;
							break;
						case 1: // Perpendicular
							yawDeg = pathYaw + 90;
							break;
						case 2: // Random
							yawDeg = Math.RandomFloat(0, 360);
							break;
					}

					// Apply yaw jitter
					if (m_fYawJitter > 0)
						yawDeg += Math.RandomFloat(-m_fYawJitter, m_fYawJitter);

					// Spawn entity
					vector spawnPos = Vector(spawnX, 0, spawnZ);
					if (SpawnEntity(entry.m_sPrefab, spawnPos, yawDeg, finalScale))
						totalSpawned++;
					else
						totalSkipped++;
				}
			}
		}

		if (manageEditAction)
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

		Log(string.Format("=== Complete! Placed %1 entities along path (skipped %2) ===", totalSpawned, totalSkipped));
	}

	//==============================================================================================
	// ENTITY SPAWNING
	//==============================================================================================
	protected bool SpawnEntity(string resourcePath, vector pos, float yawDeg, float scale)
	{
		// Compute final spawn position with terrain height + offset
		float terrainY = m_API.GetTerrainSurfaceY(pos[0], pos[2]);
		vector spawnPos = Vector(pos[0], terrainY + m_fHeightOffset, pos[2]);

		// Wall mode forces no slope alignment
		bool alignSlope = m_bAlignToSlope;
		if (IsWallMode())
			alignSlope = false;

		IEntitySource src = TerrainUtils.SpawnEntity(m_API, resourcePath, spawnPos, yawDeg, scale, alignSlope);

		if (!src)
			return false;

		m_aCreatedSources.Insert(src);
		return true;
	}

	//==============================================================================================
	// HELPERS
	//==============================================================================================
	protected bool HasValidPrefabs()
	{
		if (!m_aPrefabs || m_aPrefabs.IsEmpty())
			return false;

		foreach (PathToolPrefab entry : m_aPrefabs)
		{
			if (entry && entry.IsValid())
				return true;
		}

		return false;
	}

	protected void BuildPrefabWeights(array<int> validIndices, array<float> weights)
	{
		for (int i = 0; i < m_aPrefabs.Count(); i++)
		{
			if (m_aPrefabs[i] && m_aPrefabs[i].IsValid())
			{
				validIndices.Insert(i);
				weights.Insert(m_aPrefabs[i].m_fWeight);
			}
		}
	}

	//==============================================================================================
	// LOGGING
	//==============================================================================================
	protected void Log(string message, LogLevel level = LogLevel.NORMAL)
	{
		int minVerb = 1;
		if (level == LogLevel.VERBOSE)
			minVerb = 2;
		TerrainUtils.Log("PathDecorator", message, m_iVerbosity, minVerb, level);
	}
}

#endif // WORKBENCH
