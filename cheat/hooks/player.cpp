#include "includes.h"

bool __fastcall setup_bones::hook(void* ecx, void* edx, BoneArray* bone_to_world_out, int max_bones, int bone_mask, float curtime) {
	if (!ecx)
		return false;

	Player* player = reinterpret_cast<Player*>(reinterpret_cast<uintptr_t>(ecx) - 0x4);
	if (!player || !player->IsPlayer() || !player->alive())
		return original(ecx, edx, bone_to_world_out, max_bones, bone_mask, curtime);

	if (allow) {
		player->InvalidateBoneCache();
		return original(ecx, edx, bone_to_world_out, max_bones, bone_mask, curtime);
	}

	const CBoneCache& cache = player->m_BoneCache();
	if (player->dormant() || !cache.m_pCachedBones || cache.m_CachedBoneCount <= 0 || cache.m_CachedBoneCount > 128
		|| !(player->m_flLastBoneSetupTime() > -FLT_MAX) || (bone_to_world_out && max_bones < cache.m_CachedBoneCount))
		return original(ecx, edx, bone_to_world_out, max_bones, bone_mask, curtime);

	if (bone_to_world_out && bone_to_world_out != cache.m_pCachedBones)
		player->GetBones(bone_to_world_out);

	return true;
}

void __fastcall interpolate_server_entities::hook( ) {
	original( );

	for( int i{ 1 }; i <= g_csgo.m_globals->m_max_clients; ++i ) {
		Player* player = g_csgo.m_entlist->GetClientEntity< Player* >( i );
		if( !player || !player->alive( ) || player->dormant( ) )
			continue;

		CBoneCache& cache = player->m_BoneCache( );
		if( !cache.m_pCachedBones || cache.m_CachedBoneCount <= 0 || cache.m_CachedBoneCount > 128 )
			continue;

		const int backup_effects = player->m_fEffects( );
		const bool backup_allow = setup_bones::allow;
		if( !player->m_bIsLocalPlayer( ) )
			player->AddEffect( EF_NOINTERP );

		setup_bones::allow = true;
		player->SetupBones( cache.m_pCachedBones, cache.m_CachedBoneCount, BONE_USED_BY_ANYTHING, g_csgo.m_globals->m_curtime );
		setup_bones::allow = backup_allow;
		player->m_fEffects( ) = backup_effects;
	}
}

void Hooks::DoExtraBoneProcessing( int a2, int a3, int a4, int a5, int a6, int a7 ) {

	// server does not call this.
	return;
}

void Hooks::BuildTransformations( int a2, int a3, int a4, int a5, int a6, int a7 ) {
	// cast thisptr to player ptr.
	Player* player = ( Player* )this;

	// get bone jiggle.
	int bone_jiggle = *reinterpret_cast< int* >( uintptr_t( player ) + 0x291C );

	// null bone jiggle to prevent attachments from jiggling around.
	*reinterpret_cast< int* >( uintptr_t( player ) + 0x291C ) = 0;

	// call og.
	g_hooks.m_BuildTransformations( this, a2, a3, a4, a5, a6, a7 );

	// restore bone jiggle.
	*reinterpret_cast< int* >( uintptr_t( player ) + 0x291C ) = bone_jiggle;
}

void __fastcall update_clientside_animation::hook(Player* player) {
	if (!player)
		return;

	if (!player->alive())
		return original(player);

	if (!allow)
		return;

	original(player);
}

void update_clientside_animation::update( Player* player ) {
	const bool backup_allow = allow;
	allow = true;
	player->UpdateClientSideAnimation( );
	allow = backup_allow;
}

Weapon *Hooks::GetActiveWeapon( ) {
    Stack stack;

    static Address ret_1 = pattern::find( g_csgo.m_client_dll, XOR( "85 C0 74 1D 8B 88 ? ? ? ? 85 C9" ) );

    // note - dex; stop call to CIronSightController::RenderScopeEffect inside CViewRender::RenderView.
    if( g_menu.main.visuals.noscope.get( ) ) {
        if( stack.ReturnAddress( ) == ret_1 )
            return nullptr;
    }

    return g_hooks.m_GetActiveWeapon( this );
}

void CustomEntityListener::OnEntityCreated( Entity *ent ) {
    if( ent ) {
        // player created.
        if( ent->IsPlayer( ) ) {
		    Player* player = ent->as< Player* >( );

		    // access out player data stucture and reset player data.
		    AimPlayer* data = &g_aimbot.m_players[ player->index( ) - 1 ];
            if( data )
		        data->reset( );

		    // get ptr to vmt instance and reset tables.
		    VMT* vmt = &g_hooks.m_player[ player->index( ) - 1 ];
            if( vmt ) {
                // init vtable with new ptr.
		        vmt->reset( );
		        vmt->init( player );

		        // hook this on every player.
		        g_hooks.m_DoExtraBoneProcessing = vmt->add< Hooks::DoExtraBoneProcessing_t >( Player::DOEXTRABONEPROCESSING, util::force_cast( &Hooks::DoExtraBoneProcessing ) );

		        // local gets special treatment.
		        if( player->index( ) == g_csgo.m_engine->GetLocalPlayer( ) ) {
		        	
                    g_hooks.m_GetActiveWeapon           = vmt->add< Hooks::GetActiveWeapon_t >( Player::GETACTIVEWEAPON, util::force_cast( &Hooks::GetActiveWeapon ) );
                    g_hooks.m_BuildTransformations      = vmt->add< Hooks::BuildTransformations_t >( Player::BUILDTRANSFORMATIONS, util::force_cast( &Hooks::BuildTransformations ) );
                }
            }
        }
	}
}

void CustomEntityListener::OnEntityDeleted( Entity *ent ) {
    // note; IsPlayer doesn't work here because the ent class is CBaseEntity.
	if( ent && ent->index( ) >= 1 && ent->index( ) <= 64 ) {
		Player* player = ent->as< Player* >( );

		// access out player data stucture and reset player data.
		AimPlayer* data = &g_aimbot.m_players[ player->index( ) - 1 ];
        if( data )
		    data->reset( );

		// get ptr to vmt instance and reset tables.
		VMT* vmt = &g_hooks.m_player[ player->index( ) - 1 ];
		if( vmt )
		    vmt->reset( );
	}
}
