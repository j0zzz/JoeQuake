/*
Copyright (C) 1996-2001 Id Software, Inc.
Copyright (C) 2002-2009 John Fitzgibbons and others
Copyright (C) 2007-2008 Kristian Duske
Copyright (C) 2010-2014 QuakeSpasm developers

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.
*/
//gl_fog.c -- global and volumetric fog

#include "quakedef.h"

//==============================================================================
//
//  GLOBAL FOG
//
//==============================================================================

#define DEFAULT_DENSITY 0.0
#define DEFAULT_GRAY 0.3

float fog_density;
float fog_red;
float fog_green;
float fog_blue;

float old_density;
float old_red;
float old_green;
float old_blue;

float fade_time; //duration of fade
float fade_done; //time when fade will be done

cvar_t	fog_override = { "fog_override", "0" };
qboolean OnChange_fog_custom(cvar_t* var, char* string);
cvar_t	fog_custom = { "fog_custom", "0 0 0 0", 0, OnChange_fog_custom };

fog_data_t fog_override_data;

/*
=============
Fog_Update

update internal variables
=============
*/
void Fog_Update (float density, float red, float green, float blue, float time)
{
	//save previous settings for fade
	if (time > 0)
	{
		//check for a fade in progress
		if (fade_done > cl.time)
		{
			float f;

			f = (fade_done - cl.time) / fade_time;
			old_density = f * old_density + (1.0 - f) * fog_density;
			old_red = f * old_red + (1.0 - f) * fog_red;
			old_green = f * old_green + (1.0 - f) * fog_green;
			old_blue = f * old_blue + (1.0 - f) * fog_blue;
		}
		else
		{
			old_density = fog_density;
			old_red = fog_red;
			old_green = fog_green;
			old_blue = fog_blue;
		}
	}

	fog_density = density;
	fog_red = red;
	fog_green = green;
	fog_blue = blue;
	fade_time = time;
	fade_done = cl.time + time;
}

/*
=============
Fog_ParseServerMessage

handle an SVC_FOG message from server
=============
*/
void Fog_ParseServerMessage (void)
{
	float density, red, green, blue, time;

	density = MSG_ReadByte() / 255.0;
	red = MSG_ReadByte() / 255.0;
	green = MSG_ReadByte() / 255.0;
	blue = MSG_ReadByte() / 255.0;
	time = max(0.0, MSG_ReadShort() / 100.0);

	Fog_Update (density, red, green, blue, time);
}

/*
=============
Fog_FogCommand_f

handle the 'fog' console command
=============
*/
void Fog_FogCommand_f (void)
{
	switch (Cmd_Argc())
	{
	default:
	case 1:
		Con_Printf("usage:\n");
		Con_Printf("   fog <density>\n");
		Con_Printf("   fog <red> <green> <blue>\n");
		Con_Printf("   fog <density> <red> <green> <blue>\n");
		Con_Printf("current values:\n");
		Con_Printf("   \"density\" is \"%f\"\n", fog_density);
		Con_Printf("   \"red\" is \"%f\"\n", fog_red);
		Con_Printf("   \"green\" is \"%f\"\n", fog_green);
		Con_Printf("   \"blue\" is \"%f\"\n", fog_blue);
		break;
	case 2:
		Fog_Update(max(0.0, atof(Cmd_Argv(1))),
				   fog_red,
				   fog_green,
				   fog_blue,
				   0.0);
		break;
	case 3: //TEST
		Fog_Update(max(0.0, atof(Cmd_Argv(1))),
				   fog_red,
				   fog_green,
				   fog_blue,
				   atof(Cmd_Argv(2)));
		break;
	case 4:
		Fog_Update(fog_density,
				   bound(0.0, atof(Cmd_Argv(1)), 1.0),
				   bound(0.0, atof(Cmd_Argv(2)), 1.0),
				   bound(0.0, atof(Cmd_Argv(3)), 1.0),
				   0.0);
		break;
	case 5:
		Fog_Update(max(0.0, atof(Cmd_Argv(1))),
				   bound(0.0, atof(Cmd_Argv(2)), 1.0),
				   bound(0.0, atof(Cmd_Argv(3)), 1.0),
				   bound(0.0, atof(Cmd_Argv(4)), 1.0),
				   0.0);
		break;
	case 6: //TEST
		Fog_Update(max(0.0, atof(Cmd_Argv(1))),
				   bound(0.0, atof(Cmd_Argv(2)), 1.0),
				   bound(0.0, atof(Cmd_Argv(3)), 1.0),
				   bound(0.0, atof(Cmd_Argv(4)), 1.0),
				   atof(Cmd_Argv(5)));
		break;
	}
}

/*
=============
Fog_ParseWorldspawn

called at map load
=============
*/
void Fog_ParseWorldspawn (void)
{
	char key[128], value[4096], *data;

	//initially no fog
	fog_density = DEFAULT_DENSITY;
	fog_red = DEFAULT_GRAY;
	fog_green = DEFAULT_GRAY;
	fog_blue = DEFAULT_GRAY;

	old_density = DEFAULT_DENSITY;
	old_red = DEFAULT_GRAY;
	old_green = DEFAULT_GRAY;
	old_blue = DEFAULT_GRAY;

	fade_time = 0.0;
	fade_done = 0.0;

	data = COM_Parse(cl.worldmodel->entities);
	if (!data)
		return; // error
	if (com_token[0] != '{')
		return; // error
	while (1)
	{
		data = COM_Parse(data);
		if (!data)
			return; // error
		if (com_token[0] == '}')
			break; // end of worldspawn
		if (com_token[0] == '_')
			strcpy(key, com_token + 1);
		else
			strcpy(key, com_token);
		while (key[strlen(key)-1] == ' ') // remove trailing spaces
			key[strlen(key)-1] = 0;
		data = COM_ParseEx(data, CPE_ALLOWTRUNC);
		if (!data)
			return; // error
		strcpy(value, com_token);

		if (!strcmp("fog", key))
		{
			sscanf(value, "%f %f %f %f", &fog_density, &fog_red, &fog_green, &fog_blue);
			fog_density = max(0.0, fog_density);
			fog_red = bound(0.0, fog_red, 1.0);
			fog_green = bound(0.0, fog_green, 1.0);
			fog_blue = bound(0.0, fog_blue, 1.0);
		}
	}
}

/*
=============
Fog_IsWaterFog

returns true if waterfog needs to be drawn
=============
*/
qboolean Fog_IsWaterFog(void)
{
	return gl_waterfog.value && r_viewleaf->contents != CONTENTS_EMPTY && r_viewleaf->contents != CONTENTS_SOLID;
}

//==============================================================================
//
//  WATERFOG COLOR
//
//  joe: The bsp doesn't tell which texture belongs to a liquid volume, so it's
//  worked out at map load. Leafs touching a liquid surface take the texture of
//  that surface, and then pass it on to the submerged leafs connected to them.
//
//==============================================================================

#define MAX_FOG_WINDING		72
#define FOG_WINDING_EPSILON	0.1

typedef struct
{
	int		numpoints;
	vec3_t	points[MAX_FOG_WINDING];
} fogwinding_t;

typedef struct
{
	texture_t	*texture;	// NULL if unknown
	float		area;		// size of the biggest liquid surface touching the leaf
} leafliquid_t;

static leafliquid_t	*leaf_liquids;		// indexed by leaf number
static int			num_leaf_liquids;
static int			*leaf_queue;
static int			leaf_queue_tail;

/*
=============
Fog_LiquidContents

returns the liquid type of a leaf, or CONTENTS_EMPTY if it's not a liquid
=============
*/
static int Fog_LiquidContents (int contents)
{
	if (contents == CONTENTS_LAVA || contents == CONTENTS_SLIME)
		return contents;
	if (contents == CONTENTS_EMPTY || contents == CONTENTS_SOLID || contents == CONTENTS_SKY)
		return CONTENTS_EMPTY;
	return CONTENTS_WATER;	// includes currents
}

/*
=============
Fog_ClipWinding

keeps the part of the winding which is on the given side of the plane.
returns false if nothing remains
=============
*/
static qboolean Fog_ClipWinding (fogwinding_t *in, mplane_t *plane, int side, fogwinding_t *out)
{
	int		i, j;
	float	d1, d2, frac, *p1, *p2;
	qboolean	inside = false;

	out->numpoints = 0;
	for (i = 0; i < in->numpoints; i++)
	{
		p1 = in->points[i];
		p2 = in->points[(i + 1) % in->numpoints];
		d1 = PlaneDiff(p1, plane);
		d2 = PlaneDiff(p2, plane);
		if (side)
		{
			d1 = -d1;
			d2 = -d2;
		}

		if (d1 > FOG_WINDING_EPSILON)
			inside = true;

		if (out->numpoints > MAX_FOG_WINDING - 2)
			return false;

		if (d1 >= 0)
		{
			VectorCopy(p1, out->points[out->numpoints]);
			out->numpoints++;
		}
		if ((d1 > 0 && d2 < 0) || (d1 < 0 && d2 > 0))
		{
			frac = d1 / (d1 - d2);
			for (j = 0; j < 3; j++)
				out->points[out->numpoints][j] = p1[j] + frac * (p2[j] - p1[j]);
			out->numpoints++;
		}
	}

	return inside && out->numpoints >= 3;
}

/*
=============
Fog_WindingArea
=============
*/
static float Fog_WindingArea (fogwinding_t *w)
{
	int		i;
	float	area = 0;
	vec3_t	v1, v2, cross;

	for (i = 2; i < w->numpoints; i++)
	{
		VectorSubtract(w->points[i - 1], w->points[0], v1);
		VectorSubtract(w->points[i], w->points[0], v2);
		CrossProduct(v1, v2, cross);
		area += 0.5 * VectorLength(cross);
	}

	return area;
}

/*
=============
Fog_SpreadWinding

finds all the leafs touching the winding, and gives them the texture if they
contain the right liquid. If surface is true, then the winding is a liquid
surface and the biggest one wins, otherwise only new leafs are changed.
normal is the direction to look at from the winding, NULL means both
=============
*/
static void Fog_SpreadWinding (mnode_t *node, fogwinding_t *w, float *normal, int contents, texture_t *texture, qboolean surface)
{
	int			i, leafnum;
	float		d, mindist, maxdist, area;
	fogwinding_t	clipped;
	leafliquid_t	*liquid;

	while (node->contents >= 0)
	{
		mindist = 999999;
		maxdist = -999999;
		for (i = 0; i < w->numpoints; i++)
		{
			d = PlaneDiff(w->points[i], node->plane);
			mindist = min(mindist, d);
			maxdist = max(maxdist, d);
		}

		if (mindist >= -FOG_WINDING_EPSILON && maxdist <= FOG_WINDING_EPSILON)
		{
			// the winding lies on the plane
			if (normal)
			{
				node = node->children[DotProduct(normal, node->plane->normal) > 0 ? 0 : 1];
			}
			else
			{
				Fog_SpreadWinding (node->children[0], w, normal, contents, texture, surface);
				node = node->children[1];
			}
		}
		else if (mindist >= -FOG_WINDING_EPSILON)
		{
			node = node->children[0];
		}
		else if (maxdist <= FOG_WINDING_EPSILON)
		{
			node = node->children[1];
		}
		else
		{
			if (Fog_ClipWinding (w, node->plane, 0, &clipped))
				Fog_SpreadWinding (node->children[0], &clipped, normal, contents, texture, surface);
			if (!Fog_ClipWinding (w, node->plane, 1, &clipped))
				return;
			Fog_SpreadWinding (node->children[1], &clipped, normal, contents, texture, surface);
			return;
		}
	}

	leafnum = (mleaf_t *)node - cl.worldmodel->leafs;
	if (leafnum >= num_leaf_liquids || Fog_LiquidContents (node->contents) != contents)
		return;

	liquid = &leaf_liquids[leafnum];
	if (!liquid->texture)
		leaf_queue[leaf_queue_tail++] = leafnum;
	else if (!surface)
		return;

	area = surface ? Fog_WindingArea (w) : 0;
	if (!liquid->texture || area > liquid->area)
	{
		liquid->texture = texture;
		liquid->area = area;
	}
}

/*
=============
Fog_SpreadLeaf

passes the texture of a leaf on to its neighbours
=============
*/
static void Fog_SpreadLeaf (int leafnum)
{
	int			i, side, cur;
	float		dist, extent, size;
	vec3_t		center, right, up, normal;
	mleaf_t		*leaf = &cl.worldmodel->leafs[leafnum];
	mnode_t		*node, *child, *node2, *child2;
	fogwinding_t	windings[2];

	size = 0;
	for (i = 0; i < 3; i++)
	{
		center[i] = (leaf->minmaxs[i] + leaf->minmaxs[3 + i]) * 0.5;
		size += leaf->minmaxs[3 + i] - leaf->minmaxs[i];
	}
	size += 16;

	// all sides of the leaf lie on the plane of one of its parent nodes
	for (child = (mnode_t *)leaf, node = leaf->parent; node; child = node, node = node->parent)
	{
		dist = PlaneDiff(center, node->plane);
		extent = 2;		// leaf bounds are rounded
		for (i = 0; i < 3; i++)
			extent += fabs(node->plane->normal[i]) * (leaf->minmaxs[3 + i] - leaf->minmaxs[i]) * 0.5;
		if (fabs(dist) > extent)
			continue;

		// make a big square on the plane, and cut it down to the side of the leaf
		side = (node->children[0] == child) ? 0 : 1;
		VectorCopy(node->plane->normal, normal);
		VectorClear(up);
		up[fabs(normal[2]) > 0.7 ? 0 : 2] = 1;
		CrossProduct(normal, up, right);
		VectorNormalize(right);
		CrossProduct(right, normal, up);

		cur = 0;
		windings[cur].numpoints = 4;
		for (i = 0; i < 3; i++)
		{
			float	c = center[i] - dist * normal[i];

			windings[cur].points[0][i] = c - size * right[i] - size * up[i];
			windings[cur].points[1][i] = c - size * right[i] + size * up[i];
			windings[cur].points[2][i] = c + size * right[i] + size * up[i];
			windings[cur].points[3][i] = c + size * right[i] - size * up[i];
		}

		for (child2 = (mnode_t *)leaf, node2 = leaf->parent; node2; child2 = node2, node2 = node2->parent)
		{
			if (node2 == node)
				continue;
			if (!Fog_ClipWinding (&windings[cur], node2->plane, node2->children[0] == child2 ? 0 : 1, &windings[!cur]))
				break;
			cur = !cur;
		}
		if (node2)
			continue;	// not a side of the leaf

		if (side == 0)
			VectorNegate(normal, normal);	// look away from the leaf
		Fog_SpreadWinding (node->children[!side], &windings[cur], normal, Fog_LiquidContents (leaf->contents), leaf_liquids[leafnum].texture, false);
	}
}

/*
=============
Fog_FindLeafLiquids

called at map load
=============
*/
static void Fog_FindLeafLiquids (void)
{
	int			i, j, e, contents, head;
	model_t		*model = cl.worldmodel;
	msurface_t	*surf;
	fogwinding_t	w;

	free (leaf_liquids);
	num_leaf_liquids = model->numleafs + 1;
	leaf_liquids = Q_calloc (num_leaf_liquids, sizeof(*leaf_liquids));
	leaf_queue = Q_malloc (num_leaf_liquids * sizeof(*leaf_queue));
	leaf_queue_tail = 0;

	surf = model->surfaces + model->firstmodelsurface;
	for (i = 0; i < model->nummodelsurfaces; i++, surf++)
	{
		if (!(surf->flags & SURF_DRAWTURB) || surf->numedges > MAX_FOG_WINDING)
			continue;

		if (surf->flags & SURF_DRAWLAVA)
			contents = CONTENTS_LAVA;
		else if (surf->flags & SURF_DRAWSLIME)
			contents = CONTENTS_SLIME;
		else
			contents = CONTENTS_WATER;

		w.numpoints = surf->numedges;
		for (j = 0; j < surf->numedges; j++)
		{
			e = model->surfedges[surf->firstedge + j];
			VectorCopy(model->vertexes[e >= 0 ? model->edges[e].v[0] : model->edges[-e].v[1]].position, w.points[j]);
		}
		Fog_SpreadWinding (model->nodes, &w, NULL, contents, surf->texinfo->texture, true);
	}

	for (head = 0; head < leaf_queue_tail; head++)
		Fog_SpreadLeaf (leaf_queue[head]);

	free (leaf_queue);
	leaf_queue = NULL;
}

static float lava[4] = { 1.0f, 0.314f, 0.0f, 0.5f };
static float slime[4] = { 0.039f, 0.738f, 0.333f, 0.5f };
static float water[4] = { 0.039f, 0.584f, 0.888f, 0.5f };

#define WATERFOG_FADE_SPEED		6.0		// higher is faster

static float waterfog_color[4];
static qboolean was_waterfog = false;	// true if the previous frame had waterfog

/*
=============
Fog_BoostLiquidColor

The average color of a liquid texture is too dark and dull for a fog, so it's
made more vivid, and as bright as the constant color (base) of the liquid type.
Averages which are nearly gray have no usable hue, those fade over to base
=============
*/
static void Fog_BoostLiquidColor (float *average, float *base, float *out)
{
	int		i;
	float	high, low, saturation, blend, luminance, scale, color[3];

	high = max(average[0], max(average[1], average[2]));
	low = min(average[0], min(average[1], average[2]));
	saturation = high > 0 ? (high - low) / high : 0;
	blend = bound(0, (saturation - 0.1) / 0.2, 1);
	if (blend == 0)
	{
		VectorCopy(base, out);
		return;
	}

	// take out half of the gray component
	for (i = 0; i < 3; i++)
		color[i] = average[i] - low * 0.5;

	luminance = 0.299 * color[0] + 0.587 * color[1] + 0.114 * color[2];
	scale = (0.299 * base[0] + 0.587 * base[1] + 0.114 * base[2]) / luminance;
	// don't get more glaring than base, and keep (almost) black liquids dark
	scale = min(scale, max(base[0], max(base[1], base[2])) / (high - low * 0.5));
	scale = min(scale, 16);

	for (i = 0; i < 3; i++)
		out[i] = base[i] + (color[i] * scale - base[i]) * blend;
}

/*
=============
Fog_UpdateWaterFogColor

called once per frame. The color comes from the texture of the liquid the view
is in, or from the constants above if the map has no surface for that liquid
=============
*/
static void Fog_UpdateWaterFogColor (void)
{
	texture_t	*texture;
	float		target[4], frac, *base;
	int			i, leafnum;

	if (!Fog_IsWaterFog())
	{
		was_waterfog = false;
		return;
	}

	leafnum = r_viewleaf - cl.worldmodel->leafs;
	texture = (leafnum < num_leaf_liquids) ? leaf_liquids[leafnum].texture : NULL;

	if (r_viewleaf->contents == CONTENTS_LAVA)
		base = lava;
	else if (r_viewleaf->contents == CONTENTS_SLIME)
		base = slime;
	else
		base = water;

	memcpy(target, base, sizeof(target));
	if (texture)
		Fog_BoostLiquidColor (texture->averagecolor, base, target);

	// use the color at once when submerging, but fade between two connected liquids
	frac = was_waterfog ? 1.0 - exp(-WATERFOG_FADE_SPEED * host_frametime) : 1.0;
	for (i = 0; i < 4; i++)
		waterfog_color[i] += (target[i] - waterfog_color[i]) * frac;

	was_waterfog = true;
}

/*
=============
Fog_GetColor

calculates fog color for this frame, taking into account fade times
=============
*/
float *Fog_GetColor (void)
{
	static float c[4];
	float	f;
	int		i;

	if (Fog_IsWaterFog())
	{
		return waterfog_color;
	}
	else
	{
		if (fog_override.value)
		{
			c[0] = fog_override_data.color[0];
			c[1] = fog_override_data.color[1];
			c[2] = fog_override_data.color[2];
			c[3] = 1.0;
		}
		else
		{
			if (fade_done > cl.time)
			{
				f = (fade_done - cl.time) / fade_time;
				c[0] = f * old_red + (1.0 - f) * fog_red;
				c[1] = f * old_green + (1.0 - f) * fog_green;
				c[2] = f * old_blue + (1.0 - f) * fog_blue;
				c[3] = 1.0;
			}
			else
			{
				c[0] = fog_red;
				c[1] = fog_green;
				c[2] = fog_blue;
				c[3] = 1.0;
			}
		}

		//find closest 24-bit RGB value, so solid-colored sky can match the fog perfectly
		for (i = 0; i < 3; i++)
			c[i] = (float)(Q_rint(c[i] * 255)) / 255.0f;

		return c;
	}
}

/*
=============
Fog_GetDensity

returns current density of fog
=============
*/
float Fog_GetDensity (void)
{
	float f;

	if (Fog_IsWaterFog())
		return 1.0;		// joe: this is a hack to force all the Fog_GetDensity > 0 conditions to be true
	else if (fog_override.value)
		return fog_override_data.density;
	else if (fade_done > cl.time)
	{
		f = (fade_done - cl.time) / fade_time;
		return f * old_density + (1.0 - f) * fog_density;
	}
	else
		return fog_density;
}

/*
=============
Fog_SetupFrame

called at the beginning of each frame

joe: moved waterfog handling code here. Fog in liquids, from FuhQuake
=============
*/
void Fog_SetupFrame (void)
{
	Fog_UpdateWaterFogColor ();

	fog_data.useWaterFog = Fog_IsWaterFog() ? (int)gl_waterfog.value : 0;
	fog_data.density = (Fog_IsWaterFog() && gl_waterfog.value == 2) ? 0.0002 + (0.0009 - 0.0002) * bound(0, gl_waterfog_density.value, 1) : Fog_GetDensity() / 64.0;
	fog_data.start = 150.0f;
	fog_data.end = 4250.0f - (4250.0f - 1536.0f) * bound(0, gl_waterfog_density.value, 1);
	memcpy(fog_data.color, Fog_GetColor(), sizeof(fog_data.color));

	glFogfv(GL_FOG_COLOR, fog_data.color);
	if (fog_data.useWaterFog == 2)
	{
		glFogi(GL_FOG_MODE, GL_EXP);
		glFogf(GL_FOG_DENSITY, fog_data.density);
	}
	else if (fog_data.useWaterFog == 1)
	{
		glFogi(GL_FOG_MODE, GL_LINEAR);
		glFogf(GL_FOG_START, fog_data.start);
		glFogf(GL_FOG_END, fog_data.end);
	}
	else
	{
		glFogi(GL_FOG_MODE, GL_EXP2);
		glFogf(GL_FOG_DENSITY, fog_data.density);
	}
}

/*
=============
Fog_EnableGFog

called before drawing stuff that should be fogged
=============
*/
void Fog_EnableGFog ()
{
	if (Fog_GetDensity() > 0)
		glEnable(GL_FOG);
}

/*
=============
Fog_DisableGFog

called after drawing stuff that should be fogged
=============
*/
void Fog_DisableGFog ()
{
	if (Fog_GetDensity() > 0)
		glDisable(GL_FOG);
}

/*
=============
Fog_StartAdditive

called before drawing stuff that is additive blended -- sets fog color to black
=============
*/
void Fog_StartAdditive (void)
{
	vec3_t color = { 0, 0, 0 };

	if (Fog_GetDensity() > 0)
		glFogfv(GL_FOG_COLOR, color);
}

/*
=============
Fog_StopAdditive

called after drawing stuff that is additive blended -- restores fog color
=============
*/
void Fog_StopAdditive (void)
{
	if (Fog_GetDensity() > 0)
		glFogfv(GL_FOG_COLOR, Fog_GetColor());
}

//==============================================================================
//
//  INIT
//
//==============================================================================

/*
=============
Fog_NewMap

called whenever a map is loaded
=============
*/
void Fog_NewMap (void)
{
	Fog_ParseWorldspawn (); //for global fog
	Fog_FindLeafLiquids (); //for waterfog
	was_waterfog = false;
}

void StringToFogData(char* s)
{
	Cmd_TokenizeString(s);
	if (Cmd_Argc() == 4)
	{
		fog_override_data.density = Q_atof(Cmd_Argv(0));
		fog_override_data.color[0] = Q_atof(Cmd_Argv(1));
		fog_override_data.color[1] = Q_atof(Cmd_Argv(2));
		fog_override_data.color[2] = Q_atof(Cmd_Argv(3));
	}
}

qboolean OnChange_fog_custom(cvar_t* var, char* string)
{
	StringToFogData(string);

	if (!fog_override.value)
		Con_DPrintf("Warning: fog is not overridden. To make custom fog active, set fog_override 1\n");

	return false;
}

void Fog_FogSet_f(void)
{
	Cvar_Set(&fog_custom, va("%f %f %f %f", fog_density, fog_red, fog_green, fog_blue));

	Con_Printf("fog_custom was set to the following:\n");
	Con_Printf("   \"density\" is \"%f\"\n", fog_density);
	Con_Printf("   \"red\" is \"%f\"\n", fog_red);
	Con_Printf("   \"green\" is \"%f\"\n", fog_green);
	Con_Printf("   \"blue\" is \"%f\"\n", fog_blue);
}

/*
=============
Fog_Init

called when quake initializes
=============
*/
void Fog_Init (void)
{
	Cvar_Register(&fog_override);
	Cvar_Register(&fog_custom);
	Cmd_AddCommand("fog", Fog_FogCommand_f);
	Cmd_AddCommand("fog_set", Fog_FogSet_f);

	//set up global fog
	fog_density = DEFAULT_DENSITY;
	fog_red = DEFAULT_GRAY;
	fog_green = DEFAULT_GRAY;
	fog_blue = DEFAULT_GRAY;

	Fog_SetupState ();
}

/*
=============
Fog_SetupState
 
ericw -- moved from Fog_Init, state that needs to be setup when a new context is created
=============
*/
void Fog_SetupState (void)
{
	glFogi(GL_FOG_MODE, GL_EXP2);
}
