// Skeet's grenade proximity warning, reconstructed as C++ from the dump (base 0x43310000).
// Source of truth: skeet_grenades_re.md, "Grenade warning". Names are ours; addresses are skeet's.
// SDK types (Entity, Player, vec3_t, Color, interfaces) are generic Source SDK shapes.
// Parts marked "not decoded" were not fully recovered statically.

#include <algorithm>
#include <cmath>
#include <vector>

// ---------------------------------------------------------------------------------------------
// Tracked list: G+0xBC, std::vector of 0x24-byte entries
// ---------------------------------------------------------------------------------------------
enum WarnKind : int { KIND_HE = 0, KIND_MOLOTOV = 1, KIND_INFERNO = 2 };

struct WarnEntry                      // 0x24
{
	unsigned long handle;             // +0x00  -1 = gone, purged next tracker run
	vec3_t        end;                // +0x04  predicted landing / inferno origin
	float         danger;             // +0x10  HE: damage to local, fire: 0 or 100
	int           kind;               // +0x14  WarnKind
	short         weapon_id;          // +0x18  0x2C HE, 0x2E molotov + inferno
	bool          extinguished;       // +0x1A  smoke covers the landing
	float         start;              // +0x1C
	float         end_time;           // +0x20
};

struct GrenadeWarningFeature          // G
{
	bool                     enabled; // G+0xB8
	std::vector< WarnEntry > list;    // G+0xBC
};

static int g_tex_hegrenade = -1;      // 0x43468E3C
static int g_tex_inferno   = -1;      // 0x4346842C
static int g_tex_bomb_c4   = -1;      // 0x43467DA8 (unused by the warning)

// ---------------------------------------------------------------------------------------------
// Icons: init_grenade_icon_textures 0x433283A5 -> load_svg_texture 0x433B0C29
// ---------------------------------------------------------------------------------------------
static int load_svg_texture( const char* path, int existing_id )
{
	std::vector< uint8_t > file = filesystem_read( path );          // sub_433D25A8, game filesystem
	int w = 0, h = 0;                                               // 0 = native size
	// game's panorama SVG decoder (0x4346D68C), run on the panorama thread (0x4332B8B2), scale -1
	std::vector< uint32_t > rgba = panorama_decode_svg( file, w, h, -1.f );
	for ( uint32_t& px : rgba )                                     // bswap + ror 8: RGBA -> BGRA
		px = _rotr( _byteswap_ulong( px ), 8 );

	if ( existing_id != -1 ) {
		texture_manager->UpdateTexture( existing_id, w, h, rgba.data( ), w * h * 4 );   // slot 20 (+0x50)
		return existing_id;
	}
	return texture_manager->AddTexture( w, h, rgba.data( ), w * h * 4 );               // slot 19 (+0x4C)
}

void init_grenade_icon_textures( )                                  // one caller, 0x4341F74B
{
	// XOR-decoded at runtime in the dump
	g_tex_hegrenade = load_svg_texture( "materials/panorama/images/icons/equipment/hegrenade.svg", g_tex_hegrenade ); // 19.438 x 32
	g_tex_inferno   = load_svg_texture( "materials/panorama/images/icons/equipment/inferno.svg",   g_tex_inferno );   // 30.093 x 28.944
	g_tex_bomb_c4   = load_svg_texture( "materials/panorama/images/icons/ui/bomb_c4.svg",          g_tex_bomb_c4 );
}

// ---------------------------------------------------------------------------------------------
// Tracker: 0x43337BC0, runs on each network update over the updated-entity list
// ---------------------------------------------------------------------------------------------
static bool owner_allows( Player* local, Player* owner, int weapon_id )
{
	if ( !owner || !owner->alive( ) )
		return true;                                                // dead / invalid owner: kept

	if ( owner == local ) {
		if ( weapon_id != 0x2C )
			return false;                                           // own molotov: never
		return cvar( "ff_damage_reduction_grenade_self" ) != 0.f;    // 0x4346A4FC (name inferred)
	}

	if ( owner->m_iTeamNum( ) == local->m_iTeamNum( ) && !cvar( "mp_teammates_are_enemies" ) ) {
		const float reduction = weapon_id == 0x2C ? cvar( "ff_damage_reduction_grenade" )   // 0x4346A7EC
		                                          : cvar( "ff_damage_reduction_other" );     // 0x434685C8 (name inferred)
		return cvar( "mp_friendlyfire" ) != 0.f && reduction != 0.f;
	}
	return true;
}

void grenade_warning_tracker( GrenadeWarningFeature& g, const std::vector< Entity* >& updated )
{
	Player* local = get_local( );
	if ( !local || !( g.enabled || byte_43467CD4 ) )
		return;

	std::erase_if( g.list, []( const WarnEntry& e ) { return e.handle == (unsigned long)-1; } );

	const float interval = globals->interval_per_tick;

	// existing projectiles: re-simulate while they still move
	for ( WarnEntry& e : g.list ) {
		if ( e.kind == KIND_INFERNO )
			continue;
		Entity* ent = entity_from_handle( e.handle );
		if ( !ent || ent->dormant( ) || ent->exploded( ) /* 0x43467210 */ || ( ent->m_fEffects( ) & EF_NODRAW ) || !ent->thrower( ) )
			continue;
		if ( ent->m_vecVelocity( ).length_sqr( ) <= 900.f )
			continue;

		GrenadeSim sim;
		grenade_sim_init( sim, ent );                                // 0x433684B2
		grenade_sim_run( sim );                                      // 0x43369342
		vec3_t end = sim.end;
		if ( e.kind == KIND_HE )
			end.z += 1.f;
		if ( ( end - e.end ).length( ) > 64.f )
			e.end = end;
	}

	// new entities
	for ( Entity* ent : updated ) {
		if ( ent->index( ) <= 64 || find_entry( g, ent->handle( ) ) )
			continue;

		const int cls = ent->class_id( );
		WarnEntry e{};
		e.handle = ent->handle( );

		if ( cls == CInferno ) {
			e.kind = KIND_INFERNO;
			e.weapon_id = 0x2E;
			e.end = ent->m_vecOrigin( );
			e.start = ent->m_nFireEffectTickBegin( ) * interval;
			e.end_time = e.start + 7.f;
			g.list.push_back( e );                                    // sub_433D75C5
			continue;
		}

		float fuse;
		if ( cls == CBaseCSGrenadeProjectile && ent->m_DmgRadius( ) == 350.f ) {   // flashbangs fail this
			e.kind = KIND_HE;  e.weapon_id = 0x2C;  fuse = 1.5f;
		}
		else if ( cls == CMolotovProjectile ) {
			e.kind = KIND_MOLOTOV;  e.weapon_id = 0x2E;  fuse = cvar( "molotov_throw_detonate_time" );
		}
		else
			continue;                                                 // smoke, flash, decoy: never tracked

		if ( !owner_allows( local, ent->thrower( ), e.weapon_id ) )
			continue;

		// time in flight from gravity: dv_z / (g * 0.4 * dt) ticks
		const float elapsed = std::round( ( ent->m_vecInitialVelocity( ).z - ent->m_vecVelocity( ).z ) /
		                                  ( cvar( "sv_gravity" ) * 0.4f * interval ) ) * interval;
		if ( elapsed >= fuse )
			continue;
		e.start = ent->m_flSimulationTime( ) - elapsed;

		GrenadeSim sim;
		grenade_sim_init( sim, ent );
		grenade_sim_run( sim );
		if ( e.kind == KIND_MOLOTOV && !sim.landed_on_non_sky )
			continue;
		e.end = sim.end;
		if ( e.kind == KIND_HE )
			e.end.z += 1.f;
		e.end_time = sim.end_time;
		g.list.push_back( e );                                        // sub_43400F6D
	}
}

// ---------------------------------------------------------------------------------------------
// Danger value: recomputed every tick in grenade_createmove (0x4338AF1C..)
// ---------------------------------------------------------------------------------------------
static bool smoke_covers( const vec3_t& p )
{
	for ( Entity* smoke : active_smokes( ) ) {                        // flagged by 0x4346A530, within 166 u
		const vec3_t d = p - smoke->m_vecOrigin( );
		if ( d.length_2d( ) > 166.f || d.z <= -64.f || d.z >= 120.f )
			continue;
		float r2 = 22500.f;
		if ( d.z > 72.f )      { const float t = ( d.z - 72.f ) / 48.f;  r2 -= 12500.f * t * t; }
		else if ( d.z < 18.f ) { const float t = ( d.z - 12.f ) / -76.f; r2 -= 6116.f * t * t; }
		if ( d.length_2d_sqr( ) < r2 )
			return true;
	}
	return false;
}

static float he_damage( Player* local, const WarnEntry& e, float now )
{
	vec3_t origin = local->m_vecOrigin( );
	const vec3_t vel = local->m_vecVelocity( );
	if ( vel.length_2d_sqr( ) > 400.f )                                // extrapolate to detonation
		origin = hull_trace_move( local, origin, vel * std::clamp( e.end_time - now, 0.2f, 1.6f ) );

	const float d = ( origin - e.end ).length( );
	if ( d > 350.f )
		return 0.f;

	// not decoded: the per-sample visibility loop (sample points on the player, traced from e.end)
	const float visible = visible_fraction( local, origin, e.end );

	float dmg = 99.f * std::exp( -( d * d ) / 27222.22f ) * visible;   // sigma = 350 / 3
	if ( local->m_ArmorValue( ) > 0 )
		dmg *= 0.6f;
	return dmg * friendly_fire_scale( local, e );
}

void grenade_warning_update_danger( GrenadeWarningFeature& g, Player* local, float now )
{
	for ( WarnEntry& e : g.list ) {
		switch ( e.kind ) {
		case KIND_HE:
			e.danger = he_damage( local, e, now );
			break;
		case KIND_MOLOTOV:
			e.extinguished = smoke_covers( e.end );
			e.danger = ( local->m_vecOrigin( ) - e.end ).length( ) <= 150.f ? 100.f : 0.f;
			break;
		case KIND_INFERNO:
			e.danger = 0.f;
			for ( const vec3_t& fire : burning_fire_points( entity_from_handle( e.handle ) ) )
				if ( ( local->m_vecOrigin( ) - fire ).length( ) <= 150.f ) { e.danger = 100.f; break; }
			break;
		}
	}
}

// ---------------------------------------------------------------------------------------------
// HSV lerp: color_lerp_hsv 0x433CF469 (colors are ABGR in the dump)
// ---------------------------------------------------------------------------------------------
Color color_lerp_hsv( Color a, Color b, float t )
{
	float ha, sa, va, hb, sb, vb;
	rgb_to_hsv( a, ha, sa, va );
	rgb_to_hsv( b, hb, sb, vb );
	Color out = hsv_to_rgb( ha + ( hb - ha ) * t, sa + ( sb - sa ) * t, va + ( vb - va ) * t );
	out.a = uint8_t( a.a + ( b.a - a.a ) * t );
	return out;
}

// ---------------------------------------------------------------------------------------------
// Draw: grenade_draw_big 0x433BF4A8..0x433BFDB1
// ---------------------------------------------------------------------------------------------
// world_to_screen 0x433AB8BD + skeet's clamp
static vec2_t warning_position( const vec3_t& p, int W, int H )
{
	bool behind = false;
	vec2_t s = world_to_screen_signed( p, behind );                   // w < 0: w = -w (mirrored)
	s.x = std::clamp( s.x, 50.f, W - 50.f );
	s.y = std::clamp( s.y, 50.f, H - 50.f );
	if ( behind )
		s.y = H - 50.f;                                               // pinned to the bottom edge
	return s;
}

void grenade_warning_draw( GrenadeWarningFeature& g, Renderer* r )
{
	if ( !g.enabled )
		return;

	if ( engine->IsPlayingDemo( ) /* vfunc 0x148 */ || engine->IsHLTV( ) /* 0x174 */ || sub_433DF22C( ) ) {
		g.list.clear( );
		return;
	}

	Player* local = get_local( );
	if ( !local || local->m_lifeState( ) != 0 )                        // 0x43468E78
		return;
	if ( local->m_iObserverMode( ) == 10 && ( spec_mode == 4 || spec_mode == 5 ) )   // 0x43468BD4 / 0x4346A6CC
		return;

	int W, H;
	r->GetScreenSize( W, H );
	const float now = ( globals->tickcount - 1 + globals->interpolation_amount ) * globals->interval_per_tick;
	const vec3_t me = local->GetAbsOrigin( );                          // vfunc 0x28

	for ( WarnEntry& e : g.list ) {
		Entity* ent = entity_from_handle( e.handle );
		if ( !ent ) { e.handle = (unsigned long)-1; continue; }
		if ( ent->m_fEffects( ) & EF_NODRAW )
			continue;
		if ( e.kind != KIND_INFERNO && ent->exploded( ) )
			continue;
		if ( e.extinguished )
			continue;

		float dist;
		if ( e.kind == KIND_INFERNO ) {
			dist = FLT_MAX;
			for ( const vec3_t& fire : burning_fire_points( ent ) )       // m_fireCount / m_bFireIsBurning / m_fire*Delta
				dist = std::min( dist, ( me - fire ).length( ) );
		}
		else
			dist = ( me - e.end ).length( );
		if ( dist > 400.f )
			continue;

		const vec2_t c = warning_position( e.end, W, H );
		float cx = c.x, cy = c.y;
		const float radius = roundf( 50.f - ( std::clamp( dist, 36.f, 200.f ) - 36.f ) * 20.f / 164.f );   // 0x4341AD12

		// 1. background
		r->FilledCircle( cx, cy, radius, Color( 0, 0, 0, 210 ) );    // +0x2C, 0xD2000000

		// 2. danger disc: radial fade, full alpha at the center, 0 at the rim
		const int health = local->m_iHealth( );
		if ( e.danger > 0.f && health > 0 ) {
			const float t = std::clamp( e.danger / std::min( 50.f, float( health ) ), 0.f, 1.f );
			const Color col = color_lerp_hsv( Color( 50, 50, 50, 190 ), Color( 255, 0, 0, 190 ), std::sqrt( t ) ); // 0xBE323232 -> 0xBE0000FF
			Color rim = col; rim.a = 0;

			Vertex v[ 128 ];
			int n = 0;
			const float step = 0.1013417f;                            // 2 pi / 62
			for ( int i = 0; i <= 62; ++i ) {
				v[ n++ ] = { cx, cy, col };
				v[ n++ ] = { cx + std::cos( i * step ) * ( radius - 4.f ), cy + std::sin( i * step ) * ( radius - 4.f ), rim };
			}
			r->Vertices( v, n, 3 /* strip */ );                          // +0x98, 128 vertices
		}

		// 3. fuse ring: shrinks as the fuse burns
		const float span = e.end_time - e.start;
		if ( span > 0.f && span < 8.f ) {
			const float left = 1.f - std::clamp( ( now - e.start ) / span, 0.f, 1.f );
			r->CircleOutline( cx, cy, radius - 1.f, Color( 255, 255, 255, 200 ), 2.f, 0.f, left );   // +0x30, 0xC8FFFFFF
		}

		// 4. icon
		const int tex = e.weapon_id == 0x2C ? g_tex_hegrenade : g_tex_inferno;
		if ( tex != -1 ) {
			int tw, th;
			r->GetTextureSize( tex, tw, th );                           // +0xA0
			r->Texture( tex, cx - tw / 2.f, cy - th / 2.f - 10.f, tw, th, Color( 255, 255, 255, 200 ) );   // +0x5C
			cy += th / 2.f;
		}
		else {
			r->Text( cx, cy - 10.f, Color( 255, 255, 40, 200 ), 0x12, "!" );   // 0xC828FFFF, font slot 2, centered
			cy += 10.f;
		}

		// 5. number: HE damage (truncated) or feet (rounded)
		const int number = e.kind == KIND_HE ? int( e.danger ) : int( std::round( dist / 12.f ) );
		r->Text( cx, cy, Color( 255, 255, 255, 200 ), 0x11, "%d", number );    // font slot 1, centered
	}
}
