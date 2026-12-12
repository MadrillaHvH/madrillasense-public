// primordial's local tickbase / shifted-curtime handling around double tap and hide shots,
// reconstructed as C++ from primordial.bin.i64 (flat x86, base 0x40000000).
// Source of truth: primordial_tickbase_fix.md. Names are ours (also renamed in the IDB); addresses are primordial's.
// SDK types are generic Source SDK shapes. Lines marked "uncertain:" were not fully recovered statically.

#include <algorithm>
#include <cmath>
#include <cstring>

// ---------------------------------------------------------------------------------------------
// Minimal stubs
// ---------------------------------------------------------------------------------------------
struct ConVar        { float GetFloat( ); int GetInt( ); };               // vfunc 12 / 13
struct INetChannel   { float GetLatency( int flow ); void SetChoked( ); }; // vfunc 9 / 45 (0xB4)
struct CClientState                                                         // dword_40984890
{
	INetChannel* net_channel;     // +0x9C
	int          server_tick;     // +0x16C (m_ClockDriftMgr.m_nServerTick)
	int          last_outgoing;   // +0x4D2C
	int          choked_commands; // +0x4D30
};
struct CGlobalVars  { float curtime; int tickcount; float interval_per_tick; }; // +0x10 / +0x1C / +0x20
struct CUserCmd     { int command_number; int tick_count; int buttons; };     // +0x04 / +0x08 / +0x30
struct Player       { int tickbase; };                                       // m_nTickBase via nv_m_nTickBase (dword_40CCA134, +0x3440)
struct CHLClient    { void CreateMove( int sequence, float frametime, bool active ); }; // vfunc 22 (0x58)

extern CClientState* cs;
extern CGlobalVars*  globals;
extern Player*       local;
extern CUserCmd*     g_cmd;               // 0x4079E... current cmd
extern CHLClient*    client;              // dword_4097CCF8
extern bool          g_send_packet;       // byte_4079E4EC
extern ConVar*       sv_maxusrcmdprocessticks;  // hash 0x2437FE
extern ConVar*       sv_clockcorrection_msecs;  // hash 0x31CB527
bool dt_bind_active( );                   // dword_407A5F40->vfunc[9]
bool hs_bind_active( );                   // dword_407A4F90->vfunc[9]
bool is_valve_ds( );                      // gamerules +0x7C
bool engine_paused( );                    // engine vfunc 90 (0x168)

static int time_to_ticks( float t ) { return int( t / globals->interval_per_tick + 0.5f ); }

// ---------------------------------------------------------------------------------------------
// State (0x40CA0780..0x40CA0920)
// ---------------------------------------------------------------------------------------------
int  g_dt_target_shift;          // 0x40CA0780  max_shift - 2 while DT/HS on, else 0
int  g_dt_charged_ticks;         // 0x40CA0788  +1 per CL_Move, -1 per CreateMove, clamped to max_shift
int  g_dt_shift_now;             // 0x40CA0794  ticks to shift in this CL_Move (0 = none)
int  g_dt_shift_tick;            // 0x40CA0798  globals->tickcount of the last shift
bool g_dt_no_tickbase_sub;       // 0x40CA0790  set by the 0x401EC040 variant
int  g_dt_last_shift = -1;       // 0x40CA08BC
int  g_dt_shift_history[ 64 ];   // 0x40CA07B8  ring of shift amounts, -1 = empty
int  g_dt_history_index;         // 0x40CA08B8
int  g_pending_tickbase_add;     // 0x40CA08D4
int  g_server_tick_estimate;     // 0x4079E508
int  g_cs_server_tick;           // 0x4079E50C  cs->server_tick captured in a packet detour (0x40221222)

struct CmdTickbase { char pad[ 0xC ]; int tickbase; bool valid; char pad2[ 0x1F ]; }; // 0x30 bytes
CmdTickbase g_cmd_tickbase[ 150 ];                                                // 0x40CE90D8

// 0x4048A280
CmdTickbase& cmd_tickbase_slot( int command_number ) { return g_cmd_tickbase[ command_number % 150 ]; }

// 0x401A8AD0
float local_curtime( ) { return local->tickbase * globals->interval_per_tick; }

// 0x401D2A40  (the "unresolved MEMORY[0x34]" is just vfunc 13 = GetInt, no -2)
int max_shift_ticks( )
{
	if ( is_valve_ds( ) )
		return 8;
	if ( sv_maxusrcmdprocessticks->GetInt( ) > 0 )
		return sv_maxusrcmdprocessticks->GetInt( );
	return 16;
}

// 0x401EA080: rounded average of the non-empty history entries, -1 if none
int shift_history_avg( )
{
	int count = 0, sum = 0;
	for ( int v : g_dt_shift_history )
		if ( v != -1 ) { ++count; sum += v; }
	if ( !count )
		return -1;
	return int( std::roundf( float( sum ) / float( count ) ) ); // 0x4052FF43 = roundf (IAT)
}

// 0x401EA140 (verified from disasm; cmov chain)
float local_shifted_curtime( int shift_req )
{
	const bool dt = dt_bind_active( ), hs = hs_bind_active( );
	if ( !dt && !hs )
		return local_curtime( );
	if ( hs && g_dt_last_shift != -1 )               // HS only shifts curtime before its first shift record
		return local_curtime( );

	const int max   = max_shift_ticks( );
	int       shift = ( shift_req != -1 ) ? shift_req : g_dt_target_shift;
	shift = std::min( shift, g_dt_charged_ticks );
	shift = std::max( shift, 0 );
	shift = std::min( shift, max );
	if ( !shift )
		return local_curtime( );
	return ( local->tickbase - shift ) * globals->interval_per_tick;
}

// clock correction as in CBasePlayer::AdjustPlayerTimeBase
static int clock_correction_ticks( )
{
	const float sec = std::clamp( sv_clockcorrection_msecs->GetFloat( ) / 1000.f, 0.f, 1.f );
	return time_to_ticks( sec );
}

// ---------------------------------------------------------------------------------------------
// 0x401EB590  createmove_main start
// ---------------------------------------------------------------------------------------------
void exploit_cmd_begin( )
{
	g_dt_charged_ticks = std::max( g_dt_charged_ticks - 1, 0 );

	if ( g_pending_tickbase_add )
	{
		local->tickbase += g_pending_tickbase_add;
		cmd_tickbase_slot( g_cmd->command_number ) = { {}, local->tickbase, true };
		globals->curtime = local->tickbase * globals->interval_per_tick;
		g_pending_tickbase_add = 0;
	}
	// plus: while a "teleport" shift is pending, strip IN_ATTACK | IN_ATTACK2 (0x1 | 0x800)
}

// ---------------------------------------------------------------------------------------------
// 0x401EBE30  DT shot: arm the shift and move the shot cmd back by it
// ---------------------------------------------------------------------------------------------
void dt_arm_shift_on_shot( int command_number, int shift_req, bool no_tickbase_sub )
{
	const int max = max_shift_ticks( );
	int want      = ( shift_req != -1 ) ? shift_req : g_dt_target_shift;
	int avail     = ( g_dt_last_shift == -1 ) ? g_dt_charged_ticks : std::min( g_dt_last_shift, shift_history_avg( ) );
	int shift     = std::clamp( std::min( want, avail ), 0, max );

	g_dt_shift_now = shift;
	if ( !shift )
		return;

	g_dt_shift_tick      = globals->tickcount;
	g_dt_no_tickbase_sub = no_tickbase_sub;
	if ( !no_tickbase_sub )
	{
		local->tickbase -= shift;                                  // shot runs `shift` ticks early on the server
		globals->curtime = local->tickbase * globals->interval_per_tick;
	}
	cmd_tickbase_slot( command_number ) = { {}, local->tickbase, true };
}

// ---------------------------------------------------------------------------------------------
// 0x401EC040  variant (called when a shift is already pending and charge > 0)
// ---------------------------------------------------------------------------------------------
void dt_arm_shift_server_tickbase( int command_number )
{
	// shift = same clamp as above, also bounded by g_dt_target_shift
	// 0x401EC05E..0x401EC0CE: avail = last_shift == -1 ? charged : min(last_shift, history_avg);
	// shift = clamp(min(target_shift, min(avail, charged)), 0, max_shift)
	const int shift = g_dt_shift_now;
	// slot written: the current cmd (arg = g_cmd->command_number). Not a shot cmd (only reached when not attacking).
	// uncertain: the -1 vs server rule. This packet is padded to max_shift+1 new cmds by 0x401EB7D0
	// (filler cmds the server only ++tickbase for), so the server's simulation_ticks differs from choked+1+shift.
	if ( shift && g_dt_last_shift == -1 )
	{
		const int sim = std::min( max_shift_ticks( ), cs->choked_commands + 1 );
		local->tickbase  = g_server_tick_estimate + clock_correction_ticks( );
		local->tickbase -= shift + sim;
		local->tickbase += std::max( sim - 1, 0 );                 // = ideal - shift - 1
		globals->curtime = local->tickbase * globals->interval_per_tick;
	}
	cmd_tickbase_slot( command_number ) = { {}, local->tickbase, true };
	g_dt_charged_ticks = 0;
}

// ---------------------------------------------------------------------------------------------
// 0x401EA800  "[1]/[2] correct tickbase" (hide shots, WriteUsercmdDeltaToBuffer path)
// ---------------------------------------------------------------------------------------------
void hs_correct_tickbase( bool hs_was_shifting /* 0x40CA07B5 */, bool hs_shifting_now )
{
	const int sim   = std::min( max_shift_ticks( ), cs->choked_commands + 1 );
	const int ideal = g_server_tick_estimate + clock_correction_ticks( );

	if ( hs_was_shifting && !hs_shifting_now )
	{
		// "[1] correct tickbase from %i to %i | charge %i sim %i server tick %i %i"
		local->tickbase = ideal + 1 - sim + std::max( sim - 1, 0 ); // = ideal
	}
	else if ( !hs_was_shifting && hs_shifting_now )
	{
		const int shift = g_dt_last_shift > 0 ? g_dt_last_shift : g_dt_target_shift; // 0x40CA08C4
		// "[2] correct tickbase from %i to %i | sim %i server tick %i %i"
		local->tickbase = ideal - ( shift + sim ) + 1 + std::max( sim - 1, 0 ); // = ideal - shift
	}
	else
		return;

	cmd_tickbase_slot( g_cmd->command_number ) = { {}, local->tickbase, true };
	globals->curtime = local->tickbase * globals->interval_per_tick;
	for ( int i = 1; i < sim; ++i )                                // back-fill the choked cmds
		cmd_tickbase_slot( g_cmd->command_number - i ) = { {}, local->tickbase - i, true };
}

// ---------------------------------------------------------------------------------------------
// 0x401EA350  shift execution inside the CL_Move body (0x4048A2B0), after the real CreateMove
// ---------------------------------------------------------------------------------------------
void exploit_run_shift_createmoves( float extra_samples )
{
	if ( g_dt_shift_now <= 0 )
		return;

	cs->net_channel->SetChoked( );
	++cs->choked_commands;
	for ( int i = 0; i < g_dt_shift_now; ++i )
	{
		g_send_packet = ( i == g_dt_shift_now - 1 );
		client->CreateMove( cs->last_outgoing + cs->choked_commands + 1,
		                    globals->interval_per_tick - extra_samples, !engine_paused( ) );
		if ( i < g_dt_shift_now - 1 )
		{
			cs->net_channel->SetChoked( );
			++cs->choked_commands;
		}
	}
	g_send_packet = true;
	// if (teleport || no_tickbase_sub): consume charge, clear history, last_shift = -1
	g_dt_shift_now = 0;
	g_dt_charged_ticks = std::min( g_dt_charged_ticks, max_shift_ticks( ) );
}

// ---------------------------------------------------------------------------------------------
// 0x402175E0  RunCommand detour  /  0x401A8FC5 inside engine_prediction_run
// ---------------------------------------------------------------------------------------------
bool hk_run_command_pre( Player* player, CUserCmd* cmd )
{
	CmdTickbase& slot = cmd_tickbase_slot( cmd->command_number );
	if ( cmd->tick_count >= 0x7FFFFFFF )                            // hide-shots filler cmd
	{
		if ( !slot.valid )
			++player->tickbase;
		return false;                                              // do not run it
	}
	if ( slot.valid )
		player->tickbase = slot.tickbase;                           // uncertain: no command_number check, stale slots stay valid
	return true;
}

// ---------------------------------------------------------------------------------------------
// 0x4048A69D  server tick estimate (CL_Move body)
// ---------------------------------------------------------------------------------------------
// CRT thunks resolved through the dump's IAT (0x4057A58C, api-ms-win-crt-math):
//   0x4052FF25 -> floor, 0x4052FEF5 -> ceil, 0x4052FF43 -> roundf.
// Convar hashes are FNV-1a 32 of the name: 0x4C1E593D host_timescale, 0x31CB527 sv_clockcorrection_msecs,
// 0x2437FE sv_maxusrcmdprocessticks.
extern ConVar* host_timescale;
bool fake_ping_bind_active( );            // dword_407A0528
void update_server_tick_estimate( )
{
	double ticks;
	if ( fake_ping_bind_active( ) )                                 // incoming flow is inflated by fake ping
		ticks = cs->net_channel->GetLatency( 0 ) / host_timescale->GetFloat( ) / globals->interval_per_tick;
	else
		ticks = ( cs->net_channel->GetLatency( 0 ) + cs->net_channel->GetLatency( 1 ) ) / host_timescale->GetFloat( ) / globals->interval_per_tick;

	if ( ticks - std::floor( ticks ) <= 0.3 )                       // bias: frac in (0.3,1) rounds up, else down
		ticks -= 1.0;
	g_server_tick_estimate = int( std::ceil( ticks ) ) + g_cs_server_tick;

	if ( cs->net_channel->GetLatency( 0 ) <= 1e-5f )                // dword_40646CD8 = 1e-5 (loopback)
		g_server_tick_estimate = g_cs_server_tick;
}

// ---------------------------------------------------------------------------------------------
// Call sites in createmove_main (0x4048F90C..0x4048FA6B), after ragebot
// ---------------------------------------------------------------------------------------------
bool dt_ready( );                 // 0x401EA2B0: (!HS || (tickcount - shift_tick >= 16 && last_shift != -1)) && send_packet && target > 0 && charged >= target && sub_401EA250() && !teleport
bool hs_extra_bind( );            // dword_407A53E8
bool teleport_pending( );         // 0x401EBF90 (byte_40CA07B2)
void fakelag_request( int, int, int );
void createmove_exploit_dispatch( bool attacking )
{
	if ( attacking && dt_ready( ) )
	{
		if ( hs_bind_active( ) )
		{
			if ( hs_extra_bind( ) )
				return;
			dt_arm_shift_on_shot( g_cmd->command_number, -1, true ); // HS: shift, no tickbase change, choke
			g_send_packet = false;
			fakelag_request( 1, 14, 0 );
		}
		else if ( dt_bind_active( ) )
		{
			dt_arm_shift_on_shot( g_cmd->command_number, 6, false ); // DT shot: shift 6, tickbase -= 6
			g_send_packet = true;                                    // 0x401EA350 chokes it again before the shift loop
			fakelag_request( 0, 14, 0 );
		}
	}
	else if ( dt_ready( ) && teleport_pending( ) )
	{
		dt_arm_shift_on_shot( g_cmd->command_number, -1, true );
		g_send_packet = false;
		fakelag_request( 1, 14, 0 );
	}
	else if ( g_dt_shift_now <= 0 && teleport_pending( ) && g_dt_charged_ticks > 0 )
	{
		dt_arm_shift_server_tickbase( g_cmd->command_number );       // discharge / teleport; packet padded by 0x401EB7D0
		g_send_packet = false;
		fakelag_request( 1, 14, 0 );
	}
}

// 0x401C6C50 ("recharge allowed"); its arg is ignored.
extern float g_rage_last_target_time;   // 0x4079E5E4
extern float g_rage_last_scan_time;     // 0x4079E5E0
extern bool  g_can_fire;                // 0x4079E4D4
extern float realtime;                  // globals+0
bool force_recharge_bind( );            // dword_407A64F0
bool ragebot_idle_for_recharge( )
{
	return force_recharge_bind( )
		|| realtime - g_rage_last_target_time > 0.35f
		|| ( g_can_fire && realtime - g_rage_last_scan_time > 0.5f );
}

// ---------------------------------------------------------------------------------------------
// DT charge / target / discharge state, 0x401EAF00 (per CL_Move). HS-only branches omitted.
// ---------------------------------------------------------------------------------------------
int  g_dt_recharge_limit;        // 0x40CA07A8
bool g_dt_discharge_pending;     // 0x40CA07B2
bool g_dt_charge_flag;           // 0x40CA07B0
bool fakeduck_active( );         // 0x401D1FB0: key && movetype == WALK && !prepred IN_DUCK? && on ground
bool weapon_can_shift( );        // 0x401EA250: local && 0x4047F4B0(local, allow_knife) && active weapon

void exploit_cl_move_tick_dt( )
{
	const bool exploit_off = !dt_bind_active( ) && !hs_bind_active( );
	if ( !weapon_can_shift( ) || fakeduck_active( ) || exploit_off )
	{
		if ( g_dt_charged_ticks == 0 )
		{
			g_dt_target_shift   = 0;
			g_dt_recharge_limit = max_shift_ticks( ) - 1;
			g_dt_discharge_pending = false;
		}
		else
			g_dt_discharge_pending = true;      // consumed by dt_arm_shift_server_tickbase
		g_dt_charge_flag = true;
	}
	else
	{
		g_dt_discharge_pending = false;
		if ( g_dt_charged_ticks < g_dt_target_shift && !g_dt_charge_flag && !ragebot_idle_for_recharge( ) )
			g_dt_target_shift = 0;               // ragebot busy: stop charging
		else if ( g_dt_charge_flag || ragebot_idle_for_recharge( ) )
		{
			g_dt_recharge_limit = 1;
			if ( cs->choked_commands <= 1 )
				g_dt_target_shift = max_shift_ticks( ) - 2;
		}
	}
	++g_dt_charged_ticks;                        // 0x401EB234; exploit_cmd_begin decrements per CreateMove
}

// update_can_fire tail, 0x401A89EF
int g_dt_fire_latch;                             // 0x4079E4D8, set to 1 by dt_arm_shift_on_shot (DT) and for cycletime < 0.25
bool dt_blocks_fire( )
{
	if ( g_dt_shift_now > 0 )
		return true;
	if ( g_dt_fire_latch > 0 )
	{
		--g_dt_fire_latch;
		return true;
	}
	return false;
}

// ---------------------------------------------------------------------------------------------
// Ragebot timestamps feeding ragebot_idle_for_recharge (ragebot_createmove 0x401C3DC0)
// ---------------------------------------------------------------------------------------------
bool quick_best_candidate_hittable( );   // 0x401E7690
bool full_scan_found_target( );          // 0x401E7980 -> result.found ([ebp-84h])
void ragebot_timestamps( )
{
	if ( !g_can_fire )
	{
		if ( quick_best_candidate_hittable( ) )
			g_rage_last_target_time = realtime;   // 0x401C40FF
		g_rage_last_scan_time = realtime;         // 0x401C410B
		return;
	}
	if ( full_scan_found_target( ) )
	{
		g_rage_last_target_time = realtime;       // 0x401C4234
		g_rage_last_scan_time = realtime;         // 0x401C4319, once the aim point is valid
	}
	// else: secondary scan 0x401C2110 (bind dword_407A2568) may also stamp the target time (0x401C2545)
}
