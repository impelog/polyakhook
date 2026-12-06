#pragma once

class ShotSnapshot {
public:
	ShotSnapshot( const LagRecord& record, int bone_count );

public:
	BackupRecord m_state;
	size_t       m_mode;
	float        m_eye_yaw;
};

class ShotRecord {
public:
	int         m_target_user_id{};
	float       m_target_spawn_time{};
	std::shared_ptr< const ShotSnapshot > m_snapshot;
	float       m_time{}, m_lat{}, m_damage{};
	vec3_t      m_pos;
	bool        m_matched{};
};

class VisualImpactData_t {
public:
    vec3_t m_impact_pos, m_shoot_pos;
    int    m_tickbase;
    bool   m_ignore, m_hit_player;

public:
    __forceinline VisualImpactData_t( const vec3_t &impact_pos, const vec3_t &shoot_pos, int tickbase ) : 
        m_impact_pos{ impact_pos }, m_shoot_pos{ shoot_pos }, m_tickbase{ tickbase }, m_ignore{ false }, m_hit_player{ false } {}
};

class ImpactRecord {
public:
	ShotRecord  m_shot;
	int         m_tick{};
	vec3_t      m_pos;
};

class HitRecord {
public:
	ImpactRecord m_impact;
	int          m_group{ -1 };
	float        m_damage{};
};

class Shots {
private:
    std::array< std::string, 8 > m_groups = {
        XOR( "body" ),
		XOR( "head" ),
		XOR( "chest" ),
		XOR( "stomach" ),
		XOR( "left arm" ),
		XOR( "right arm" ),
		XOR( "left leg" ),
		XOR( "right leg" )
    };

public:
	void reset( );
	void OnShotFire( Player* target, float damage, int bullets, const LagRecord* record );
	void OnImpact( IGameEvent* evt );
	void OnHurt( IGameEvent* evt );

public:
	std::deque< ShotRecord >          m_shots;
    std::vector< VisualImpactData_t > m_vis_impacts;
	std::deque< ImpactRecord >        m_impacts;
	std::deque< HitRecord >           m_hits;
};

extern Shots g_shots;
