//==================================================================================================
// Corridor Clearance Tool
//==================================================================================================
// Define a path with waypoints and clear all entities within the corridor.
// Ideal for clearing vegetation along roads, rivers, power lines, etc.
//
// Controls:
//   Left Click       = Place waypoint
//   Right Click      = Remove last waypoint
//   Delete/Backspace = Remove last waypoint
//   Clear Corridor   = Delete entities within corridor
//   Count in Corridor= Preview count without deleting
//   Clear Path       = Remove all waypoints
//   Ctrl+Z           = Undo clearance
//==================================================================================================

#ifdef WORKBENCH

[WorkbenchToolAttribute(
	name: "Corridor Clearance",
	description: "Clear entities along a path (roads, rivers, power lines).\n" +
		"Left-click = place waypoint, Right-click = remove last.\n" +
		"Click Clear Corridor to delete entities. Ctrl+Z to undo.",
	wbModules: { "WorldEditor" },
	awesomeFontCode: 0xF018)]
class CorridorClearanceTool : WorldEditorTool
{
	//==============================================================================================
	// CONSTANTS
	//==============================================================================================
	protected static const int SPLINE_PREVIEW_SUBDIVISIONS = 20;
	protected static const float WAYPOINT_MARKER_RADIUS = 1.5;
	protected static const int COLOR_CORRIDOR = 0xFFFF3232;   // red corridor line
	protected static const int COLOR_BUFFER = 0x88FFAA00;     // semi-transparent orange buffer
	protected static const int COLOR_WAYPOINT = 0xFFFFAA00;   // orange waypoint markers
	protected static const int COLOR_CURSOR = 0xFFFFFF00;     // yellow cursor preview

	//==============================================================================================
	// CORRIDOR
	//==============================================================================================
	[Attribute("15", UIWidgets.Slider, desc: "Corridor width (total, meters)", params: "1 200 1", category: "Corridor")]
	protected float m_fCorridorWidth;

	[Attribute("5", UIWidgets.Slider, desc: "Extra buffer zone with gradual thinning (meters)", params: "0 50 1", category: "Corridor")]
	protected float m_fBufferZone;

	[Attribute("50", UIWidgets.Slider, desc: "Percentage of entities to remove in buffer zone", params: "10 100 5", category: "Corridor")]
	protected int m_iBufferThinPercent;

	//==============================================================================================
	// SETTINGS
	//==============================================================================================
	[Attribute("true", UIWidgets.CheckBox, desc: "Skip terrain entities (GenericTerrainEntity)", category: "Settings")]
	protected bool m_bSkipTerrain;

	[Attribute("", UIWidgets.EditBox, desc: "Only clear entities whose prefab name contains this (empty = all)", category: "Settings")]
	protected string m_sNameFilter;

	[Attribute("1", UIWidgets.ComboBox, desc: "Console log detail",
		enums: { ParamEnum("Silent", "0"), ParamEnum("Normal", "1"), ParamEnum("Verbose", "2") },
		category: "Settings")]
	protected int m_iVerbosity;

	//==============================================================================================
	// INTERNAL STATE
	//==============================================================================================
	protected ref array<vector> m_aWaypoints;
	protected ref array<ref Shape> m_aPreviewShapes;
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
		m_bHasCursorPos = false;

		if (m_API)
			m_World = m_API.GetWorld();

		Log("Corridor Clearance activated. Left-click to place waypoints, then click Clear Corridor.");
	}

	override void OnDeActivate()
	{
		ClearPreview();
		m_aWaypoints = null;
		m_aPreviewShapes = null;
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
			m_aWaypoints.Insert(traceEnd);
			LogVerbose(string.Format("Waypoint %1 placed at (%2, %3, %4)",
				m_aWaypoints.Count(), traceEnd[0], traceEnd[1], traceEnd[2]));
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
			LogVerbose(string.Format("Removed waypoint. %1 remaining.", m_aWaypoints.Count()));
			RebuildPreview();
		}
	}

	//==============================================================================================
	// BUTTONS
	//==============================================================================================
	[ButtonAttribute("Clear Corridor")]
	void ClearCorridorButton()
	{
		PerformClearance();
	}

	[ButtonAttribute("Count in Corridor")]
	void CountInCorridorButton()
	{
		CountInCorridor();
	}

	[ButtonAttribute("Clear Path")]
	void ClearPathButton()
	{
		m_aWaypoints.Clear();
		ClearPreview();
		Log("Path cleared.");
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

		// Draw cursor preview -- line from last waypoint to cursor + cursor marker
		if (m_bHasCursorPos && m_aWaypoints.Count() > 0)
		{
			vector lastWp = m_aWaypoints[m_aWaypoints.Count() - 1];
			DrawLineBetween(lastWp, m_vCursorPos, COLOR_CURSOR);

			vector cursorDraw = m_vCursorPos;
			cursorDraw[1] = m_API.GetTerrainSurfaceY(cursorDraw[0], cursorDraw[2]) + 0.3;
			m_aPreviewShapes.Insert(
				CreateCircle(cursorDraw, vector.Up, WAYPOINT_MARKER_RADIUS * 0.7, COLOR_CURSOR, 12, ShapeFlags.NOZBUFFER));
		}

		// Draw spline path if 2+ waypoints
		if (m_aWaypoints.Count() >= 2)
		{
			DrawSplinePreview();
		}
	}

	//----------------------------------------------------------------------------------------------
	// Draw the spline path with corridor width and buffer zone indicators
	//----------------------------------------------------------------------------------------------
	protected void DrawSplinePreview()
	{
		int count = m_aWaypoints.Count();
		if (count < 2)
			return;

		float halfWidth = m_fCorridorWidth * 0.5;
		float totalHalf = halfWidth + m_fBufferZone;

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

				// Draw center line segment in red
				DrawLineBetween(prevPoint, curPoint, COLOR_CORRIDOR);

				// Draw corridor and buffer tick marks at quarter intervals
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

					// Inner corridor ticks (red)
					if (halfWidth > 0.5)
					{
						vector leftInner = Vector(
							curPoint[0] + perp[0] * halfWidth,
							curPoint[1],
							curPoint[2] + perp[2] * halfWidth);
						vector rightInner = Vector(
							curPoint[0] - perp[0] * halfWidth,
							curPoint[1],
							curPoint[2] - perp[2] * halfWidth);

						DrawLineBetween(leftInner, rightInner, COLOR_CORRIDOR);
					}

					// Outer buffer ticks (semi-transparent orange)
					if (m_fBufferZone > 0.5)
					{
						vector leftOuter = Vector(
							curPoint[0] + perp[0] * totalHalf,
							curPoint[1],
							curPoint[2] + perp[2] * totalHalf);
						vector rightOuter = Vector(
							curPoint[0] - perp[0] * totalHalf,
							curPoint[1],
							curPoint[2] - perp[2] * totalHalf);

						DrawLineBetween(leftOuter, rightOuter, COLOR_BUFFER);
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
	// PATH SAMPLING
	//==============================================================================================

	//----------------------------------------------------------------------------------------------
	// Walk the spline path and collect centerline sample points every ~2 meters
	//----------------------------------------------------------------------------------------------
	protected array<vector> SamplePathPoints()
	{
		array<vector> pathSamples = new array<vector>();

		int waypointCount = m_aWaypoints.Count();
		if (waypointCount < 2)
			return pathSamples;

		float sampleStep = 2.0;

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
			float segLength = TerrainUtils.CatmullRomSegmentLength(p0, p1, p2, p3, 16);
			int steps = Math.Max(1, Math.Floor(segLength / sampleStep));

			for (int step = 0; step <= steps; step++)
			{
				// Skip t=0 for segments after the first to avoid duplicate at junction
				if (seg > 0 && step == 0)
					continue;

				float t = step / (steps * 1.0);
				if (t > 1.0)
					t = 1.0;

				vector sample = TerrainUtils.CatmullRom(p0, p1, p2, p3, t);
				pathSamples.Insert(sample);
			}
		}

		return pathSamples;
	}

	//==============================================================================================
	// COUNT IN CORRIDOR
	//==============================================================================================
	protected void CountInCorridor()
	{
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
			Log("Need at least 2 waypoints to define a corridor.", LogLevel.WARNING);
			return;
		}

		// Sample path points
		array<vector> pathSamples = SamplePathPoints();
		if (pathSamples.IsEmpty())
		{
			Log("No path samples generated.", LogLevel.WARNING);
			return;
		}

		float halfWidth = m_fCorridorWidth * 0.5;
		float totalWidth = halfWidth + m_fBufferZone;

		// Compute bounding box of corridor
		float minX = pathSamples[0][0];
		float maxX = pathSamples[0][0];
		float minZ = pathSamples[0][2];
		float maxZ = pathSamples[0][2];

		for (int i = 1; i < pathSamples.Count(); i++)
		{
			vector s = pathSamples[i];
			if (s[0] < minX) minX = s[0];
			if (s[0] > maxX) maxX = s[0];
			if (s[2] < minZ) minZ = s[2];
			if (s[2] > maxZ) maxZ = s[2];
		}

		// Expand by totalWidth
		minX = minX - totalWidth;
		maxX = maxX + totalWidth;
		minZ = minZ - totalWidth;
		maxZ = maxZ + totalWidth;

		// Compute bounding sphere center and radius
		vector corridorCenter = Vector((minX + maxX) * 0.5, 0, (minZ + maxZ) * 0.5);
		float dx = (maxX - minX) * 0.5;
		float dz = (maxZ - minZ) * 0.5;
		float boundingRadius = Math.Sqrt(dx * dx + dz * dz);

		// Query entities
		array<IEntity> entities = SCR_WorldEditorToolHelper.QueryEntitiesBySphere(m_World, corridorCenter, boundingRadius);
		if (!entities || entities.IsEmpty())
		{
			Log("No entities found in bounding area.");
			return;
		}

		// Prepare lowercase name filter
		string filterLower = m_sNameFilter;
		bool hasFilter = false;
		if (m_sNameFilter.Length() > 0)
		{
			filterLower.ToLower();
			hasFilter = true;
		}

		int corridorCount = 0;
		int bufferCount = 0;
		int sampleCount = pathSamples.Count();

		foreach (IEntity ent : entities)
		{
			if (!ent)
				continue;

			if (m_bSkipTerrain && ent.IsInherited(GenericTerrainEntity))
				continue;

			// Name filter
			if (hasFilter)
			{
				IEntitySource src = m_API.EntityToSource(ent);
				if (!src)
					continue;
				string resName = src.GetResourceName();
				string resNameLower = resName;
				resNameLower.ToLower();
				if (resNameLower.IndexOf(filterLower) == -1)
					continue;
			}

			vector entPos = ent.GetOrigin();

			// Find minimum distance to any path sample
			float minDist = 999999.0;
			for (int s = 0; s < sampleCount; s++)
			{
				float d = vector.DistanceXZ(entPos, pathSamples[s]);
				if (d < minDist)
					minDist = d;
			}

			if (minDist <= halfWidth)
				corridorCount++;
			else if (minDist <= totalWidth && m_fBufferZone > 0)
				bufferCount++;
		}

		int totalInRange = corridorCount + bufferCount;
		Log(string.Format("%1 entities in corridor, %2 in buffer zone, %3 total in range",
			corridorCount, bufferCount, totalInRange));
	}

	//==============================================================================================
	// CORRIDOR CLEARANCE
	//==============================================================================================
	protected void PerformClearance()
	{
		Log("=== Corridor Clearance: Starting ===");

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
			Log("Need at least 2 waypoints to define a corridor.", LogLevel.WARNING);
			return;
		}

		// Sample path points
		array<vector> pathSamples = SamplePathPoints();
		if (pathSamples.IsEmpty())
		{
			Log("No path samples generated.", LogLevel.WARNING);
			return;
		}

		float halfWidth = m_fCorridorWidth * 0.5;
		float totalWidth = halfWidth + m_fBufferZone;

		// Compute bounding box of corridor
		float minX = pathSamples[0][0];
		float maxX = pathSamples[0][0];
		float minZ = pathSamples[0][2];
		float maxZ = pathSamples[0][2];

		for (int i = 1; i < pathSamples.Count(); i++)
		{
			vector s = pathSamples[i];
			if (s[0] < minX) minX = s[0];
			if (s[0] > maxX) maxX = s[0];
			if (s[2] < minZ) minZ = s[2];
			if (s[2] > maxZ) maxZ = s[2];
		}

		// Expand by totalWidth
		minX = minX - totalWidth;
		maxX = maxX + totalWidth;
		minZ = minZ - totalWidth;
		maxZ = maxZ + totalWidth;

		// Compute bounding sphere center and radius
		vector corridorCenter = Vector((minX + maxX) * 0.5, 0, (minZ + maxZ) * 0.5);
		float dx = (maxX - minX) * 0.5;
		float dz = (maxZ - minZ) * 0.5;
		float boundingRadius = Math.Sqrt(dx * dx + dz * dz);

		LogVerbose(string.Format("Bounding sphere: center=(%1, %2), radius=%3",
			corridorCenter[0], corridorCenter[2], boundingRadius));
		LogVerbose(string.Format("Path samples: %1, halfWidth: %2, buffer: %3",
			pathSamples.Count(), halfWidth, m_fBufferZone));

		// Query entities
		array<IEntity> entities = SCR_WorldEditorToolHelper.QueryEntitiesBySphere(m_World, corridorCenter, boundingRadius);
		if (!entities || entities.IsEmpty())
		{
			Log("No entities found in bounding area.");
			return;
		}

		LogVerbose(string.Format("Queried %1 entities in bounding sphere.", entities.Count()));

		// Prepare lowercase name filter
		string filterLower = m_sNameFilter;
		bool hasFilter = false;
		if (m_sNameFilter.Length() > 0)
		{
			filterLower.ToLower();
			hasFilter = true;
		}

		// Begin undo action
		bool manageAction = m_API.BeginEntityAction("Corridor Clearance");

		int deletedCorridor = 0;
		int deletedBuffer = 0;
		int skippedCount = 0;
		int sampleCount = pathSamples.Count();

		foreach (IEntity ent : entities)
		{
			if (!ent)
				continue;

			// Skip terrain entity if configured
			if (m_bSkipTerrain && ent.IsInherited(GenericTerrainEntity))
				continue;

			// Get entity source for filtering and deletion
			IEntitySource src = m_API.EntityToSource(ent);
			if (!src)
				continue;

			// Name filter: case-insensitive contains check
			if (hasFilter)
			{
				string resName = src.GetResourceName();
				string resNameLower = resName;
				resNameLower.ToLower();
				if (resNameLower.IndexOf(filterLower) == -1)
				{
					skippedCount++;
					continue;
				}
			}

			// Get entity position
			vector entPos = ent.GetOrigin();

			// Find minimum distance to any path sample
			float minDist = 999999.0;
			for (int s = 0; s < sampleCount; s++)
			{
				float d = vector.DistanceXZ(entPos, pathSamples[s]);
				if (d < minDist)
					minDist = d;
			}

			// Determine if entity should be deleted
			if (minDist <= halfWidth)
			{
				// Inside corridor: always delete
				m_API.DeleteEntity(src);
				deletedCorridor++;
			}
			else if (minDist <= totalWidth && m_fBufferZone > 0)
			{
				// Inside buffer zone: delete with probability based on thinning percent
				float roll = Math.RandomFloat(0, 100);
				if (roll < m_iBufferThinPercent)
				{
					m_API.DeleteEntity(src);
					deletedBuffer++;
				}
				else
				{
					skippedCount++;
				}
			}
			else
			{
				skippedCount++;
			}
		}

		if (manageAction)
			m_API.EndEntityAction();

		int totalDeleted = deletedCorridor + deletedBuffer;
		Log(string.Format("=== Complete! Deleted %1 entities (%2 corridor + %3 buffer), skipped %4 ===",
			totalDeleted, deletedCorridor, deletedBuffer, skippedCount));
	}

	//==============================================================================================
	// LOGGING
	//==============================================================================================
	protected void Log(string message, LogLevel level = LogLevel.NORMAL)
	{
		int minVerb = 1;
		if (level == LogLevel.VERBOSE)
			minVerb = 2;
		TerrainUtils.Log("CorridorClearance", message, m_iVerbosity, minVerb, level);
	}

	protected void LogVerbose(string message)
	{
		TerrainUtils.Log("CorridorClearance", message, m_iVerbosity, 2);
	}
}

#endif // WORKBENCH
