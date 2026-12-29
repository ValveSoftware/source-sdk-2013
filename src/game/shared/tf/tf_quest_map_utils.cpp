//========= Copyright Valve Corporation, All rights reserved. ============//
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================//

#include "cbase.h"

#include "tf_quest_map_utils.h"
#include "gcsdk/enumutils.h"
#include "tf_quest_map_node.h"
#include "tf_quest_map.h"
#include "econ_quests.h"
#include "econ_game_account_client.h"
#ifdef CLIENT_DLL
	#include "tf_item_inventory.h"
	#include "filesystem.h"
	#include "tf_gc_client.h"
	#include "tf_partyclient.h"
	#include "tf_party.h"
	#include "quest_objective_manager.h"
	#include <google/protobuf/text_format.h>
#endif

using namespace GCSDK;


#ifdef CLIENT_DLL
uint64 GetNodeDefPairKey( uint32 nDefindex1, uint32 nDefIndex2 )
{
	uint64 key = 0;
	key |=  (uint64)Min( nDefindex1, nDefIndex2 ) << 32;
	key |= Max( nDefindex1, nDefIndex2 );
	return key;
}

const CQuestMapHelper& GetQuestMapHelper()
{
	static CQuestMapHelper s_LocalPlayerHelper;
	return s_LocalPlayerHelper;
}
#endif

CQuestMapHelper::CQuestMapHelper( CSteamID steamID )
	: m_mapNodes( DefLessFunc( uint32 ) )
	, m_steamID( steamID )
	, m_mapStarsAvailableToSpend( DefLessFunc( uint32 ) )
	, m_mapStarsEarned( DefLessFunc( uint32 ) )
	, m_mapStarsTotal( DefLessFunc( uint32 ) )
	, m_mapRewardDefindexPurchases( DefLessFunc( uint32 ) )
{
	Refresh();
}

#ifdef CLIENT_DLL
CQuestMapHelper::CQuestMapHelper()
	: m_mapNodes( DefLessFunc( uint32 ) )
	, m_mapNodeConnections( DefLessFunc( uint64 ) )
	, m_mapRegionHasAvailableContracts( DefLessFunc( uint32 ) )
	, m_mapStarsAvailableToSpend( DefLessFunc( uint32 ) )
	, m_mapStarsEarned( DefLessFunc( uint32 ) )
	, m_mapStarsTotal( DefLessFunc( uint32 ) )
	, m_mapRewardDefindexPurchases( DefLessFunc( uint32 ) )
{
	if ( steamapicontext && steamapicontext->SteamUser() )
	{
		m_steamID = steamapicontext->SteamUser()->GetSteamID();
		Refresh();
	}
}

void CQuestMapHelper::SOEvent( const GCSDK::CSharedObject *pObject )
{
	if ( pObject->GetTypeID() == CQuestMapNode::k_nTypeID ||
		 pObject->GetTypeID() == CEconGameAccountClient::k_nTypeID ||
		 pObject->GetTypeID() == CQuest::k_nTypeID ||
		 pObject->GetTypeID() == CQuestMapRewardPurchase::k_nTypeID )
	{
		Refresh();
	}
}

bool CQuestMapHelper::BIsNodeConnectionFulfilled( const CQuestMapNodeDefinition* pNode1, const CQuestMapNodeDefinition* pNode2 ) const
{
	uint64 key = GetNodeDefPairKey( pNode1->GetDefIndex(), pNode2->GetDefIndex() );
	auto idx = m_mapNodeConnections.Find( key );
	if ( idx == m_mapNodeConnections.InvalidIndex() )
	{
		Assert( false );
		return false;
	}

	return m_mapNodeConnections[ idx ];
}

bool CQuestMapHelper::BRegionHasAvailableContracts( uint32 nRegionDefIndex ) const
{
	auto idx = m_mapRegionHasAvailableContracts.Find( nRegionDefIndex );
	if ( idx == m_mapRegionHasAvailableContracts.InvalidIndex() )
		return false;

	return m_mapRegionHasAvailableContracts[ idx ];
}

static CUtlMap< uint32, CQuestMapNode* > s_mapLocalNodes( DefLessFunc( uint32 ) );
static CUtlMap< uint32, CQuest* > s_mapLocalQuests( DefLessFunc( uint32 ) );
static CUtlVector< uint32 > s_vecReplayedRegions;
static const char *s_pszLocalProgressFile = "contracker_local_progress.txt";

static bool BIsNodeInRegion( const CQuestMapNodeDefinition* pNodeDef, uint32 nRegionDefIndex )
{
	const CQuestMapRegion* pRegion = GetProtoScriptObjDefManager()->GetTypedDefinition< CQuestMapRegion >( pNodeDef->GetRegionDefIndex() );
	for ( int nDepth = 0; pRegion && nDepth < 16; ++nDepth, pRegion = pRegion->GetParent() )
	{
		if ( pRegion->GetDefIndex() == nRegionDefIndex )
			return true;
	}

	return false;
}

static bool BIsReplayedNodeDef( const CQuestMapNodeDefinition* pNodeDef )
{
	FOR_EACH_VEC( s_vecReplayedRegions, i )
	{
		if ( BIsNodeInRegion( pNodeDef, s_vecReplayedRegions[ i ] ) )
			return true;
	}

	return false;
}

static bool BIsLocalNodeDef( const CQuestMapNodeDefinition* pNodeDef )
{
	return pNodeDef && ( GetProtoScriptObjDefManager()->BIsTextDefinition( pNodeDef ) || BIsReplayedNodeDef( pNodeDef ) );
}

static CQuestMapNode* FindOrCreateLocalNode( uint32 nNodeDefIndex )
{
	auto idx = s_mapLocalNodes.Find( nNodeDefIndex );
	if ( idx != s_mapLocalNodes.InvalidIndex() )
		return s_mapLocalNodes[ idx ];

	CQuestMapNode* pNode = new CQuestMapNode;
	pNode->Obj().set_defindex( nNodeDefIndex );
	pNode->Obj().set_node_id( 0x40000000 | nNodeDefIndex );
	pNode->Obj().set_loot_claimed( true );
	s_mapLocalNodes.Insert( nNodeDefIndex, pNode );
	return pNode;
}

static CQuest* FindOrCreateLocalQuest( uint32 nNodeDefIndex, uint32 nQuestDefIndex )
{
	auto idx = s_mapLocalQuests.Find( nNodeDefIndex );
	if ( idx == s_mapLocalQuests.InvalidIndex() )
	{
		idx = s_mapLocalQuests.Insert( nNodeDefIndex, new CQuest );
	}

	CQuest* pQuest = s_mapLocalQuests[ idx ];
	if ( pQuest->Obj().defindex() != nQuestDefIndex )
	{
		pQuest->Obj().Clear();
		pQuest->Obj().set_quest_id( GetLocalQuestID( steamapicontext->SteamUser()->GetSteamID().GetAccountID(), nNodeDefIndex ) );
		pQuest->Obj().set_defindex( nQuestDefIndex );
		pQuest->Obj().set_quest_map_node_source_id( 0x40000000 | nNodeDefIndex );
	}

	return pQuest;
}

static void UpdateLocalNodes();

static void LoadLocalNodes()
{
	static bool s_bLoaded = false;
	if ( s_bLoaded || !CommandLine()->FindParm( "-protodefs_text" ) )
		return;

	s_bLoaded = true;
	KeyValuesAD pKV( "LocalProgress" );
	if ( !pKV->LoadFromFile( g_pFullFileSystem, s_pszLocalProgressFile, "MOD" ) )
		return;

	FOR_EACH_VALUE( pKV->FindKey( "Regions", true ), pValue )
	{
		s_vecReplayedRegions.AddToTail( V_atoi( pValue->GetName() ) );
	}

	FOR_EACH_TRUE_SUBKEY( pKV->FindKey( "Nodes", true ), pNodeKV )
	{
		CSOQuestMapNode msgNode;
		CSOQuest msgQuest;
		if ( !google::protobuf::TextFormat::ParseFromString( pNodeKV->GetString( "node" ), &msgNode ) || !BIsLocalNodeDef( GetProtoScriptObjDefManager()->GetTypedDefinition< CQuestMapNodeDefinition >( msgNode.defindex() ) ) )
			continue;

		FindOrCreateLocalNode( msgNode.defindex() )->Obj().CopyFrom( msgNode );
		if ( google::protobuf::TextFormat::ParseFromString( pNodeKV->GetString( "quest" ), &msgQuest ) && msgQuest.defindex() )
		{
			FindOrCreateLocalQuest( msgNode.defindex(), msgQuest.defindex() )->Obj().CopyFrom( msgQuest );
		}
	}

	UpdateLocalNodes();
}

static void UpdateLocalNodes()
{
	KeyValuesAD pKV( "LocalProgress" );
	FOR_EACH_VEC( s_vecReplayedRegions, i )
	{
		pKV->SetInt( CFmtStr( "Regions/%u", s_vecReplayedRegions[ i ] ), 1 );
	}

	FOR_EACH_MAP_FAST( s_mapLocalNodes, i )
	{
		KeyValues* pNodeKV = pKV->FindKey( CFmtStr( "Nodes/%u", s_mapLocalNodes.Key( i ) ), true );
		pNodeKV->SetString( "node", s_mapLocalNodes[ i ]->Obj().ShortDebugString().c_str() );

		auto idx = s_mapLocalQuests.Find( s_mapLocalNodes.Key( i ) );
		if ( idx != s_mapLocalQuests.InvalidIndex() )
		{
			pNodeKV->SetString( "quest", s_mapLocalQuests[ idx ]->Obj().ShortDebugString().c_str() );
		}
	}

	pKV->SaveToFile( g_pFullFileSystem, s_pszLocalProgressFile, "MOD" );

	FOR_EACH_MAP_FAST( s_mapLocalQuests, i )
	{
		QuestObjectiveManager()->SOUpdated( steamapicontext->SteamUser()->GetSteamID(), s_mapLocalQuests[ i ], GCSDK::eSOCacheEvent_Incremental );
	}
}

bool CQuestMapHelper::BIsLootClaimed( uint32 nNodeDefIndex ) const
{
	const CQuestMapNode* pNode = GetQuestMapNode( nNodeDefIndex );
	const CQuestMapNodeDefinition* pNodeDef = GetProtoScriptObjDefManager()->GetTypedDefinition< CQuestMapNodeDefinition >( nNodeDefIndex );
	return ( pNode && pNode->BHasLootBeenClaimed() ) || ( pNodeDef && BIsReplayedNodeDef( pNodeDef ) );
}

bool CQuestMapHelper::BIsLocalQuest( const CQuest* pQuest ) const
{
	FOR_EACH_MAP_FAST( s_mapLocalQuests, i )
	{
		if ( s_mapLocalQuests[ i ] == pQuest )
			return true;
	}

	return false;
}

bool CQuestMapHelper::BIsLocalNode( uint32 nNodeDefIndex ) const
{
	return BIsLocalNodeDef( GetProtoScriptObjDefManager()->GetTypedDefinition< CQuestMapNodeDefinition >( nNodeDefIndex ) );
}

void CQuestMapHelper::SelectLocalNode( uint32 nNodeDefIndex, uint32 nQuestDefIndex )
{
	if ( !BIsLocalNode( nNodeDefIndex ) || !GetProtoScriptObjDefManager()->GetTypedDefinition< CQuestDefinition >( nQuestDefIndex ) )
		return;

	FOR_EACH_MAP_FAST( s_mapLocalQuests, i )
	{
		s_mapLocalQuests[ i ]->Obj().set_active( false );
	}

	FindOrCreateLocalNode( nNodeDefIndex )->Obj().set_selected_quest_def( nQuestDefIndex );
	CQuest* pQuest = FindOrCreateLocalQuest( nNodeDefIndex, nQuestDefIndex );
	pQuest->Obj().set_active( true );
	UpdateLocalNodes();
	Refresh();

	TrackActiveLocalQuest();
}

void CQuestMapHelper::TrackActiveLocalQuest() const
{
	FOR_EACH_MAP_FAST( s_mapLocalQuests, i )
	{
		const CSOQuest& msgQuest = s_mapLocalQuests[ i ]->Obj();
		if ( !msgQuest.active() )
			continue;

		CUtlString strCommand( CFmtStr( "quest_map_local_track %u %u %u %u %u", s_mapLocalQuests.Key( i ), msgQuest.defindex(), msgQuest.points_0(), msgQuest.points_1(), msgQuest.points_2() ) );
		CPlayerInventory *pLocalInv = TFInventoryManager()->GetLocalInventory();
		CEconGameAccountClient *pGameAccount = pLocalInv && pLocalInv->GetSOC() ? pLocalInv->GetSOC()->GetSingleton< CEconGameAccountClient >() : NULL;
		const CTFParty* pParty = GTFPartyClient()->GetActiveParty();
		if ( pParty && !( pGameAccount && pGameAccount->Obj().disable_party_quest_progress() ) )
		{
			for ( int j = 0; j < pParty->GetNumMembers(); ++j )
			{
				strCommand += CFmtStr( " %llu", pParty->GetMember( j ).ConvertToUint64() );
			}
		}

		engine->ServerCmd( CFmtStr( "%s\n", strCommand.Get() ) );
	}
}

void CQuestMapHelper::UpdateLocalQuestProgress( uint64 nQuestID, uint32 nPoints0, uint32 nPoints1, uint32 nPoints2 )
{
	FOR_EACH_MAP_FAST( s_mapLocalQuests, i )
	{
		CSOQuest& msgQuest = s_mapLocalQuests[ i ]->Obj();
		if ( msgQuest.quest_id() != nQuestID || !msgQuest.active() )
			continue;

		msgQuest.set_points_0( nPoints0 );
		msgQuest.set_points_1( nPoints1 );
		msgQuest.set_points_2( nPoints2 );
		UpdateLocalNodes();
		Refresh();
	}
}

void CQuestMapHelper::TurnInLocalNode( uint32 nNodeDefIndex )
{
	auto idxNode = s_mapLocalNodes.Find( nNodeDefIndex );
	auto idxQuest = s_mapLocalQuests.Find( nNodeDefIndex );
	if ( idxNode == s_mapLocalNodes.InvalidIndex() || idxQuest == s_mapLocalQuests.InvalidIndex() )
		return;

	CQuestMapNode* pNode = s_mapLocalNodes[ idxNode ];
	const CQuest* pQuest = s_mapLocalQuests[ idxQuest ];
	bool bAllEarned = true;
	for ( int i = 0; i < EQuestPoints_ARRAYSIZE; ++i )
	{
		EQuestPoints eType = (EQuestPoints)i;
		if ( pNode->BIsMedalOffered( eType ) && pQuest->BEarnedAllPointsForCategory( eType ) )
		{
			switch ( eType )
			{
			case QUEST_POINTS_NOVICE: pNode->Obj().set_star_0_earned( true ); break;
			case QUEST_POINTS_ADVANCED: pNode->Obj().set_star_1_earned( true ); break;
			case QUEST_POINTS_EXPERT: pNode->Obj().set_star_2_earned( true ); break;
			}
		}

		bAllEarned &= !pNode->BIsMedalOffered( eType ) || pNode->BIsMedalEarned( eType );
	}

	if ( bAllEarned )
	{
		s_mapLocalQuests[ idxQuest ]->Obj().set_active( false );
	}

	UpdateLocalNodes();
	Refresh();
}

void CQuestMapHelper::ReplayRegion( uint32 nRegionDefIndex )
{
	const CQuestMapRegion* pRegion = GetProtoScriptObjDefManager()->GetTypedDefinition< CQuestMapRegion >( nRegionDefIndex );
	bool bReplayed = false;
	for ( int nDepth = 0; pRegion && nDepth < 16; ++nDepth, pRegion = pRegion->GetParent() )
	{
		bReplayed |= s_vecReplayedRegions.HasElement( pRegion->GetDefIndex() );
	}

	if ( !bReplayed )
	{
		s_vecReplayedRegions.AddToTail( nRegionDefIndex );
	}

	CUtlVector< CQuestMapNode* > vecRemoved;
	FOR_EACH_MAP_FAST( s_mapLocalNodes, i )
	{
		if ( BIsNodeInRegion( s_mapLocalNodes[ i ]->GetNodeDefinition(), nRegionDefIndex ) )
		{
			vecRemoved.AddToTail( s_mapLocalNodes[ i ] );
		}
	}

	FOR_EACH_VEC( vecRemoved, i )
	{
		uint32 nNodeDefIndex = vecRemoved[ i ]->Obj().defindex();
		s_mapLocalNodes.Remove( nNodeDefIndex );

		auto idx = s_mapLocalQuests.Find( nNodeDefIndex );
		if ( idx != s_mapLocalQuests.InvalidIndex() )
		{
			s_mapLocalQuests[ idx ]->Obj().set_active( false );
			s_mapLocalQuests[ idx ]->Obj().set_points_0( 0 );
			s_mapLocalQuests[ idx ]->Obj().set_points_1( 0 );
			s_mapLocalQuests[ idx ]->Obj().set_points_2( 0 );
		}
	}

	UpdateLocalNodes();
	Refresh();
	vecRemoved.PurgeAndDeleteElements();
}

bool CQuestMapHelper::BRegionCompleted( uint32 nRegionDefIndex ) const
{
	bool bAnyNodes = false;
	const DefinitionMap_t& mapNodeDefs = GetProtoScriptObjDefManager()->GetDefinitionMapForType( DEF_TYPE_QUEST_MAP_NODE );
	FOR_EACH_MAP_FAST( mapNodeDefs, i )
	{
		const CQuestMapNodeDefinition* pNodeDef = (const CQuestMapNodeDefinition*)mapNodeDefs[ i ];
		if ( pNodeDef->GetHeader().prefab_only() || !pNodeDef->GetNumOfferedQuests() || !BIsNodeInRegion( pNodeDef, nRegionDefIndex ) )
			continue;

		const CQuestMapNode* pNode = GetQuestMapNode( pNodeDef->GetDefIndex() );
		for ( int j = 0; j < EQuestPoints_ARRAYSIZE; ++j )
		{
			if ( pNodeDef->BIsMedalOffered( (EQuestPoints)j ) && ( !pNode || !pNode->BIsMedalEarned( (EQuestPoints)j ) ) )
				return false;
		}

		bAnyNodes = true;
	}

	return bAnyNodes;
}
#endif

const CQuest* CQuestMapHelper::GetActiveQuest() const
{
	if ( m_vecQuests.IsValidIndex( m_nActiveQuestIndex ) )
	{
		return m_vecQuests[m_nActiveQuestIndex];
	}

	return NULL;
}

#ifndef GAME_DLL
int CQuestMapHelper::GetNumRewardCredits() const 
{ 
	return m_nRewardCredits;
}
#endif // GAME_DLL

template< typename MapType, typename KeyType >
typename MapType::ElemType_t& GetMapValue( MapType& map, KeyType key )
{
	auto idx = map.Find( key );
	if ( idx == map.InvalidIndex() )
	{
		idx = map.Insert( key, 0 );
	}

	return map[ idx ];
}

int CQuestMapHelper::GetNumStarsAvailableToSpend( uint32 nTypeDefindex ) const
{
	auto idx = m_mapStarsAvailableToSpend.Find( nTypeDefindex );
	if ( idx == m_mapStarsAvailableToSpend.InvalidIndex() )
		return 0;

	return m_mapStarsAvailableToSpend[ idx ];
}

int CQuestMapHelper::GetNumStarsEarned( uint32 nTypeDefindex ) const
{
	auto idx = m_mapStarsEarned.Find( nTypeDefindex );
	if ( idx == m_mapStarsEarned.InvalidIndex() )
		return 0;

	return m_mapStarsEarned[ idx ];
}

int CQuestMapHelper::GetNumStarsTotal( uint32 nTypeDefindex ) const
{
	auto idx = m_mapStarsTotal.Find( nTypeDefindex );
	if ( idx == m_mapStarsTotal.InvalidIndex() )
		return 0;

	return m_mapStarsTotal[ idx ];
}

bool CQuestMapHelper::BCanNodeBeTurnedIn( uint32 nNodeDefindex ) const
{
	auto pNode = GetQuestMapNode( nNodeDefindex );
	if ( !pNode )
		return false;

	auto pQuest = GetQuestForNode( pNode->GetID() );
	if ( !pQuest )
		return false;

	for( int i=0; i < EQuestPoints_ARRAYSIZE; ++i )
	{
		EQuestPoints eType = (EQuestPoints)i;
		if ( pNode->BIsMedalOffered( eType ) &&
			 !pNode->BIsMedalEarned( eType ) &&
			 pQuest->BEarnedAllPointsForCategory( eType ) )
			return true;
	}

	return false;
}

int CQuestMapHelper::GetNumRewardPurchases( uint32 nDefindex ) const
{
	auto idx = m_mapRewardDefindexPurchases.Find( nDefindex );
	// No entry means no purchases
	if ( idx == m_mapRewardDefindexPurchases.InvalidIndex() )
		return 0;

	return m_mapRewardDefindexPurchases[ idx ];
}

void CQuestMapHelper::Refresh()
{
	// Reset
	memset( m_nTotalMedals, 0, sizeof( m_nTotalMedals ) );
	memset( m_nCollectedMedals, 0, sizeof( m_nCollectedMedals ) );
	m_nLockedAndRequirementsMetNodes = 0;
	m_nNumUnlockedNodes = 0;
	m_mapNodes.Purge();
	m_vecQuests.Purge();
	m_nActiveQuestIndex = m_vecQuests.InvalidIndex();
	m_mapStarsAvailableToSpend.Purge();
	m_mapStarsEarned.Purge();
	m_mapStarsTotal.Purge();
	m_mapRewardDefindexPurchases.Purge();
#ifndef GAME_DLL
	m_nRewardCredits = 0;
#endif // GAME_DLL
#ifdef CLIENT_DLL
	m_mapNodeConnections.Purge();
	m_mapRegionHasAvailableContracts.Purge();
#endif // CLIENT_DLL

	GCSDK::CGCClientSharedObjectCache *pSOCache = GCClientSystem()->GetSOCache( m_steamID );
	if ( pSOCache && GetProtoScriptObjDefManager()->BDefinitionsLoaded() )
	{
		//
		// Reward and Node credits
		//
#ifndef GAME_DLL
		auto pClientAccount = pSOCache->GetSingleton< CEconGameAccountClient >();
		if ( !pClientAccount )
		{
			Assert( false );
			Warning( "No CEconGameAccountClient to grab reward and node credits!\n" );
			return;
		}
		m_nRewardCredits = pClientAccount->Obj().quest_reward_credits();
#endif // GAME_DLL

		// 
		// Nodes
		//
#ifdef CLIENT_DLL
		LoadLocalNodes();
		CUtlVector< uint32 > vecHiddenNodeIDs;
#endif
		auto *pNodesCache = pSOCache->FindTypeCache( CQuestMapNode::k_nTypeID );
		if ( pNodesCache )
		{
			for( uint32 i=0; i < pNodesCache->GetCount(); ++i )
			{
				CQuestMapNode* pNode = (CQuestMapNode*)pNodesCache->GetObject( i );
#ifdef CLIENT_DLL
				if ( BIsLocalNodeDef( pNode->GetNodeDefinition() ) )
				{
					vecHiddenNodeIDs.AddToTail( pNode->Obj().node_id() );
					continue;
				}
#endif
				if ( pNode->GetNodeDefinition() != NULL )
				{
					m_mapNodes.Insert( pNode->Obj().defindex(), pNode );
				}
				else
				{
					Assert( false );
					Warning( "Node %llu has defindex %d, which doesn't exist!\n", pNode->GetID(), pNode->Obj().defindex() );
				}
			}

#ifdef CLIENT_DLL
			FOR_EACH_MAP_FAST( s_mapLocalNodes, i )
			{
				if ( s_mapLocalNodes[ i ]->GetNodeDefinition() )
				{
					m_mapNodes.InsertOrReplace( s_mapLocalNodes.Key( i ), s_mapLocalNodes[ i ] );
				}
			}
#endif

			FOR_EACH_MAP_FAST( m_mapNodes, i )
			{
				const CQuestMapNode* pNode = m_mapNodes[ i ];
				auto nStarType = pNode->GetNodeDefinition()->GetStarType();

				for( int j = 0; j < EQuestPoints_ARRAYSIZE; ++j )
				{
					m_nTotalMedals[ j ] += 1;

					// If they collected it, add one
					if ( pNode->BIsMedalEarned( (EQuestPoints)j ) )
					{
						m_nCollectedMedals[ j ] += 1;
						GetMapValue( m_mapStarsAvailableToSpend, nStarType ) += 1;
					}
				}

				// Tally up number of activated quests
				++m_nNumUnlockedNodes;
				GetMapValue( m_mapStarsAvailableToSpend, nStarType ) -= pNode->GetNodeDefinition()->GetNumStarsToUnlock();
			}
		}

		auto& mapNodeDefs = GetProtoScriptObjDefManager()->GetDefinitionMapForType( DEF_TYPE_QUEST_MAP_NODE );
		FOR_EACH_MAP_FAST( mapNodeDefs, i )
		{
			const CQuestMapNodeDefinition* pNodeDef = (const CQuestMapNodeDefinition*)mapNodeDefs[ i ];
			auto pNode = GetQuestMapNode( pNodeDef->GetDefIndex() );
			bool bBronzeMedalEarned = ( pNode && pNode->BIsMedalEarned( QUEST_POINTS_NOVICE ) );
			if ( pNodeDef->BCanUnlock( *this ) && !bBronzeMedalEarned )
			{
				// Tally up locked, but requirements met (unlockable)
				++m_nLockedAndRequirementsMetNodes;
#ifdef CLIENT_DLL
				m_mapRegionHasAvailableContracts.Insert( pNodeDef->GetRegionDefIndex(), true );
#endif
			}

#ifdef CLIENT_DLL
			CUtlMap< uint32, bool > mapConnectedNodeCondition;
			pNodeDef->GetConnectedNodes( mapConnectedNodeCondition );
			FOR_EACH_MAP_FAST( mapConnectedNodeCondition, j )
			{
				uint64 key = GetNodeDefPairKey( mapConnectedNodeCondition.Key( j ), pNodeDef->GetDefIndex() );

				if ( m_mapNodeConnections.Find( key ) == m_mapNodeConnections.InvalidIndex() )
				{
					m_mapNodeConnections.Insert( key, mapConnectedNodeCondition[ j ] );
				}
			}
#endif
			// Tally up how many stars they COULD go earn right now
			auto nStarType = pNodeDef->GetStarType();
			for( int j=0; j < EQuestPoints_ARRAYSIZE; ++j )
			{
				// Skip stars that arent earned
				if ( !pNodeDef->BIsMedalOffered( (EQuestPoints)j ) )
					continue;

				if ( pNode && pNode->BIsMedalEarned( (EQuestPoints)j ) )
					GetMapValue( m_mapStarsEarned, nStarType ) += 1;

				GetMapValue( m_mapStarsTotal, nStarType ) += 1;		
			}
		}

		//
		// Quests
		//
		auto *pQuestsCache = pSOCache->FindTypeCache( CQuest::k_nTypeID );
		if ( pQuestsCache )
		{
			for( uint32 i=0; i < pQuestsCache->GetCount(); ++i )
			{
#ifdef CLIENT_DLL
				if ( vecHiddenNodeIDs.HasElement( ( (CQuest*)pQuestsCache->GetObject( i ) )->GetSourceNodeID() ) )
					continue;
#endif
				m_vecQuests.AddToTail( (CQuest*)pQuestsCache->GetObject( i ) );

				if ( m_vecQuests.Tail()->Obj().active() )
				{
					// we should only have one active quest at a time
					Assert( m_nActiveQuestIndex == m_vecQuests.InvalidIndex() );
					m_nActiveQuestIndex = m_vecQuests.Count() - 1;
				}
			}
		}

#ifdef CLIENT_DLL
		FOR_EACH_MAP_FAST( s_mapLocalQuests, i )
		{
			if ( !s_mapLocalQuests[ i ]->GetDefinition() )
				continue;

			m_vecQuests.AddToTail( s_mapLocalQuests[ i ] );
			if ( s_mapLocalQuests[ i ]->Obj().active() )
			{
				m_nActiveQuestIndex = m_vecQuests.Count() - 1;
			}
		}
#endif

		//
		// Reward purchases
		//
		auto *pRewardsCache = pSOCache->FindTypeCache( CQuestMapRewardPurchase::k_nTypeID );
		if ( pRewardsCache )
		{
			for( uint32 i=0; i < pRewardsCache->GetCount(); ++i )
			{
				const CQuestMapRewardPurchase* pPurchase = (CQuestMapRewardPurchase*)pRewardsCache->GetObject( i );
				m_mapRewardDefindexPurchases.InsertOrReplace( pPurchase->Obj().defindex(), pPurchase->Obj().count() );
			}
		}

#ifdef CLIENT_DLL
		// Tell everyone the state of the quest map changed
		IGameEvent *event = gameeventmanager->CreateEvent( "quest_map_data_changed" );
		if ( event )
		{
			gameeventmanager->FireEventClientSide( event );
		}
#endif

	}
}

QUESTHELPER_CONSTNESS CQuestMapNode* CQuestMapHelper::GetQuestMapNode( uint32 nNodeDef ) const
{
	auto idx = m_mapNodes.Find( nNodeDef );
	if ( idx != m_mapNodes.InvalidIndex() )
	{
		return m_mapNodes[ idx ];
	}

	return NULL;
}

QUESTHELPER_CONSTNESS CQuestMapNode* CQuestMapHelper::GetQuestMapNodeByID( uint32 nNodeID ) QUESTHELPER_CONSTNESS
{
	FOR_EACH_MAP_FAST( m_mapNodes, i )
	{
		if ( m_mapNodes[ i ]->Obj().node_id() == nNodeID )
			return m_mapNodes[ i ];
	}

	return NULL;
}

QUESTHELPER_CONSTNESS CQuest* CQuestMapHelper::GetQuestForNode( uint32 nNodeID ) const
{ 
	FOR_EACH_VEC( m_vecQuests, i )
	{
		if ( m_vecQuests[ i ]->Obj().quest_map_node_source_id() == nNodeID )
			return m_vecQuests[ i ];
	}

	return NULL;
}

QUESTHELPER_CONSTNESS CQuest* CQuestMapHelper::GetQuestByID( uint32 nQuestID ) QUESTHELPER_CONSTNESS
{
	FOR_EACH_VEC( m_vecQuests, i )
	{
		if ( m_vecQuests[ i ]->Obj().quest_id() == nQuestID )
			return m_vecQuests[ i ];
	}

	return NULL;
}

QUESTHELPER_CONSTNESS CQuest* CQuestMapHelper::GetQuestByDefindex( uint32 nDefIndex ) const
{
	FOR_EACH_VEC( m_vecQuests, i )
	{
		if ( m_vecQuests[ i ]->Obj().defindex() == nDefIndex )
			return m_vecQuests[ i ];
	}

	return NULL;
}