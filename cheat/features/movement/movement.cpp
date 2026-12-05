#include "includes.h"

Movement g_movement{ };;

void Movement::JumpRelated( ) {
	if( g_cl.m_local->m_MoveType( ) == MOVETYPE_NOCLIP )
		return;

	if( ( g_cl.m_cmd->m_buttons & IN_JUMP ) && !( g_cl.m_flags & FL_ONGROUND ) ) {
		// bhop.
		if( g_menu.main.movement.bhop.get( ) )
			g_cl.m_cmd->m_buttons &= ~IN_JUMP;

		// duck jump ( crate jump ).
		if( g_menu.main.movement.airduck.get( ) )
			g_cl.m_cmd->m_buttons |= IN_DUCK;
	}
}

void Movement::Rotate( float angle ) {
	float  rot, forward;

	rot = math::deg_to_rad( g_cl.m_cmd->m_view_angles.y - angle );
	forward = std::cos( rot ) * g_cl.m_cmd->m_forward_move - std::sin( rot ) * g_cl.m_cmd->m_side_move;

	g_cl.m_cmd->m_side_move = std::sin( rot ) * g_cl.m_cmd->m_forward_move + std::cos( rot ) * g_cl.m_cmd->m_side_move;
	g_cl.m_cmd->m_forward_move = forward;
}

void Movement::Strafe( ) {
	vec3_t velocity;
	float  yaw, offset, velocity_angle, speed, ideal, correct, velocity_delta;

	if( !g_menu.main.movement.autostrafe.get( ) )
		return;

	// don't strafe while noclipping or on ladders..
	if( g_cl.m_local->m_MoveType( ) == MOVETYPE_NOCLIP || g_cl.m_local->m_MoveType( ) == MOVETYPE_LADDER )
		return;

	if( g_cl.PredictLand( 1 ) || ( g_cl.m_flags & FL_ONGROUND ) )
		return;

	velocity = g_cl.m_local->m_vecVelocity( );

	yaw = math::NormalizedAngle( g_cl.m_view_angles.y );

	offset = 0.f;
	if( g_cl.m_cmd->m_buttons & IN_MOVELEFT )
		offset += 90.f;
	if( g_cl.m_cmd->m_buttons & IN_MOVERIGHT )
		offset -= 90.f;
	if( g_cl.m_cmd->m_buttons & IN_FORWARD )
		offset *= .5f;
	else if( g_cl.m_cmd->m_buttons & IN_BACK )
		offset = ( -offset * .5f ) + 180.f;

	yaw += offset;

	velocity_angle = math::rad_to_deg( std::atan2( velocity.y, velocity.x ) );
	if( velocity_angle < 0.f )
		velocity_angle += 360.f;

	velocity_angle -= std::round( velocity_angle / 360.f ) * 360.f;

	speed = velocity.length_2d( );
	ideal = ( speed > 0.f ) ? math::rad_to_deg( std::atan2( 15.f, speed ) ) : 0.f;
	math::clamp( ideal, 0.f, 45.f );

	correct = ideal * 2.f;
	g_cl.m_cmd->m_forward_move = 0.f;
	velocity_delta = math::NormalizedAngle( yaw - velocity_angle );

	if( ( std::abs( velocity_delta ) > 170.f || velocity_delta > correct ) && speed > 80.f ) {
		yaw = correct + velocity_angle;
		g_cl.m_cmd->m_side_move = -450.f;
		Rotate( math::NormalizedAngle( yaw ) );
		return;
	}

	m_strafe_flip = !m_strafe_flip;

	if( -correct <= velocity_delta || speed <= 80.f ) {
		if( m_strafe_flip ) {
			yaw -= ideal;
			g_cl.m_cmd->m_side_move = -450.f;
		}

		else {
			yaw += ideal;
			g_cl.m_cmd->m_side_move = 450.f;
		}
		Rotate( math::NormalizedAngle( yaw ) );
	}

	else {
		yaw = velocity_angle - correct;
		g_cl.m_cmd->m_side_move = 450.f;
		Rotate( math::NormalizedAngle( yaw ) );
	}
}

void Movement::FixMove( CUserCmd *cmd, const ang_t &wish_angles ) {
	vec3_t  move, dir;
	float   delta, len;
	ang_t   move_angle;

	// roll nospread fix.
	if( !( g_cl.m_flags & FL_ONGROUND ) && cmd->m_view_angles.z != 0.f )
		cmd->m_side_move = 0.f;

	// convert movement to vector.
	move = { cmd->m_forward_move, cmd->m_side_move, 0.f };

	// get move length and ensure we're using a unit vector ( vector with length of 1 ).
	len = move.normalize( );
	if( !len )
		return;

	// convert move to an angle.
	math::VectorAngles( move, move_angle );

	// calculate yaw delta.
	delta = ( cmd->m_view_angles.y - wish_angles.y );

	// accumulate yaw delta.
	move_angle.y += delta;

	// calculate our new move direction.
	// dir = move_angle_forward * move_length
	math::AngleVectors( move_angle, &dir );

	// scale to og movement.
	dir *= len;

	// fix ladder and noclip.
	if( g_cl.m_local->m_MoveType( ) == MOVETYPE_LADDER ) {
		// invert directon for up and down.
		if( cmd->m_view_angles.x >= 45.f && wish_angles.x < 45.f && std::abs( delta ) <= 65.f )
			dir.x = -dir.x;

		// write to movement.
		cmd->m_forward_move = dir.x;
		cmd->m_side_move = dir.y;

		// set new button flags.
		if( cmd->m_forward_move > 200.f )
			cmd->m_buttons |= IN_FORWARD;

		else if( cmd->m_forward_move < -200.f )
			cmd->m_buttons |= IN_BACK;

		if( cmd->m_side_move > 200.f )
			cmd->m_buttons |= IN_MOVERIGHT;

		else if( cmd->m_side_move < -200.f )
			cmd->m_buttons |= IN_MOVELEFT;
	}

	// we are moving normally.
	else {
		// we must do this for pitch angles that are out of bounds.
		if( cmd->m_view_angles.x < -90.f || cmd->m_view_angles.x > 90.f )
			dir.x = -dir.x;

		// set move.
		cmd->m_forward_move = dir.x;
		cmd->m_side_move = dir.y;

		// set new button flags.
		if( cmd->m_forward_move > 0.f )
			cmd->m_buttons |= IN_FORWARD;

		else if( cmd->m_forward_move < 0.f )
			cmd->m_buttons |= IN_BACK;

		if( cmd->m_side_move > 0.f )
			cmd->m_buttons |= IN_MOVERIGHT;

		else if( cmd->m_side_move < 0.f )
			cmd->m_buttons |= IN_MOVELEFT;
	}

	// strip old flags.
	cmd->m_buttons &= ~( IN_FORWARD | IN_BACK | IN_MOVELEFT | IN_MOVERIGHT );
}

void Movement::AutoPeek( ) {
	// set to invert if we press the button.
	if( g_input.GetKeyState( g_menu.main.movement.autopeek.get( ) ) ) {
		if( g_cl.m_old_shot )
			m_invert = true;

		vec3_t move{ g_cl.m_cmd->m_forward_move, g_cl.m_cmd->m_side_move, 0.f };

		if( m_invert ) {
			move *= -1.f;
			g_cl.m_cmd->m_forward_move = move.x;
			g_cl.m_cmd->m_side_move = move.y;
		}
	}

	else m_invert = false;

	if( g_aimbot.m_stop ) {
		Movement::QuickStop( );
	}
}

void Movement::QuickStop( ) {
	// convert velocity to angular momentum.
	ang_t angle;
	math::VectorAngles( g_cl.m_local->m_vecVelocity( ), angle );

	// get our current speed of travel.
	float speed = g_cl.m_local->m_vecVelocity( ).length( );

	// fix direction by factoring in where we are looking.
	angle.y = g_cl.m_view_angles.y - angle.y;

	// convert corrected angle back to a direction.
	vec3_t direction;
	math::AngleVectors( angle, &direction );

	if( speed > 20.f ) {
		g_cl.m_cmd->m_forward_move = direction.x * -450.f;
		g_cl.m_cmd->m_side_move = direction.y * -450.f;
	}
	else {
		g_cl.m_cmd->m_forward_move = 0.f;
		g_cl.m_cmd->m_side_move = 0.f;
	}
}

void Movement::FakeWalk( ) {
	vec3_t velocity{ g_cl.m_local->m_vecVelocity( ) };
	int    ticks{ }, max{ 14 };

	if( !g_input.GetKeyState( g_menu.main.movement.fakewalk.get( ) ) )
		return;

	if( !g_cl.m_local->GetGroundEntity( ) )
		return;

	// calculate friction.
	float friction = g_csgo.sv_friction->GetFloat( ) * g_cl.m_local->m_surfaceFriction( );

	for( ; ticks < g_cl.m_max_lag; ++ticks ) {
		// calculate speed.
		float speed = velocity.length( );

		// if too slow return.
		if( speed <= 0.1f )
			break;

		// bleed off some speed, but if we have less than the bleed, threshold, bleed the threshold amount.
		float control = std::max( speed, g_csgo.sv_stopspeed->GetFloat( ) );

		// calculate the drop amount.
		float drop = control * friction * g_csgo.m_globals->m_interval;

		// scale the velocity.
		float newspeed = std::max( 0.f, speed - drop );

		if( newspeed != speed ) {
			// determine proportion of old speed we are using.
			newspeed /= speed;

			// adjust velocity according to proportion.
			velocity *= newspeed;
		}
	}

	// zero forwardmove and sidemove.
	if( ticks > ( ( max - 2 ) - g_csgo.m_cl->m_choked_commands ) || !g_csgo.m_cl->m_choked_commands || g_csgo.m_cl->m_choked_commands >= g_cl.m_max_lag - 2 ) {
		Movement::QuickStop( );
	}
}
