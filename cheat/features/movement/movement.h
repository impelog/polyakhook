#pragma once

class Movement {
public:
	bool   m_invert;
	bool   m_strafe_flip;

public:
	void  JumpRelated( );
	void  Strafe( );
	void  Rotate( float angle );
	void  FixMove( CUserCmd* cmd, const ang_t& old_angles );
	void  AutoPeek( );
	void  QuickStop( );
	void  FakeWalk( );
};

extern Movement g_movement;