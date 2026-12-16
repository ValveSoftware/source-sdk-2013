//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//

#include "cbase.h"

#include "tf_quest_map.h"
#include "tf_quest_map_node.h"
#include "tf_proto_script_obj_def.h"
#include "gcsdk/enumutils.h"
#include "schemainitutils.h"
#include "econ_quests.h"
#include "tf_proto_script_obj_def.h"

using namespace GCSDK;

REGISTER_PROTO_DEF_FACTORY( CQuestMapRegion, DEF_TYPE_QUEST_MAP_REGION )
REGISTER_PROTO_DEF_FACTORY( CQuestMapStoreItem, DEF_TYPE_QUEST_MAP_STORE_ITEM )

bool CQuestMapRegion::BPostDataLoaded( CUtlVector<CUtlString> *pVecErrors )
{
	if ( GetTypedMsg().has_return_link() )
	{
		m_pParent = GetProtoScriptObjDefManager()->GetTypedDefinition< CQuestMapRegion >( GetTypedMsg().return_link() );
		Assert( m_pParent );
	}

	// Snag all the node definitions within us
	m_vecNodesWithin.Purge();
	const DefinitionMap_t& mapType = GetProtoScriptObjDefManager()->GetDefinitionMapForType( DEF_TYPE_QUEST_MAP_NODE );

	FOR_EACH_MAP_FAST( mapType, idx )
	{
		const CQuestMapNodeDefinition* pNode = assert_cast< const CQuestMapNodeDefinition* >( mapType[ idx ] );
		if ( pNode->GetRegionDefIndex() == GetDefIndex() && !pNode->GetHeader().prefab_only() )
		{
			m_vecNodesWithin.AddToTail( pNode );
		}
	}

	m_vecLinks.CopyFrom( m_msgData.links() );

	const DefinitionMap_t& mapRegions = GetProtoScriptObjDefManager()->GetDefinitionMapForType( DEF_TYPE_QUEST_MAP_REGION );
	FOR_EACH_MAP_FAST( mapRegions, idx )
	{
		const CQuestMapRegion* pRegion = assert_cast< const CQuestMapRegion* >( mapRegions[ idx ] );
		if ( pRegion == this || pRegion->GetHeader().prefab_only() || !pRegion->GetTypedMsg().has_return_link() || pRegion->GetTypedMsg().return_link().defindex() != GetDefIndex() )
			continue;

		bool bSkip = false;
		for ( int i = 0; i < m_vecLinks.size(); ++i )
		{
			bSkip |= m_vecLinks.Get( i ).target_region_defid().defindex() == pRegion->GetDefIndex();
		}

		const CQuestMapRegion* pAncestor = this;
		for ( int nDepth = 0; pAncestor && nDepth < mapRegions.Count(); ++nDepth )
		{
			bSkip |= pAncestor == pRegion;
			pAncestor = pAncestor->GetTypedMsg().has_return_link() ? GetProtoScriptObjDefManager()->GetTypedDefinition< CQuestMapRegion >( pAncestor->GetTypedMsg().return_link() ) : NULL;
		}

		if ( !bSkip )
		{
			CMsgProtoDefID* pTarget = m_vecLinks.Add()->mutable_target_region_defid();
			pTarget->set_type( DEF_TYPE_QUEST_MAP_REGION );
			pTarget->set_defindex( pRegion->GetDefIndex() );
		}
	}

#ifdef CLIENT_DLL
	LayoutNodesAndLinks();
#endif

	return true;
}

const CQuestMapStarType* CQuestMapRegion::GetStarType() const
{
	if ( m_msgData.has_star_type() )
		return GetProtoScriptObjDefManager()->GetTypedDefinition< CQuestMapStarType >( m_msgData.star_type() );

	return NULL;
}

#ifdef CLIENT_DLL
static int CountLayoutProblems( const CUtlVector< Vector2D >& vecPos, const CUtlVector< int >& vecFrom, const CUtlVector< int >& vecTo )
{
	auto Side = []( const Vector2D& a, const Vector2D& b, const Vector2D& c ) { return ( b.x - a.x ) * ( c.y - a.y ) - ( b.y - a.y ) * ( c.x - a.x ); };

	int nProblems = 0;
	FOR_EACH_VEC( vecFrom, i )
	{
		const Vector2D& vecA = vecPos[ vecFrom[ i ] ];
		const Vector2D& vecB = vecPos[ vecTo[ i ] ];
		for ( int j = i + 1; j < vecFrom.Count(); ++j )
		{
			if ( vecFrom[ j ] == vecFrom[ i ] || vecFrom[ j ] == vecTo[ i ] || vecTo[ j ] == vecFrom[ i ] || vecTo[ j ] == vecTo[ i ] )
				continue;

			const Vector2D& vecC = vecPos[ vecFrom[ j ] ];
			const Vector2D& vecD = vecPos[ vecTo[ j ] ];
			if ( Side( vecA, vecB, vecC ) * Side( vecA, vecB, vecD ) < 0.f && Side( vecC, vecD, vecA ) * Side( vecC, vecD, vecB ) < 0.f )
			{
				nProblems += 1;
			}
		}

		FOR_EACH_VEC( vecPos, k )
		{
			if ( k == vecFrom[ i ] || k == vecTo[ i ] || vecPos[ k ].x <= Min( vecA.x, vecB.x ) || vecPos[ k ].x >= Max( vecA.x, vecB.x ) )
				continue;

			if ( fabs( vecA.y + ( vecB.y - vecA.y ) * ( vecPos[ k ].x - vecA.x ) / ( vecB.x - vecA.x ) - vecPos[ k ].y ) < 10.f )
			{
				nProblems += 2;
			}
		}
	}

	return nProblems;
}

static void PlaceInColumns( CUtlVector< Vector2D >& vecPos, const CUtlVector< int >& vecColumn, const CUtlVector< int >& vecOrder, int nColumns, const CUtlVector< int >& vecFrom, const CUtlVector< int >& vecTo, float flMinY, float flMaxY, float flSpacing )
{
	FOR_EACH_VEC( vecPos, i )
	{
		vecPos[ i ].y = ( flMinY + flMaxY ) * 0.5f;
	}

	for ( int nSweep = 0; nSweep < nColumns * 6; ++nSweep )
	{
		int nColumn = ( nSweep / nColumns ) % 2 ? nColumns - 1 - nSweep % nColumns : nSweep % nColumns;

		int nNodes[ 4 ];
		int nCount = 0;
		FOR_EACH_VEC( vecPos, i )
		{
			if ( vecColumn[ i ] == nColumn )
			{
				nNodes[ vecOrder[ i ] ] = i;
				++nCount;
			}
		}

		float flY[ 4 ];
		for ( int k = 0; k < nCount; ++k )
		{
			float flSum = 0.f;
			int nNeighbours = 0;
			FOR_EACH_VEC( vecFrom, e )
			{
				int nOther = vecFrom[ e ] == nNodes[ k ] ? vecTo[ e ] : ( vecTo[ e ] == nNodes[ k ] ? vecFrom[ e ] : -1 );
				if ( nOther != -1 && vecColumn[ nOther ] != nColumn )
				{
					flSum += vecPos[ nOther ].y;
					++nNeighbours;
				}
			}

			flY[ k ] = nNeighbours ? flSum / nNeighbours : vecPos[ nNodes[ k ] ].y;
			flY[ k ] = Max( flY[ k ], k ? flY[ k - 1 ] + flSpacing : flMinY );
		}

		for ( int k = nCount - 1; k >= 0; --k )
		{
			flY[ k ] = Min( flY[ k ], k < nCount - 1 ? flY[ k + 1 ] - flSpacing : flMaxY );
			vecPos[ nNodes[ k ] ].y = flY[ k ];
		}
	}
}

void CQuestMapRegion::LayoutNodesAndLinks()
{
	float flBottom = 0.f;

	CUtlVector< const CQuestMapNodeDefinition* > vecNodes;
	FOR_EACH_VEC( m_vecNodesWithin, i )
	{
		if ( !m_vecNodesWithin[ i ]->GetTypedMsg().has_x_pos() || !m_vecNodesWithin[ i ]->GetTypedMsg().has_y_pos() )
		{
			vecNodes.AddToTail( m_vecNodesWithin[ i ] );
		}
		else
		{
			flBottom = Max( flBottom, m_vecNodesWithin[ i ]->GetYPos() );
		}
	}

	CUtlVector< CMsgQuestMapRegionDef_RegionLink* > vecLinks;
	for ( int i = 0; i < m_vecLinks.size(); ++i )
	{
		if ( !m_vecLinks.Get( i ).has_xpos() || !m_vecLinks.Get( i ).has_ypos() )
		{
			vecLinks.AddToTail( m_vecLinks.Mutable( i ) );
		}
		else
		{
			flBottom = Max( flBottom, m_vecLinks.Get( i ).ypos() + 22.f );
		}
	}

	int nVertices = vecNodes.Count() + vecLinks.Count();

	CUtlVector< int > vecFrom;
	CUtlVector< int > vecTo;
	FOR_EACH_VEC( vecNodes, i )
	{
		FOR_EACH_VEC( vecNodes[ i ]->GetLinkedNodes(), j )
		{
			const Edges_t& edge = vecNodes[ i ]->GetLinkedNodes()[ j ];
			int nTarget = edge.m_eConnection == CONNECTS_FROM ? vecNodes.Find( edge.m_pNode ) : -1;

			const CQuestMapRegion* pRegion = GetProtoScriptObjDefManager()->GetTypedDefinition< CQuestMapRegion >( edge.m_pNode->GetRegionDefIndex() );
			for ( int nDepth = 0; pRegion && pRegion != this && nTarget == -1 && nDepth < 8; ++nDepth )
			{
				FOR_EACH_VEC( vecLinks, k )
				{
					if ( vecLinks[ k ]->target_region_defid().defindex() == pRegion->GetDefIndex() )
					{
						nTarget = vecNodes.Count() + k;
					}
				}

				pRegion = pRegion->GetTypedMsg().has_return_link() ? GetProtoScriptObjDefManager()->GetTypedDefinition< CQuestMapRegion >( pRegion->GetTypedMsg().return_link() ) : NULL;
			}

			int nFrom = nTarget < vecNodes.Count() ? nTarget : i;
			int nTo = nTarget < vecNodes.Count() ? i : nTarget;
			bool bKnown = nTarget == -1;
			FOR_EACH_VEC( vecFrom, e )
			{
				bKnown |= vecFrom[ e ] == nFrom && vecTo[ e ] == nTo;
			}

			if ( !bKnown )
			{
				vecFrom.AddToTail( nFrom );
				vecTo.AddToTail( nTo );
			}
		}
	}

	CUtlVector< int > vecDepth;
	vecDepth.AddMultipleToTail( nVertices );
	vecDepth.FillWithValue( 0 );
	for ( int nPass = 0; nPass < nVertices; ++nPass )
	{
		FOR_EACH_VEC( vecFrom, e )
		{
			vecDepth[ vecTo[ e ] ] = Max( vecDepth[ vecTo[ e ] ], Min( vecDepth[ vecFrom[ e ] ] + 1, nVertices - 1 ) );
		}
	}

	int nLinkDepth = 0;
	FOR_EACH_VEC( vecNodes, i )
	{
		nLinkDepth = Max( nLinkDepth, vecDepth[ i ] + 1 );
	}

	for ( int i = vecNodes.Count(); i < nVertices; ++i )
	{
		vecDepth[ i ] = nLinkDepth;
	}

	CUtlVector< int > vecColumn;
	CUtlVector< int > vecOrder;
	vecColumn.AddMultipleToTail( nVertices );
	vecOrder.AddMultipleToTail( nVertices );
	int nColumns = 0;
	int nRows = 0;
	int nFirstLinkColumn = nVertices;
	for ( int nDepth = 0; nDepth < nVertices; ++nDepth )
	{
		int nMaxRows = nDepth == nLinkDepth ? 4 : 3;
		int nRow = nMaxRows;
		if ( nDepth == nLinkDepth )
		{
			nFirstLinkColumn = nColumns;
		}

		for ( int i = 0; i < nVertices; ++i )
		{
			if ( vecDepth[ i ] != nDepth )
				continue;

			if ( nRow == nMaxRows )
			{
				++nColumns;
				nRow = 0;
			}

			vecColumn[ i ] = nColumns - 1;
			vecOrder[ i ] = nRow++;
			nRows = Max( nRows, nRow );
		}
	}

	float flMinY = vecLinks.Count() ? 125.f : 115.f;
	float flTop = flBottom > 0.f ? Min( flBottom + 40.f, 195.f ) : flMinY;
	float flRowSpacing = Min( 40.f, ( 195.f - flTop ) / Max( nRows - 1, 1 ) );
	if ( flBottom == 0.f )
	{
		flTop = ( flMinY + 195.f ) * 0.5f - ( nRows - 1 ) * flRowSpacing * 0.5f;
	}

	float flMaxY = flTop + Max( nRows - 1, 0 ) * flRowSpacing;

	float flWidth = 0.f;
	for ( int c = 1; c < nColumns; ++c )
	{
		flWidth += c >= nFirstLinkColumn ? 1.5f : 1.f;
	}

	float flColumnSpacing = Min( 40.f, 160.f / Max( flWidth, 1.f ) );
	CUtlVector< float > vecColumnX;
	vecColumnX.AddToTail( 270.f - flWidth * flColumnSpacing * 0.5f );
	for ( int c = 1; c < nColumns; ++c )
	{
		vecColumnX.AddToTail( vecColumnX[ c - 1 ] + ( c >= nFirstLinkColumn ? 1.5f : 1.f ) * flColumnSpacing );
	}

	CUtlVector< Vector2D > vecPos;
	vecPos.AddMultipleToTail( nVertices );
	FOR_EACH_VEC( vecPos, i )
	{
		vecPos[ i ].x = vecColumnX[ vecColumn[ i ] ];
	}

	PlaceInColumns( vecPos, vecColumn, vecOrder, nColumns, vecFrom, vecTo, flTop, flMaxY, flRowSpacing );
	int nProblems = CountLayoutProblems( vecPos, vecFrom, vecTo );

	CUtlVector< Vector2D > vecTry;
	bool bImproved = nProblems > 0;
	while ( bImproved )
	{
		bImproved = false;
		for ( int i = 0; i < nVertices; ++i )
		{
			for ( int j = 0; j < nVertices; ++j )
			{
				if ( vecColumn[ j ] != vecColumn[ i ] || vecOrder[ j ] != vecOrder[ i ] + 1 )
					continue;

				V_swap( vecOrder[ i ], vecOrder[ j ] );
				vecTry = vecPos;
				PlaceInColumns( vecTry, vecColumn, vecOrder, nColumns, vecFrom, vecTo, flTop, flMaxY, flRowSpacing );
				int nTry = CountLayoutProblems( vecTry, vecFrom, vecTo );
				if ( nTry < nProblems )
				{
					nProblems = nTry;
					vecPos = vecTry;
					bImproved = true;
				}
				else
				{
					V_swap( vecOrder[ i ], vecOrder[ j ] );
				}
			}
		}
	}

	for ( int nPass = 0; nPass < 2 && nProblems > 0; ++nPass )
	{
		FOR_EACH_VEC( vecPos, i )
		{
			for ( float flOffset : { -20.f, -12.f, 12.f, 20.f } )
			{
				float flOldY = vecPos[ i ].y;
				vecPos[ i ].y = flOldY + flOffset;

				bool bFits = vecPos[ i ].y >= Max( flTop - ( flBottom > 0.f ? 0.f : 20.f ), flMinY - 10.f ) && vecPos[ i ].y <= Min( flMaxY + 20.f, 200.f );
				FOR_EACH_VEC( vecPos, j )
				{
					bFits &= j == i || vecColumn[ j ] != vecColumn[ i ] || fabs( vecPos[ j ].y - vecPos[ i ].y ) >= 25.f;
				}

				int nTry = bFits ? CountLayoutProblems( vecPos, vecFrom, vecTo ) : nProblems;
				if ( nTry < nProblems )
				{
					nProblems = nTry;
				}
				else
				{
					vecPos[ i ].y = flOldY;
				}
			}
		}
	}

	FOR_EACH_VEC( vecNodes, i )
	{
		const_cast< CQuestMapNodeDefinition* >( vecNodes[ i ] )->SetAutoPos( vecPos[ i ].x, vecPos[ i ].y );
	}

	FOR_EACH_VEC( vecLinks, i )
	{
		const Vector2D& vecLinkPos = vecPos[ vecNodes.Count() + i ];
		vecLinks[ i ]->set_xpos( vecLinks[ i ]->has_xpos() ? vecLinks[ i ]->xpos() : vecLinkPos.x - 130.f );
		vecLinks[ i ]->set_ypos( vecLinks[ i ]->has_ypos() ? vecLinks[ i ]->ypos() : vecLinkPos.y - 22.f );
	}
}
#endif
