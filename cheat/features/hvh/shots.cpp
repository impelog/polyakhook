#include "includes.h"

Shots g_shots{ };

ShotSnapshot::ShotSnapshot( const LagRecord& record, int bone_count )
	: m_mode{ record.m_mode }, m_eye_yaw{ record.m_eye_angles.y } {
	m_state.m_bone_count = bone_count;
	std::memcpy( m_state.m_bones, record.m_bones, sizeof( BoneArray ) * bone_count );
	m_state.m_origin = m_state.m_abs_origin = record.m_pred_origin;
	m_state.m_mins = record.m_mins;
	m_state.m_maxs = record.m_maxs;
	m_state.m_abs_ang = record.m_abs_ang;
}

void Shots::reset( ) {
	m_hits.clear( );
	m_impacts.clear( );
	m_shots.clear( );
	m_vis_impacts.clear( );
}

void Shots::OnShotFire( Player *target, float damage, int bullets, const LagRecord *record ) {
	if ( !target || !g_cl.m_local )
		return;

	const int index = target->index( );
	if ( index < 1 || index > static_cast< int >( g_aimbot.m_players.size( ) ) )
		return;

	player_info_t info;
	if ( !g_csgo.m_engine->GetPlayerInfo( index, &info ) )
		return;

	// setup new shot data.
	ShotRecord shot;
	shot.m_target_user_id = info.m_user_id;
	shot.m_target_spawn_time = target->m_flSpawnTime( );
	if ( record && record->m_setup && record->m_player == target ) {
		constexpr int max_bones = _countof( record->m_bones );
		const int bone_count = target->m_BoneCache( ).m_CachedBoneCount;
		if ( bone_count > 0 && bone_count <= max_bones )
			shot.m_snapshot = std::make_shared< ShotSnapshot >( *record, bone_count );
	}
	shot.m_time = game::TICKS_TO_TIME( g_cl.m_local->m_nTickBase( ) );
	shot.m_lat = g_cl.m_latency;
	shot.m_damage = damage;
	shot.m_pos = g_cl.m_local->GetShootPosition( );

	// increment total shots on this player.
	++g_aimbot.m_players[ index - 1 ].m_shots;
	
	// add to tracks.
	m_shots.push_front( std::move( shot ) );
	
	// no need to keep an insane amount of shots.
	while ( m_shots.size( ) > 128 )
		m_shots.pop_back( );
}

void Shots::OnImpact( IGameEvent *evt ) {
	int        attacker;
	vec3_t     pos, dir, start, end;
	float      time;
	CGameTrace trace;

	// screw this.
	if ( !evt || !g_cl.m_local )
		return;

	// get attacker, if its not us, screw it.
	attacker = g_csgo.m_engine->GetPlayerForUserID( evt->m_keys->FindKey( HASH( "userid" ) )->GetInt( ) );
	if ( attacker != g_csgo.m_engine->GetLocalPlayer( ) )
		return;

	// decode impact coordinates and convert to vec3.
	pos = {
		evt->m_keys->FindKey( HASH( "x" ) )->GetFloat( ),
		evt->m_keys->FindKey( HASH( "y" ) )->GetFloat( ),
		evt->m_keys->FindKey( HASH( "z" ) )->GetFloat( )
	};

	// get prediction time at this point.
	time = game::TICKS_TO_TIME( g_cl.m_local->m_nTickBase( ) );

	// add to visual impacts if we have features that rely on it enabled.
	// todo - dex; need to match shots for this to have proper GetShootPosition, don't really care to do it anymore.
	if ( g_menu.main.visuals.impact_beams.get( ) )
		m_vis_impacts.push_back( { pos, g_cl.m_local->GetShootPosition( ), g_cl.m_local->m_nTickBase( ) } );

	// we did not take a shot yet.
	if ( m_shots.empty( ) )
		return;

	struct ShotMatch_t { float delta; ShotRecord *shot; };
	ShotMatch_t match;
	match.delta = std::numeric_limits< float >::max( );
	match.shot = nullptr;

	// iterate all shots.
	for ( auto &s : m_shots ) {

		// this shot was already matched
		// with a 'bullet_impact' event.
		if ( s.m_matched )
			continue;

		// add the latency to the time when we shot.
		// to predict when we would receive this event.
		float predicted = s.m_time + s.m_lat;

		// get the delta between the current time
		// and the predicted arrival time of the shot.
		float delta = std::abs( time - predicted );

		// fuck this.
		if ( delta > 1.f )
			continue;

		// store this shot as being the best for now.
		if ( delta < match.delta ) {
			match.delta = delta;
			match.shot = &s;
		}
	}

	// no valid shotrecord was found.
	ShotRecord *shot = match.shot;
	if ( !shot )
		return;

	// this shot was matched.
	shot->m_matched = true;

	// create new impact instance that we can match with a player hurt.
	ImpactRecord impact;
	impact.m_shot = *shot;
	impact.m_tick = g_cl.m_local->m_nTickBase( );
	impact.m_pos = pos;

	// add to track.
	m_impacts.push_front( std::move( impact ) );

	// no need to keep an insane amount of impacts.
	while ( m_impacts.size( ) > 128 )
		m_impacts.pop_back( );

	// nospread mode.
	const ShotSnapshot *snapshot = shot->m_snapshot.get( );
	if ( g_menu.main.config.mode.get( ) == 1 || !snapshot )
		return;

	const int index = g_csgo.m_engine->GetPlayerForUserID( shot->m_target_user_id );
	if ( index < 1 || index > static_cast< int >( g_aimbot.m_players.size( ) ) )
		return;

	Player *target = g_csgo.m_entlist->GetClientEntity< Player * >( index );
	if ( !target || !target->IsPlayer( ) || !target->alive( ) || target->m_flSpawnTime( ) != shot->m_target_spawn_time )
		return;

	const CBoneCache& cache = target->m_BoneCache( );
	if ( !cache.m_pCachedBones || cache.m_CachedBoneCount != snapshot->m_state.m_bone_count )
		return;

	AimPlayer *data = &g_aimbot.m_players[ index - 1 ];

	// we are going to alter this player.
	// store all his og data.
	BackupRecord backup;
	backup.store( target );

	// write historical matrix of the time that we shot
	// into the games bone cache, so we can trace against it.
	snapshot->m_state.restore( target );

	// start position of trace is where we took the shot.
	start = shot->m_pos;

	// the impact pos contains the spread from the server
	// which is generated with the server seed, so this is where the bullet
	// actually went, compute the direction of this from where the shot landed
	// and from where we actually took the shot.
	dir = ( pos - start ).normalized( );

	// get end pos by extending direction forward.
	// todo; to do this properly should save the weapon range at the moment of the shot, cba..
	end = start + ( dir * 8192.f );

	// intersect our historical matrix with the path the shot took.
	g_csgo.m_engine_trace->ClipRayToEntity( Ray( start, end ), CS_MASK_SHOOT | CONTENTS_HITBOX, target, &trace );
	backup.restore( target );

	// we did not hit jackshit, or someone else.
	if ( !trace.m_entity || !trace.m_entity->IsPlayer( ) || trace.m_entity != target )
		g_notify.add( XOR( "shot missed due to spread\n" ) );

	// we should have 100% hit this player..
	// this is a miss due to wrong angles.
	else if ( trace.m_entity == target ) {
		size_t mode = snapshot->m_mode;

		// if we miss a shot on body update.
		// we can chose to stop shooting at them.
		if ( mode == Resolver::Modes::RESOLVE_BODY )
			++data->m_body_index;

		else if ( mode == Resolver::Modes::RESOLVE_STAND )
			++data->m_stand_index;

		else if ( mode == Resolver::Modes::RESOLVE_STAND2 )
			++data->m_stand_index2;

		++data->m_missed_shots;
	}
}

void Shots::OnHurt( IGameEvent *evt ) {
	int         attacker, victim, group, hp;
	float       damage;
	std::string name;

	if ( !evt || !g_cl.m_local )
		return;

	attacker = g_csgo.m_engine->GetPlayerForUserID( evt->m_keys->FindKey( HASH( "attacker" ) )->GetInt( ) );
	victim = g_csgo.m_engine->GetPlayerForUserID( evt->m_keys->FindKey( HASH( "userid" ) )->GetInt( ) );

	// skip invalid player indexes.
	// should never happen? world entity could be attacker, or a nade that hits you.
	if ( attacker < 1 || attacker > 64 || victim < 1 || victim > 64 )
		return;

	// we were not the attacker or we hurt ourselves.
	else if ( attacker != g_csgo.m_engine->GetLocalPlayer( ) || victim == g_csgo.m_engine->GetLocalPlayer( ) )
		return;

	// get hitgroup.
	// players that get naded ( DMG_BLAST ) or stabbed seem to be put as HITGROUP_GENERIC.
	group = evt->m_keys->FindKey( HASH( "hitgroup" ) )->GetInt( );

	// invalid hitgroups ( note - dex; HITGROUP_GEAR isn't really invalid, seems to be set for hands and stuff? ).
	if ( group == HITGROUP_GEAR )
		return;

	// get the player that was hurt.
	Player *target = g_csgo.m_entlist->GetClientEntity< Player * >( victim );
	if ( !target )
		return;

	// get player info.
	player_info_t info;
	if ( !g_csgo.m_engine->GetPlayerInfo( victim, &info ) )
		return;

	// get player name;
	name = std::string( info.m_name ).substr( 0, 24 );

	// get damage reported by the server.
	damage = ( float )evt->m_keys->FindKey( HASH( "dmg_health" ) )->GetInt( );

	// get remaining hp.
	hp = evt->m_keys->FindKey( HASH( "health" ) )->GetInt( );

	// hitmarker.
	if ( g_menu.main.misc.hitmarker.get( ) ) {
		g_visuals.m_hit_duration = 1.f;
		g_visuals.m_hit_start = g_csgo.m_globals->m_curtime;
		g_visuals.m_hit_end = g_visuals.m_hit_start + g_visuals.m_hit_duration;

		g_csgo.m_sound->EmitAmbientSound( XOR( "buttons/arena_switch_press_02.wav" ), 1.f );
	}

	// print this shit.
	if ( g_menu.main.misc.notifications.get( 1 ) ) {
		std::string out = tfm::format( XOR( "hit %s in the %s for %i (%i remaining)\n" ), name, m_groups[ group ], ( int )damage, hp );
		g_notify.add( out );
	}

	if ( group == HITGROUP_GENERIC )
		return;

	// if we hit a player, mark vis impacts.
	if ( !m_vis_impacts.empty( ) ) {
		for ( auto &i : m_vis_impacts ) {
			if ( i.m_tickbase == g_cl.m_local->m_nTickBase( ) )
				i.m_hit_player = true;
		}
	}

	// no impacts to match.
	if ( m_impacts.empty( ) )
		return;

	const ImpactRecord *impact{ nullptr };

	// iterate stored impacts.
	for ( const auto &i : m_impacts ) {

		// this impact doesnt match with our current hit.
		if ( i.m_tick != g_cl.m_local->m_nTickBase( ) )
			continue;

		// wrong player.
		if ( i.m_shot.m_target_user_id != info.m_user_id || i.m_shot.m_target_spawn_time != target->m_flSpawnTime( ) )
			continue;

		// shit fond.
		impact = &i;
		break;
	}

	// no impact matched.
	if ( !impact )
		return;

	// setup new data for hit track and push to hit track.
	HitRecord hit;
	hit.m_impact = *impact;
	hit.m_group = group;
	hit.m_damage = damage;

	m_hits.push_front( std::move( hit ) );

	while ( m_hits.size( ) > 128 )
		m_hits.pop_back( );

	AimPlayer *data = &g_aimbot.m_players[ target->index( ) - 1 ];
	if ( !data )
		return;

	// we hit, reset missed shots counter.
	data->m_missed_shots = 0;

	const ShotSnapshot *snapshot = impact->m_shot.m_snapshot.get( );
	if ( !snapshot )
		return;

	size_t mode = snapshot->m_mode;

	// if we miss a shot on body update.
	// we can chose to stop shooting at them.
	if ( mode == Resolver::Modes::RESOLVE_BODY && data->m_body_index > 0 )
		--data->m_body_index;

	else if ( mode == Resolver::Modes::RESOLVE_STAND && data->m_stand_index > 0 )
		--data->m_stand_index;

	else if ( mode == Resolver::Modes::RESOLVE_STAND2 && data->m_stand_index2 > 0 )
		--data->m_stand_index2;

	if ( group == HITGROUP_HEAD || group == HITGROUP_RIGHTLEG || group == HITGROUP_LEFTLEG ) {
		switch( mode ) {
		case Resolver::Modes::RESOLVE_STAND:
			data->m_prefer_stand.clear( );
			data->m_prefer_stand.push_front( snapshot->m_eye_yaw );
			break;

		case Resolver::Modes::RESOLVE_AIR:
			data->m_prefer_air.clear( );
			data->m_prefer_air.push_front( snapshot->m_eye_yaw );
			break;

		default:
			break;
		}
	}
}
