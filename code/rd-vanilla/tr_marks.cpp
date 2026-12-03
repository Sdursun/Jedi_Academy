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

// tr_marks.c -- polygon projection on the world polygons

#include "../server/exe_headers.h"

#include "tr_local.h"

#define MAX_VERTS_ON_POLY		64

#define MARKER_OFFSET			0	// 1

/*
=============
R_ChopPolyBehindPlane

Out must have space for two more vertexes than in
=============
*/
#define	SIDE_FRONT	0
#define	SIDE_BACK	1
#define	SIDE_ON		2
static void R_ChopPolyBehindPlane( int numInPoints, vec3_t inPoints[MAX_VERTS_ON_POLY],
								   int *numOutPoints, vec3_t outPoints[MAX_VERTS_ON_POLY],
							vec3_t normal, vec_t dist, vec_t epsilon) {
	float		dists[MAX_VERTS_ON_POLY+4] = { 0 };
	int			sides[MAX_VERTS_ON_POLY+4] = { 0 };
	int			counts[3];
	float		dot;
	int			i, j;
	float		*p1, *p2, *clip;
	float		d;

	// don't clip if it might overflow
	if ( numInPoints >= MAX_VERTS_ON_POLY - 2 ) {
		*numOutPoints = 0;
		return;
	}

	counts[0] = counts[1] = counts[2] = 0;

	// determine sides for each point
	for ( i = 0 ; i < numInPoints ; i++ ) {
		dot = DotProduct( inPoints[i], normal );
		dot -= dist;
		dists[i] = dot;
		if ( dot > epsilon ) {
			sides[i] = SIDE_FRONT;
		} else if ( dot < -epsilon ) {
			sides[i] = SIDE_BACK;
		} else {
			sides[i] = SIDE_ON;
		}
		counts[sides[i]]++;
	}
	sides[i] = sides[0];
	dists[i] = dists[0];

	*numOutPoints = 0;

	if ( !counts[0] ) {
		return;
	}
	if ( !counts[1] ) {
		*numOutPoints = numInPoints;
		memcpy( outPoints, inPoints, numInPoints * sizeof(vec3_t) );
		return;
	}

	for ( i = 0 ; i < numInPoints ; i++ ) {
		p1 = inPoints[i];
		clip = outPoints[ *numOutPoints ];

		if ( sides[i] == SIDE_ON ) {
			VectorCopy( p1, clip );
			(*numOutPoints)++;
			continue;
		}

		if ( sides[i] == SIDE_FRONT ) {
			VectorCopy( p1, clip );
			(*numOutPoints)++;
			clip = outPoints[ *numOutPoints ];
		}

		if ( sides[i+1] == SIDE_ON || sides[i+1] == sides[i] ) {
			continue;
		}

		// generate a split point
		p2 = inPoints[ (i+1) % numInPoints ];

		d = dists[i] - dists[i+1];
		if ( d == 0 ) {
			dot = 0;
		} else {
			dot = dists[i] / d;
		}

		// clip xyz

		for (j=0 ; j<3 ; j++) {
			clip[j] = p1[j] + dot * ( p2[j] - p1[j] );
		}

		(*numOutPoints)++;
	}
}

/*
=================
R_BoxSurfaces_r

=================
*/
void R_BoxSurfaces_r(mnode_t *node, vec3_t mins, vec3_t maxs, surfaceType_t **list, int listsize, int *listlength, vec3_t dir) {

	int			s, c;
	msurface_t	*surf, **mark;

	// do the tail recursion in a loop
	while ( node->contents == -1 ) {
		s = BoxOnPlaneSide( mins, maxs, node->plane );
		if (s == 1) {
			node = node->children[0];
		} else if (s == 2) {
			node = node->children[1];
		} else {
			R_BoxSurfaces_r(node->children[0], mins, maxs, list, listsize, listlength, dir);
			node = node->children[1];
		}
	}

	// add the individual surfaces
	mark = node->firstmarksurface;
	c = node->nummarksurfaces;
	while (c--) {
		//
		if (*listlength >= listsize) break;
		//
		surf = *mark;

		// check if the surface has NOIMPACT or NOMARKS set
		if ( ( surf->shader->surfaceFlags & ( SURF_NOIMPACT | SURF_NOMARKS ) )
			|| ( surf->shader->contentFlags & CONTENTS_FOG ) ) {
			surf->viewCount = tr.viewCount;
		}
		// extra check for surfaces to avoid list overflows
		else if (*(surf->data) == SF_FACE) {
			// the face plane should go through the box
			s = BoxOnPlaneSide( mins, maxs, &(( srfSurfaceFace_t * ) surf->data)->plane );
			if (s == 1 || s == 2) {
				surf->viewCount = tr.viewCount;
			} else if (DotProduct((( srfSurfaceFace_t * ) surf->data)->plane.normal, dir) > -0.5) {
			// don't add faces that make sharp angles with the projection direction
				surf->viewCount = tr.viewCount;
			}
		}
		else if (*(surfaceType_t *) (surf->data) != SF_GRID
			&& *(surfaceType_t *) (surf->data) != SF_TRIANGLES )
		{
			surf->viewCount = tr.viewCount;
		}
		// check the viewCount because the surface may have
		// already been added if it spans multiple leafs
		if (surf->viewCount != tr.viewCount) {
			surf->viewCount = tr.viewCount;
			list[*listlength] = (surfaceType_t *) surf->data;
			(*listlength)++;
		}
		mark++;
	}
}

/*
=================
R_AddMarkFragments

=================
*/
void R_AddMarkFragments(int numClipPoints, vec3_t clipPoints[2][MAX_VERTS_ON_POLY],
				   int numPlanes, vec3_t *normals, float *dists,
				   int maxPoints, vec3_t pointBuffer,
				   int maxFragments, markFragment_t *fragmentBuffer,
				   int *returnedPoints, int *returnedFragments,
				   vec3_t mins, vec3_t maxs) {
	int pingPong, i;
	markFragment_t	*mf;

	// chop the surface by all the bounding planes of the to be projected polygon
	pingPong = 0;

	for ( i = 0 ; i < numPlanes ; i++ ) {

		R_ChopPolyBehindPlane( numClipPoints, clipPoints[pingPong],
						   &numClipPoints, clipPoints[!pingPong],
							normals[i], dists[i], 0.5 );
		pingPong ^= 1;
		if ( numClipPoints == 0 ) {
			break;
		}
	}
	// completely clipped away?
	if ( numClipPoints == 0 ) {
		return;
	}

	// add this fragment to the returned list
	if ( numClipPoints + (*returnedPoints) > maxPoints ) {
		return;	// not enough space for this polygon
	}
	/*
	// all the clip points should be within the bounding box
	for ( i = 0 ; i < numClipPoints ; i++ ) {
		int j;
		for ( j = 0 ; j < 3 ; j++ ) {
			if (clipPoints[pingPong][i][j] < mins[j] - 0.5) break;
			if (clipPoints[pingPong][i][j] > maxs[j] + 0.5) break;
		}
		if (j < 3) break;
	}
	if (i < numClipPoints) return;
	*/

	mf = fragmentBuffer + (*returnedFragments);
	mf->firstPoint = (*returnedPoints);
	mf->numPoints = numClipPoints;
	memcpy( pointBuffer + (*returnedPoints) * 3, clipPoints[pingPong], numClipPoints * sizeof(vec3_t) );

	(*returnedPoints) += numClipPoints;
	(*returnedFragments)++;
}

#ifdef __amigaos__
/* the outcode for R_MarkFragments (see there): fcmp and fScc (sets a byte
   to 0 or -1), no branches. gcc made the C version, (p[0] < mins[0]) | ...,
   a chain of fbcc, and taken branches are the expensive part on Emu68. */
static inline byte R_AmigaOutcode( const float *p, const float *mins, const float *maxs )
{
	int lt0, gt0, lt1, gt1, lt2, gt2;
	__asm__ ( "fmove.s (%6),%%fp0\n\t"
		"fcmp.s (%7),%%fp0\n\tfslt %0\n\t"
		"fcmp.s (%8),%%fp0\n\tfsgt %1\n\t"
		"fmove.s 4(%6),%%fp0\n\t"
		"fcmp.s 4(%7),%%fp0\n\tfslt %2\n\t"
		"fcmp.s 4(%8),%%fp0\n\tfsgt %3\n\t"
		"fmove.s 8(%6),%%fp0\n\t"
		"fcmp.s 8(%7),%%fp0\n\tfslt %4\n\t"
		"fcmp.s 8(%8),%%fp0\n\tfsgt %5"
		: "=&d" ( lt0 ), "=&d" ( gt0 ), "=&d" ( lt1 ), "=&d" ( gt1 ), "=&d" ( lt2 ), "=&d" ( gt2 )
		: "a" ( p ), "a" ( mins ), "a" ( maxs ),
		  "m" ( *(const float (*)[3])p ), "m" ( *(const float (*)[3])mins ), "m" ( *(const float (*)[3])maxs )
		: "fp0", "cc" );
	return (byte)( ( lt0 & 1 ) | ( gt0 & 2 ) | ( lt1 & 4 ) | ( gt1 & 8 ) | ( lt2 & 16 ) | ( gt2 & 32 ) );
}
#endif

/*
=================
R_MarkFragments

=================
*/
int R_MarkFragments( int numPoints, const vec3_t *points, const vec3_t projection,
				   int maxPoints, vec3_t pointBuffer, int maxFragments, markFragment_t *fragmentBuffer ) {
	int				numsurfaces, numPlanes;
	int				i, j, k, m, n;
	surfaceType_t	*surfaces[64];
	vec3_t			mins, maxs;
	int				returnedFragments;
	int				returnedPoints;
	vec3_t			normals[MAX_VERTS_ON_POLY+2];
	float			dists[MAX_VERTS_ON_POLY+2];
	vec3_t			clipPoints[2][MAX_VERTS_ON_POLY];
	vec3_t			normal;
	vec3_t			projectionDir;
	vec3_t			v1, v2;

	//increment view count for double check prevention
	tr.viewCount++;

	//
	VectorNormalize2( projection, projectionDir );
	// find all the brushes that are to be considered
	ClearBounds( mins, maxs );
	for ( i = 0 ; i < numPoints ; i++ ) {
		vec3_t	temp;

		AddPointToBounds( points[i], mins, maxs );
		VectorAdd( points[i], projection, temp );
		AddPointToBounds( temp, mins, maxs );
		// make sure we get all the leafs (also the one(s) in front of the hit surface)
		VectorMA( points[i], -20, projectionDir, temp );
		AddPointToBounds( temp, mins, maxs );
	}

	if (numPoints > MAX_VERTS_ON_POLY) numPoints = MAX_VERTS_ON_POLY;
	// create the bounding planes for the to be projected polygon
	for ( i = 0 ; i < numPoints ; i++ ) {
		VectorSubtract(points[(i+1)%numPoints], points[i], v1);
		VectorAdd(points[i], projection, v2);
		VectorSubtract(points[i], v2, v2);
		CrossProduct(v1, v2, normals[i]);
		VectorNormalizeFast(normals[i]);
		dists[i] = DotProduct(normals[i], points[i]);
	}
	// add near and far clipping planes for projection
	VectorCopy(projectionDir, normals[numPoints]);
	dists[numPoints] = DotProduct(normals[numPoints], points[0]) - 32;
	VectorCopy(projectionDir, normals[numPoints+1]);
	VectorInverse(normals[numPoints+1]);
	dists[numPoints+1] = DotProduct(normals[numPoints+1], points[0]) - 20;
	numPlanes = numPoints + 2;

#ifdef __amigaos__
	/* AmigaOS port: the box the bounding planes enclose (the polygon swept
	   along the projection between the near and the far plane), one unit
	   larger. A triangle wholly outside it on one axis is chopped to nothing
	   by those planes, so it is left out before its normal and the chopping
	   are worked out. On yavin's curved ground a mark met thousands of
	   triangles of a big grid this way: 4.5 ms a mark on the A1200. */
	vec3_t	clipMins, clipMaxs;
	ClearBounds( clipMins, clipMaxs );
	{
		const float d0 = DotProduct( projectionDir, points[0] );
		for ( i = 0 ; i < numPoints ; i++ ) {
			vec3_t	temp;
			const float e = DotProduct( projectionDir, points[i] ) - d0;
			VectorMA( points[i], -32 - e - 1, projectionDir, temp );
			AddPointToBounds( temp, clipMins, clipMaxs );
			VectorMA( points[i], 20 - e + 1, projectionDir, temp );
			AddPointToBounds( temp, clipMins, clipMaxs );
		}
		for ( i = 0 ; i < 3 ; i++ ) {
			clipMins[i] -= 1 + MARKER_OFFSET;
			clipMaxs[i] += 1 + MARKER_OFFSET;
		}
	}
#define AMIGA_OUTSIDE(a, b, c) \
	( ( (a)[0] < clipMins[0] && (b)[0] < clipMins[0] && (c)[0] < clipMins[0] ) \
	|| ( (a)[0] > clipMaxs[0] && (b)[0] > clipMaxs[0] && (c)[0] > clipMaxs[0] ) \
	|| ( (a)[1] < clipMins[1] && (b)[1] < clipMins[1] && (c)[1] < clipMins[1] ) \
	|| ( (a)[1] > clipMaxs[1] && (b)[1] > clipMaxs[1] && (c)[1] > clipMaxs[1] ) \
	|| ( (a)[2] < clipMins[2] && (b)[2] < clipMins[2] && (c)[2] < clipMins[2] ) \
	|| ( (a)[2] > clipMaxs[2] && (b)[2] > clipMaxs[2] && (c)[2] > clipMaxs[2] ) )
	/* 0.1.126: the same test with one outcode per vertex (a bit for each
	   side of the box the vertex is beyond), worked out once per vertex
	   instead of for each triangle it belongs to: AMIGA_OUTSIDE( a, b, c )
	   is ( oc[a] & oc[b] & oc[c] ) != 0. The per-triangle test was most of
	   R_MarkFragments' time (fcmp + fbcc, ~20 ns each on Emu68, up to 18 per
	   triangle). Surfaces with more vertices than the buffer use
	   AMIGA_OUTSIDE. */
	static byte	amigaOutcodes[MAX_GRID_SIZE * MAX_GRID_SIZE + 4096];
#define AMIGA_OUTCODE(p) R_AmigaOutcode( p, clipMins, clipMaxs )
	/* 0.1.126: the surface's own bounds (worked out from its vertices at
	   load time) first. Outside the box on one axis: every triangle would be
	   left out, the surface is skipped. Inside it: no triangle can be left
	   out, no test. Only in between the outcodes are worked out. In jatai2
	   the outcodes for whole surfaces cost as much as the per-triangle test
	   they replaced. Returns 0 outside, 1 inside, 2 in between. */
#define AMIGA_BOUNDS_CLASS(b0, b1) \
	( ( (b1)[0] < clipMins[0] || (b0)[0] > clipMaxs[0] \
	 || (b1)[1] < clipMins[1] || (b0)[1] > clipMaxs[1] \
	 || (b1)[2] < clipMins[2] || (b0)[2] > clipMaxs[2] ) ? 0 \
	: ( (b0)[0] >= clipMins[0] && (b1)[0] <= clipMaxs[0] \
	 && (b0)[1] >= clipMins[1] && (b1)[1] <= clipMaxs[1] \
	 && (b0)[2] >= clipMins[2] && (b1)[2] <= clipMaxs[2] ) ? 1 : 2 )
#endif

	numsurfaces = 0;
	R_BoxSurfaces_r(tr.world->nodes, mins, maxs, surfaces, 64, &numsurfaces, projectionDir);
	//assert(numsurfaces <= 64);
	//assert(numsurfaces != 64);

	returnedPoints = 0;
	returnedFragments = 0;

	for ( i = 0 ; i < numsurfaces ; i++ ) {

		if (*surfaces[i] == SF_GRID) {
			const srfGridMesh_t	* const cv = (srfGridMesh_t *) surfaces[i];
#ifdef __amigaos__
			const int boundsClass = AMIGA_BOUNDS_CLASS( cv->meshBounds[0], cv->meshBounds[1] );
			if ( boundsClass == 0 ) {
				continue;
			}
			const bool testCells = boundsClass == 2;
			const bool useOutcodes = testCells && cv->width * cv->height <= (int)sizeof( amigaOutcodes );
			if ( useOutcodes ) {
				const drawVert_t *dv = cv->verts;
				for ( k = 0 ; k < cv->width * cv->height ; k++, dv++ ) {
					amigaOutcodes[k] = AMIGA_OUTCODE( dv->xyz );
				}
			}
#endif
			for ( m = 0 ; m < cv->height - 1 ; m++ ) {
				for ( n = 0 ; n < cv->width - 1 ; n++ ) {
					// We triangulate the grid and chop all triangles within
					// the bounding planes of the to be projected polygon.
					// LOD is not taken into account, not such a big deal though.
					//
					// It's probably much nicer to chop the grid itself and deal
					// with this grid as a normal SF_GRID surface so LOD will
					// be applied. However the LOD of that chopped grid must
					// be synced with the LOD of the original curve.
					// One way to do this; the chopped grid shares vertices with
					// the original curve. When LOD is applied to the original
					// curve the unused vertices are flagged. Now the chopped curve
					// should skip the flagged vertices. This still leaves the
					// problems with the vertices at the chopped grid edges.
					//
					// To avoid issues when LOD applied to "hollow curves" (like
					// the ones around many jump pads) we now just add a 2 unit
					// offset to the triangle vertices.
					// The offset is added in the vertex normal vector direction
					// so all triangles will still fit together.
					// The 2 unit offset should avoid pretty much all LOD problems.

					const int numClipPoints = 3;

					const drawVert_t * const dv = cv->verts + m * cv->width + n;
#ifdef __amigaos__
					if ( useOutcodes ) {
						const byte * const oc = amigaOutcodes + m * cv->width + n;
						const int bc = oc[1] & oc[cv->width];
						if ( ( oc[0] & bc ) && ( bc & oc[cv->width+1] ) ) {
							continue;
						}
					} else if ( testCells && AMIGA_OUTSIDE( dv[0].xyz, dv[1].xyz, dv[cv->width].xyz )
						&& AMIGA_OUTSIDE( dv[1].xyz, dv[cv->width].xyz, dv[cv->width+1].xyz ) ) {
						continue;
					}
#endif

					VectorCopy(dv[0].xyz, clipPoints[0][0]);
					VectorMA(clipPoints[0][0], MARKER_OFFSET, dv[0].normal, clipPoints[0][0]);
					VectorCopy(dv[cv->width].xyz, clipPoints[0][1]);
					VectorMA(clipPoints[0][1], MARKER_OFFSET, dv[cv->width].normal, clipPoints[0][1]);
					VectorCopy(dv[1].xyz, clipPoints[0][2]);
					VectorMA(clipPoints[0][2], MARKER_OFFSET, dv[1].normal, clipPoints[0][2]);
					// check the normal of this triangle
					VectorSubtract(clipPoints[0][0], clipPoints[0][1], v1);
					VectorSubtract(clipPoints[0][2], clipPoints[0][1], v2);
					CrossProduct(v1, v2, normal);
					VectorNormalizeFast(normal);
					if (DotProduct(normal, projectionDir) < -0.1) {
						// add the fragments of this triangle
						R_AddMarkFragments(numClipPoints, clipPoints,
										   numPlanes, normals, dists,
										   maxPoints, pointBuffer,
										   maxFragments, fragmentBuffer,
										   &returnedPoints, &returnedFragments, mins, maxs);

						if ( returnedFragments == maxFragments ) {
							return returnedFragments;	// not enough space for more fragments
						}
					}

					VectorCopy(dv[1].xyz, clipPoints[0][0]);
					VectorMA(clipPoints[0][0], MARKER_OFFSET, dv[1].normal, clipPoints[0][0]);
					VectorCopy(dv[cv->width].xyz, clipPoints[0][1]);
					VectorMA(clipPoints[0][1], MARKER_OFFSET, dv[cv->width].normal, clipPoints[0][1]);
					VectorCopy(dv[cv->width+1].xyz, clipPoints[0][2]);
					VectorMA(clipPoints[0][2], MARKER_OFFSET, dv[cv->width+1].normal, clipPoints[0][2]);
					// check the normal of this triangle
					VectorSubtract(clipPoints[0][0], clipPoints[0][1], v1);
					VectorSubtract(clipPoints[0][2], clipPoints[0][1], v2);
					CrossProduct(v1, v2, normal);
					VectorNormalizeFast(normal);
					if (DotProduct(normal, projectionDir) < -0.05) {
						// add the fragments of this triangle
						R_AddMarkFragments(numClipPoints, clipPoints,
										   numPlanes, normals, dists,
										   maxPoints, pointBuffer,
										   maxFragments, fragmentBuffer,
										   &returnedPoints, &returnedFragments, mins, maxs);

						if ( returnedFragments == maxFragments ) {
							return returnedFragments;	// not enough space for more fragments
						}
					}
				}
			}
		}
		else if (*surfaces[i] == SF_FACE) {
			const srfSurfaceFace_t * const surf = ( srfSurfaceFace_t * ) surfaces[i];
			// check the normal of this face
			if (DotProduct(surf->plane.normal, projectionDir) > -0.5) {
				continue;
			}

			const int * const indexes = (int *)( (byte *)surf + surf->ofsIndices );

			for ( k = 0 ; k < surf->numIndices ; k += 3 ) {
#ifdef __amigaos__
				if ( AMIGA_OUTSIDE( surf->points[0] + VERTEXSIZE * indexes[k],
						surf->points[0] + VERTEXSIZE * indexes[k+1],
						surf->points[0] + VERTEXSIZE * indexes[k+2] ) ) {
					continue;
				}
#endif
				for ( j = 0 ; j < 3 ; j++ ) {
					const float	* const v = surf->points[0] + VERTEXSIZE * indexes[k+j];
					VectorMA( v, MARKER_OFFSET, surf->plane.normal, clipPoints[0][j] );
				}
				// add the fragments of this face
				R_AddMarkFragments( 3 , clipPoints,
								   numPlanes, normals, dists,
								   maxPoints, pointBuffer,
								   maxFragments, fragmentBuffer,
								   &returnedPoints, &returnedFragments, mins, maxs);
				if ( returnedFragments == maxFragments ) {
					return returnedFragments;	// not enough space for more fragments
				}
			}
			continue;
		}
		else if (*surfaces[i] == SF_TRIANGLES)
		{
			const srfTriangles_t * const surf = ( srfTriangles_t * ) surfaces[i];
#ifdef __amigaos__
			const int boundsClass = AMIGA_BOUNDS_CLASS( surf->bounds[0], surf->bounds[1] );
			if ( boundsClass == 0 ) {
				continue;
			}
			const bool testTris = boundsClass == 2;
			const bool useOutcodes = testTris && surf->numVerts <= (int)sizeof( amigaOutcodes );
			if ( useOutcodes ) {
				const drawVert_t *dv = surf->verts;
				for ( k = 0 ; k < surf->numVerts ; k++, dv++ ) {
					amigaOutcodes[k] = AMIGA_OUTCODE( dv->xyz );
				}
			}
#endif

			for ( k = 0 ; k < surf->numIndexes ; k += 3 )
			{
				int i1=surf->indexes[k];
				int i2=surf->indexes[k+1];
				int i3=surf->indexes[k+2];
#ifdef __amigaos__
				if ( useOutcodes ) {
					if ( amigaOutcodes[i1] & amigaOutcodes[i2] & amigaOutcodes[i3] ) {
						continue;
					}
				} else if ( testTris && AMIGA_OUTSIDE( surf->verts[i1].xyz, surf->verts[i2].xyz, surf->verts[i3].xyz ) ) {
					continue;
				}
#endif
				VectorSubtract(surf->verts[i1].xyz,surf->verts[i2].xyz, v1);
				VectorSubtract(surf->verts[i3].xyz,surf->verts[i2].xyz, v2);
				CrossProduct(v1, v2, normal);
				VectorNormalizeFast(normal);
				// check the normal of this triangle
				if (DotProduct(normal, projectionDir) < -0.1)
				{
					VectorMA(surf->verts[i1].xyz, MARKER_OFFSET, normal, clipPoints[0][0]);
					VectorMA(surf->verts[i2].xyz, MARKER_OFFSET, normal, clipPoints[0][1]);
					VectorMA(surf->verts[i3].xyz, MARKER_OFFSET, normal, clipPoints[0][2]);

					// add the fragments of this triangle
					R_AddMarkFragments( 3 , clipPoints,
						numPlanes, normals, dists,
						maxPoints, pointBuffer,
						maxFragments, fragmentBuffer,
						&returnedPoints, &returnedFragments, mins, maxs);
					if ( returnedFragments == maxFragments )
					{
						return returnedFragments;	// not enough space for more fragments
					}
				}
			}
		}
		else {
			// ignore all other world surfaces
			// might be cool to also project polygons on a triangle soup
			// however this will probably create huge amounts of extra polys
			// even more than the projection onto curves
			continue;
		}
	}
#ifdef __amigaos__
#undef AMIGA_OUTSIDE
#undef AMIGA_OUTCODE
#undef AMIGA_BOUNDS_CLASS
#endif
	return returnedFragments;
}

