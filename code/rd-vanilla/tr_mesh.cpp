/*
===========================================================================
Copyright (C) 1999 - 2005, Id Software, Inc.
Copyright (C) 2000 - 2013, Raven Software, Inc.
Copyright (C) 2001 - 2013, Activision, Inc.
Copyright (C) 2005 - 2015, ioquake3 contributors
Copyright (C) 2013 - 2015, OpenJK contributors

This file is part of the OpenJK source code.

OpenJK is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License version 2 as
published by the Free Software Foundation.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, see <http://www.gnu.org/licenses/>.
===========================================================================
*/

// tr_mesh.c: triangle model functions

#include "../server/exe_headers.h"

#include "tr_local.h"
#include "qcommon/matcomp.h"

float ProjectRadius( float r, vec3_t location )
{
	float pr;
	float dist;
	float c;
	vec3_t	p;
	float width;
	float depth;

	c = DotProduct( tr.viewParms.ori.axis[0], tr.viewParms.ori.origin );
	dist = DotProduct( tr.viewParms.ori.axis[0], location ) - c;

	if ( dist <= 0 )
		return 0;

	p[0] = 0;
	p[1] = Q_fabs( r );
	p[2] = -dist;

	width = p[0] * tr.viewParms.projectionMatrix[1] +
		           p[1] * tr.viewParms.projectionMatrix[5] +
				   p[2] * tr.viewParms.projectionMatrix[9] +
				   tr.viewParms.projectionMatrix[13];

	depth = p[0] * tr.viewParms.projectionMatrix[3] +
		           p[1] * tr.viewParms.projectionMatrix[7] +
				   p[2] * tr.viewParms.projectionMatrix[11] +
				   tr.viewParms.projectionMatrix[15];

	pr = width / depth;

	if ( pr > 1.0f )
		pr = 1.0f;

	return pr;
}

/*
=============
R_CullModel
=============
*/
static int R_CullModel( md3Header_t *header, trRefEntity_t *ent ) {
	vec3_t		bounds[2];
	md3Frame_t	*oldFrame, *newFrame;
	int			i;

	// compute frame pointers
	newFrame = ( md3Frame_t * ) ( ( byte * ) header + header->ofsFrames ) + ent->e.frame;
	oldFrame = ( md3Frame_t * ) ( ( byte * ) header + header->ofsFrames ) + ent->e.oldframe;

	// cull bounding sphere ONLY if this is not an upscaled entity
	if ( !ent->e.nonNormalizedAxes )
	{
		if ( ent->e.frame == ent->e.oldframe )
		{
			switch ( R_CullLocalPointAndRadius( newFrame->localOrigin, newFrame->radius ) )
			{
			case CULL_OUT:
				tr.pc.c_sphere_cull_md3_out++;
				return CULL_OUT;

			case CULL_IN:
				tr.pc.c_sphere_cull_md3_in++;
				return CULL_IN;

			case CULL_CLIP:
				tr.pc.c_sphere_cull_md3_clip++;
				break;
			}
		}
		else
		{
			int sphereCull, sphereCullB;

			sphereCull  = R_CullLocalPointAndRadius( newFrame->localOrigin, newFrame->radius );
			if ( newFrame == oldFrame ) {
				sphereCullB = sphereCull;
			} else {
				sphereCullB = R_CullLocalPointAndRadius( oldFrame->localOrigin, oldFrame->radius );
			}

			if ( sphereCull == sphereCullB )
			{
				if ( sphereCull == CULL_OUT )
				{
					tr.pc.c_sphere_cull_md3_out++;
					return CULL_OUT;
				}
				else if ( sphereCull == CULL_IN )
				{
					tr.pc.c_sphere_cull_md3_in++;
					return CULL_IN;
				}
				else
				{
					tr.pc.c_sphere_cull_md3_clip++;
				}
			}
		}
	}

	// calculate a bounding box in the current coordinate system
	for (i = 0 ; i < 3 ; i++) {
		bounds[0][i] = oldFrame->bounds[0][i] < newFrame->bounds[0][i] ? oldFrame->bounds[0][i] : newFrame->bounds[0][i];
		bounds[1][i] = oldFrame->bounds[1][i] > newFrame->bounds[1][i] ? oldFrame->bounds[1][i] : newFrame->bounds[1][i];
	}

	switch ( R_CullLocalBox( bounds ) )
	{
	case CULL_IN:
		tr.pc.c_box_cull_md3_in++;
		return CULL_IN;
	case CULL_CLIP:
		tr.pc.c_box_cull_md3_clip++;
		return CULL_CLIP;
	case CULL_OUT:
	default:
		tr.pc.c_box_cull_md3_out++;
		return CULL_OUT;
	}
}

/*
=================
RE_GetModelBounds

  Returns the bounds of the current model
  (qhandle_t)hModel and (int)frame need to be set
=================
*/

void RE_GetModelBounds(refEntity_t *refEnt, vec3_t bounds1, vec3_t bounds2)
{
	md3Frame_t		*frame;
	md3Header_t		*header;
	model_t			*model;

	assert(refEnt);

	model = R_GetModelByHandle( refEnt->hModel );
	assert(model);
	header = model->md3[0];
	assert(header);
	frame = ( md3Frame_t * ) ( ( byte * ) header + header->ofsFrames ) + refEnt->frame;
	assert(frame);

	VectorCopy(frame->bounds[0], bounds1);
	VectorCopy(frame->bounds[1], bounds2);
}

/*
=================
R_ComputeLOD

=================
*/
static int R_ComputeLOD( trRefEntity_t *ent ) {
	float radius;
	float flod;
	float projectedRadius;
	int		lod;

	if ( tr.currentModel->numLods < 2 )
	{	// model has only 1 LOD level, skip computations and bias
		return(0);
	}

	// multiple LODs exist, so compute projected bounding sphere
	// and use that as a criteria for selecting LOD
//	if ( tr.currentModel->md3[0] )
	{	//normal md3
		md3Frame_t *frame;
		frame = ( md3Frame_t * ) ( ( ( unsigned char * ) tr.currentModel->md3[0] ) + tr.currentModel->md3[0]->ofsFrames );
		frame += ent->e.frame;
		radius = RadiusFromBounds( frame->bounds[0], frame->bounds[1] );
	}

	if ( ( projectedRadius = ProjectRadius( radius, ent->e.origin ) ) != 0 )
	{
		flod = 1.0f - projectedRadius * r_lodscale->value;
		flod *= tr.currentModel->numLods;
	}
	else
	{	// object intersects near view plane, e.g. view weapon
		flod = 0;
	}

	lod = Q_ftol( flod );

	if ( lod < 0 ) {
		lod = 0;
	} else if ( lod >= tr.currentModel->numLods ) {
		lod = tr.currentModel->numLods - 1;
	}

	lod += r_lodbias->integer;
	if ( lod >= tr.currentModel->numLods )
		lod = tr.currentModel->numLods - 1;
	if ( lod < 0 )
		lod = 0;

	return lod;
}

/*
=================
R_ComputeFogNum

=================
*/
static int R_ComputeFogNum( md3Header_t *header, trRefEntity_t *ent ) {
	int				i;
	fog_t			*fog;
	md3Frame_t		*md3Frame;
	vec3_t			localOrigin;

	if ( tr.refdef.rdflags & RDF_NOWORLDMODEL ) {
		return 0;
	}

	if ( tr.refdef.doLAGoggles )
	{
		return tr.world->numfogs;
	}


	// FIXME: non-normalized axis issues
	md3Frame = ( md3Frame_t * ) ( ( byte * ) header + header->ofsFrames ) + ent->e.frame;
	VectorAdd( ent->e.origin, md3Frame->localOrigin, localOrigin );

	int partialFog = 0;
	for ( i = 1 ; i < tr.world->numfogs ; i++ ) {
		fog = &tr.world->fogs[i];
		if ( localOrigin[0] - md3Frame->radius >= fog->bounds[0][0]
			&& localOrigin[0] + md3Frame->radius <= fog->bounds[1][0]
			&& localOrigin[1] - md3Frame->radius >= fog->bounds[0][1]
			&& localOrigin[1] + md3Frame->radius <= fog->bounds[1][1]
			&& localOrigin[2] - md3Frame->radius >= fog->bounds[0][2]
			&& localOrigin[2] + md3Frame->radius <= fog->bounds[1][2] )
		{//totally inside it
			return i;
			break;
		}
		if ( ( localOrigin[0] - md3Frame->radius >= fog->bounds[0][0] && localOrigin[1] - md3Frame->radius >= fog->bounds[0][1] && localOrigin[2] - md3Frame->radius >= fog->bounds[0][2] &&
				localOrigin[0] - md3Frame->radius <= fog->bounds[1][0] && localOrigin[1] - md3Frame->radius <= fog->bounds[1][1] && localOrigin[2] - md3Frame->radius <= fog->bounds[1][2]) ||
			( localOrigin[0] + md3Frame->radius >= fog->bounds[0][0] && localOrigin[1] + md3Frame->radius >= fog->bounds[0][1] && localOrigin[2] + md3Frame->radius >= fog->bounds[0][2] &&
				localOrigin[0] + md3Frame->radius <= fog->bounds[1][0] && localOrigin[1] + md3Frame->radius <= fog->bounds[1][1] && localOrigin[2] + md3Frame->radius <= fog->bounds[1][2] ) )
		{//partially inside it
			if ( tr.refdef.fogIndex == i || R_FogParmsMatch( tr.refdef.fogIndex, i ) )
			{//take new one only if it's the same one that the viewpoint is in
				return i;
				break;
			}
			else if ( !partialFog )
			{//first partialFog
				partialFog = i;
			}
		}
	}
	//if all else fails, return the first partialFog
	return partialFog;
}

#ifdef __amigaos__
/*
=============================================================================

AmigaOS port: models that never move (misc_model_static, RF_AMIGASTATIC)

A map has hundreds of them (yavin1b: 270 trees, rocks and tufts of grass) and
each surface of each was a batch of its own: 470 of the 540 batches of a
frame there, some twenty vertexes each, every one with its own matrix, state
changes and draw call. Here the vertexes of such a model are made once, in
world space and with their lighting (what RB_CalcDiffuseColor would give
without dynamic lights), and the surfaces are added as surfaces of the world:
all with the same shader are one batch. The dynamic lights no longer light
these models. r_amigastatic 0 turns it off.

=============================================================================
*/

#define AMIGASTATIC_HASH	1024

typedef struct amigaStaticInst_s {
	struct amigaStaticInst_s	*next;
	qhandle_t			hModel;
	qhandle_t			customShader, customSkin;
	int					skinNum, frame;
	vec3_t				origin;
	vec3_t				axis[3];
	int					numSurfaces[MD3_MAX_LODS];
	srfAmigaStatic_t	*surfs[MD3_MAX_LODS];
} amigaStaticInst_t;

static amigaStaticInst_t	*amigaStaticHash[AMIGASTATIC_HASH];
static int					amigaStaticInsts, amigaStaticSurfs, amigaStaticVerts;

void R_AmigaStaticReset( void ) {
	memset( amigaStaticHash, 0, sizeof( amigaStaticHash ) );
	amigaStaticInsts = amigaStaticSurfs = amigaStaticVerts = 0;
#ifdef AMIGA_VULKAN
	R_AmigaWorldReset();
	vk_glStaticReset();
#endif
}

static amigaStaticInst_t *R_AmigaStaticInstance( const trRefEntity_t *ent ) {
	const refEntity_t	*e = &ent->e;
	amigaStaticInst_t	*inst;
	unsigned int		hash;
	union { float f; unsigned int u; } a, b, c;

	a.f = e->origin[0];
	b.f = e->origin[1];
	c.f = e->origin[2];
	hash = ( a.u ^ ( b.u >> 3 ) ^ ( c.u >> 6 ) ^ ( a.u >> 13 ) ^ ( b.u >> 17 ) ^ (unsigned int)e->hModel ) & ( AMIGASTATIC_HASH - 1 );

	for ( inst = amigaStaticHash[hash]; inst; inst = inst->next ) {
		if ( inst->hModel == e->hModel && inst->frame == e->frame
			&& inst->customShader == e->customShader && inst->customSkin == e->customSkin && inst->skinNum == e->skinNum
			&& VectorCompare( inst->origin, e->origin )
			&& VectorCompare( inst->axis[0], e->axis[0] ) && VectorCompare( inst->axis[1], e->axis[1] )
			&& VectorCompare( inst->axis[2], e->axis[2] ) ) {
			return inst;
		}
	}
	if ( amigaStaticInsts >= 4096 ) {
		return NULL;		// something marked static that is not
	}
	inst = (amigaStaticInst_t *)R_Hunk_Alloc( sizeof( *inst ), qtrue );
	inst->hModel = e->hModel;
	inst->frame = e->frame;
	inst->customShader = e->customShader;
	inst->customSkin = e->customSkin;
	inst->skinNum = e->skinNum;
	VectorCopy( e->origin, inst->origin );
	VectorCopy( e->axis[0], inst->axis[0] );
	VectorCopy( e->axis[1], inst->axis[1] );
	VectorCopy( e->axis[2], inst->axis[2] );
	inst->next = amigaStaticHash[hash];
	amigaStaticHash[hash] = inst;
	amigaStaticInsts++;
	return inst;
}

// Shaders whose colours or coordinates come from the entity cannot be drawn
// as part of the world.
static qboolean R_AmigaStaticShader( const shader_t *shader ) {
	int		i;

	if ( shader->sky || shader == tr.defaultShader || !shader->stages ) {
		return qfalse;
	}
	for ( i = 0; i < shader->numUnfoggedPasses && i < MAX_SHADER_STAGES; i++ ) {	// (the array ends there)
		const shaderStage_t *stage = &shader->stages[i];

		if ( !stage->active ) {
			break;
		}
		if ( stage->rgbGen == CGEN_LIGHTING_DIFFUSE_ENTITY || stage->rgbGen == CGEN_ENTITY
			|| stage->rgbGen == CGEN_ONE_MINUS_ENTITY || stage->alphaGen == AGEN_ENTITY
			|| stage->alphaGen == AGEN_ONE_MINUS_ENTITY ) {
			return qfalse;
		}
	}
	return qtrue;
}

// The lit, world space copy of a surface of the entity's model; NULL when it
// has to be drawn the usual way.
static srfAmigaStatic_t *R_AmigaStaticSurface( amigaStaticInst_t *inst, int lod, const md3Header_t *header, int num,
											   const md3Surface_t *surface, const shader_t *shader, trRefEntity_t *ent ) {
	srfAmigaStatic_t	*srf;
	const short			*in;
	const float			*st;
	const int			*triangles;
	float				*xyz, *normal;
	byte				*color;
	int					i, j, numVerts, numIndexes, savedDlights;
	byte				*mem;

	if ( !inst->surfs[lod] ) {
		inst->numSurfaces[lod] = header->numSurfaces;
		inst->surfs[lod] = (srfAmigaStatic_t *)R_Hunk_Alloc( header->numSurfaces * sizeof( srfAmigaStatic_t ), qtrue );
	}
	if ( num >= inst->numSurfaces[lod] ) {
		return NULL;
	}
	srf = &inst->surfs[lod][num];
	if ( srf->surfaceType == SF_AMIGASTATIC ) {
		return srf;
	}
	if ( srf->surfaceType == SF_SKIP ) {
		return NULL;
	}

	numVerts = surface->numVerts;
	numIndexes = surface->numTriangles * 3;
	if ( !R_AmigaStaticShader( shader ) || numVerts <= 0 || numIndexes <= 0
		|| numVerts >= SHADER_MAX_VERTEXES / 2 || numIndexes >= SHADER_MAX_INDEXES / 2 ) {
		srf->surfaceType = SF_SKIP;
		return NULL;
	}

	// the lighting of the place, without the dynamic lights of this frame
	savedDlights = tr.refdef.num_dlights;
	tr.refdef.num_dlights = 0;
	ent->lightingCalculated = qfalse;
	R_SetupEntityLighting( &tr.refdef, ent );
	tr.refdef.num_dlights = savedDlights;

	mem = (byte *)R_Hunk_Alloc( numVerts * ( 8 * sizeof( float ) + 4 ) + numIndexes * sizeof( glIndex_t ), qfalse );
	srf->xyz = (float *)mem;
	srf->normal = srf->xyz + numVerts * 3;
	srf->st = srf->normal + numVerts * 3;
	srf->indexes = (glIndex_t *)( srf->st + numVerts * 2 );
	srf->colors = (byte *)( srf->indexes + numIndexes );
	srf->numVerts = numVerts;
	srf->numIndexes = numIndexes;
	srf->gpuFirst = -1;
	srf->gpuIndexes = NULL;

	triangles = (const int *)( (const byte *)surface + surface->ofsTriangles );
	for ( i = 0; i < numIndexes; i++ ) {
		srf->indexes[i] = triangles[i];
	}
	st = (const float *)( (const byte *)surface + surface->ofsSt );
	memcpy( srf->st, st, numVerts * 2 * sizeof( float ) );

	in = (const short *)( (const byte *)surface + surface->ofsXyzNormals ) + ent->e.frame * numVerts * 4;
	xyz = srf->xyz;
	normal = srf->normal;
	color = srf->colors;
	for ( i = 0; i < numVerts; i++, in += 4, xyz += 3, normal += 3, color += 4 ) {
		vec3_t		v, n;
		unsigned	lat, lng;
		float		incoming;

		v[0] = in[0] * MD3_XYZ_SCALE;
		v[1] = in[1] * MD3_XYZ_SCALE;
		v[2] = in[2] * MD3_XYZ_SCALE;
		xyz[0] = ent->e.origin[0] + v[0] * ent->e.axis[0][0] + v[1] * ent->e.axis[1][0] + v[2] * ent->e.axis[2][0];
		xyz[1] = ent->e.origin[1] + v[0] * ent->e.axis[0][1] + v[1] * ent->e.axis[1][1] + v[2] * ent->e.axis[2][1];
		xyz[2] = ent->e.origin[2] + v[0] * ent->e.axis[0][2] + v[1] * ent->e.axis[1][2] + v[2] * ent->e.axis[2][2];

		lat = ( in[3] >> 8 ) & 0xff;
		lng = ( in[3] & 0xff );
		lat *= ( FUNCTABLE_SIZE / 256 );
		lng *= ( FUNCTABLE_SIZE / 256 );
		n[0] = tr.sinTable[( lat + ( FUNCTABLE_SIZE / 4 ) ) & FUNCTABLE_MASK] * tr.sinTable[lng];
		n[1] = tr.sinTable[lat] * tr.sinTable[lng];
		n[2] = tr.sinTable[( lng + ( FUNCTABLE_SIZE / 4 ) ) & FUNCTABLE_MASK];
		normal[0] = n[0] * ent->e.axis[0][0] + n[1] * ent->e.axis[1][0] + n[2] * ent->e.axis[2][0];
		normal[1] = n[0] * ent->e.axis[0][1] + n[1] * ent->e.axis[1][1] + n[2] * ent->e.axis[2][1];
		normal[2] = n[0] * ent->e.axis[0][2] + n[1] * ent->e.axis[1][2] + n[2] * ent->e.axis[2][2];
		VectorNormalize( normal );

		// RB_CalcDiffuseColor
		incoming = DotProduct( n, ent->lightDir );
		if ( incoming <= 0 ) {
			*(int *)color = ent->ambientLightInt;
		} else {
			for ( j = 0; j < 3; j++ ) {
				int c = Q_ftol( ent->ambientLight[j] + incoming * ent->directedLight[j] );

				color[j] = c > 255 ? 255 : c;
			}
			color[3] = 255;
		}
	}

#ifdef AMIGA_VULKAN
	if ( R_AmigaGpuShader( shader, qtrue ) ) {
		const int first = vk_glStaticAlloc( numVerts );

		if ( first >= 0 ) {
			for ( i = 0; i < numVerts; i++ ) {
				vk_glStaticVertex( first + i, srf->xyz + i * 3, srf->colors + i * 4, srf->st + i * 2, NULL );
			}
			srf->gpuFirst = first;
		}
	}
#endif
	srf->surfaceType = SF_AMIGASTATIC;
	amigaStaticSurfs++;
	amigaStaticVerts += numVerts;
	if ( r_amigastatic->integer & 4 ) {
		ri.Printf( PRINT_ALL, "static model surface %d: %d models, %d vertexes (%s, %s)\n", amigaStaticSurfs,
			amigaStaticInsts, amigaStaticVerts, tr.currentModel->name, shader->name );
	}
	return srf;
}
#endif

/*
=================
R_AddMD3Surfaces

=================
*/
void R_AddMD3Surfaces( trRefEntity_t *ent ) {
	int				i;
	md3Header_t		*header = 0;
	md3Surface_t	*surface = 0;
	md3Shader_t		*md3Shader = 0;
	shader_t		*shader = 0;
	shader_t		*main_shader = 0;
	int				cull;
	int				lod;
	int				fogNum;
	qboolean		personalModel;

	// don't add third_person objects if not in a portal
	personalModel = (qboolean)((ent->e.renderfx & RF_THIRD_PERSON) && !tr.viewParms.isPortal);

	if ( ent->e.renderfx & RF_CAP_FRAMES) {
		if (ent->e.frame > tr.currentModel->md3[0]->numFrames-1)
			ent->e.frame = tr.currentModel->md3[0]->numFrames-1;
		if (ent->e.oldframe > tr.currentModel->md3[0]->numFrames-1)
			ent->e.oldframe = tr.currentModel->md3[0]->numFrames-1;
	}
	else if ( ent->e.renderfx & RF_WRAP_FRAMES ) {
		ent->e.frame %= tr.currentModel->md3[0]->numFrames;
		ent->e.oldframe %= tr.currentModel->md3[0]->numFrames;
	}

	//
	// Validate the frames so there is no chance of a crash.
	// This will write directly into the entity structure, so
	// when the surfaces are rendered, they don't need to be
	// range checked again.
	//
	if ( (ent->e.frame >= tr.currentModel->md3[0]->numFrames)
		|| (ent->e.frame < 0)
		|| (ent->e.oldframe >= tr.currentModel->md3[0]->numFrames)
		|| (ent->e.oldframe < 0) )
	{
			ri.Printf (PRINT_ALL, "R_AddMD3Surfaces: no such frame %d to %d for '%s'\n",
				ent->e.oldframe, ent->e.frame,
				tr.currentModel->name );
			ent->e.frame = 0;
			ent->e.oldframe = 0;
	}

	//
	// compute LOD
	//
	lod = R_ComputeLOD( ent );

	header = tr.currentModel->md3[lod];

	//
	// cull the entire model if merged bounding box of both frames
	// is outside the view frustum.
	//
	cull = R_CullModel ( header, ent );
	if ( cull == CULL_OUT ) {
		return;
	}

	//
	// set up lighting now that we know we aren't culled
	//
#ifdef __amigaos__
	amigaStaticInst_t *amigaInst = NULL;

	if ( ( ent->e.renderfx & RF_AMIGASTATIC ) && ( r_amigastatic->integer & 1 ) && !personalModel
		&& ent->e.frame == ent->e.oldframe && tr.currentEntityNum != REFENTITYNUM_WORLD ) {
		amigaInst = R_AmigaStaticInstance( ent );
	}
	// (the lighting is set up below, for the surfaces that need it)
	if ( !amigaInst || r_shadows->integer > 1 )
#endif
	if ( !personalModel || r_shadows->integer > 1 ) {
		R_SetupEntityLighting( &tr.refdef, ent );
	}

	//
	// see if we are in a fog volume
	//
	fogNum = R_ComputeFogNum( header, ent );

	//
	// draw all surfaces
	//
	main_shader = R_GetShaderByHandle( ent->e.customShader );

	surface = (md3Surface_t *)( (byte *)header + header->ofsSurfaces );
	for ( i = 0 ; i < header->numSurfaces ; i++ ) {

		if ( ent->e.customShader ) {// a little more efficient
			shader = main_shader;
		} else if ( ent->e.customSkin > 0 && ent->e.customSkin < tr.numSkins ) {
			skin_t *skin;
			int		j;

			skin = R_GetSkinByHandle( ent->e.customSkin );

			// match the surface name to something in the skin file
			shader = tr.defaultShader;
			for ( j = 0 ; j < skin->numSurfaces ; j++ ) {
				// the names have both been lowercased
				if ( !strcmp( skin->surfaces[j]->name, surface->name ) ) {
					shader = skin->surfaces[j]->shader;
					break;
				}
			}
		} else if ( surface->numShaders <= 0 ) {
			shader = tr.defaultShader;
		} else {
			md3Shader = (md3Shader_t *) ( (byte *)surface + surface->ofsShaders );
			md3Shader += ent->e.skinNum % surface->numShaders;
			shader = tr.shaders[ md3Shader->shaderIndex ];
		}


		// we will add shadows even if the main object isn't visible in the view

		// stencil shadows can't do personal models unless I polyhedron clip
		if ( !personalModel
			&& r_shadows->integer == 2
			&& fogNum == 0
			&& (ent->e.renderfx & RF_SHADOW_PLANE )
			&& !(ent->e.renderfx & ( RF_NOSHADOW | RF_DEPTHHACK ) )
			&& shader->sort == SS_OPAQUE ) {
			R_AddDrawSurf( (surfaceType_t *)surface, tr.shadowShader, 0, qfalse );
		}

		// projection shadows work fine with personal models
		if ( r_shadows->integer == 3
			&& fogNum == 0
			&& (ent->e.renderfx & RF_SHADOW_PLANE )
			&& shader->sort == SS_OPAQUE ) {
			R_AddDrawSurf( (surfaceType_t *)surface, tr.projectionShadowShader, 0, qfalse );
		}

		// don't add third_person objects if not viewing through a portal
#ifdef __amigaos__
		if ( amigaInst && fogNum == 0 ) {
			srfAmigaStatic_t *srf = R_AmigaStaticSurface( amigaInst, lod, header, i, surface, shader, ent );

			if ( srf ) {
				const unsigned saved = tr.shiftedEntityNum;

				tr.shiftedEntityNum = REFENTITYNUM_WORLD << QSORT_REFENTITYNUM_SHIFT;
				R_AddDrawSurf( (surfaceType_t *)srf, shader, 0, qfalse );
				tr.shiftedEntityNum = saved;
			} else {
				R_SetupEntityLighting( &tr.refdef, ent );
				R_AddDrawSurf( (surfaceType_t *)surface, shader, fogNum, qfalse );
			}
		} else if ( !personalModel ) {
			if ( amigaInst ) {
				R_SetupEntityLighting( &tr.refdef, ent );
			}
			R_AddDrawSurf( (surfaceType_t *)surface, shader, fogNum, qfalse );
		}
#else
		if ( !personalModel ) {
			R_AddDrawSurf( (surfaceType_t *)surface, shader, fogNum, qfalse );
		}
#endif

		surface = (md3Surface_t *)( (byte *)surface + surface->ofsEnd );
	}

}

