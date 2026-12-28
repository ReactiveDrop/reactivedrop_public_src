#include "cbase.h"
#include "asw_util_shared.h"
#include "c_asw_camera_volume.h"
#include "c_asw_marine.h"
#include "c_asw_player.h"
#include "asw_gamerules.h"
#include "asw_input.h"
#include "missionchooser/iasw_random_missions.h"
#include "holdout_resupply_frame.h"
#include "igameevents.h"
#include "iasw_client_vehicle.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

bool g_bSendDesiredYaw = true;
static void SetDesiredCameraYaw( IConVar *pVar, const char *szOldValue, float flOldValue )
{
	if ( g_bSendDesiredYaw && engine && engine->IsInGame() )
	{
		engine->ServerCmd( VarArgs( "rotatecameraexact %f\n", ConVarRef( pVar ).GetFloat() ) );
	}
}
ConVar asw_cam_marine_yaw( "asw_cam_marine_yaw", "90", FCVAR_CHEAT, "Marine Camera: yaw." );
ConVar rd_cam_marine_yaw_desired( "rd_cam_marine_yaw_desired", "90", FCVAR_CHEAT, "The desired value of yaw. Camera yaw will linearly blend to the desired value", SetDesiredCameraYaw );

// Marine Camera ConVars.
extern ConVar asw_cam_marine_pitch;
extern ConVar asw_cam_marine_dist;
extern ConVar asw_cam_marine_pitch_rate;
extern ConVar rd_cam_marine_yaw_rate;
extern ConVar asw_cam_marine_dist_rate;

extern ConVar asw_cam_marine_dist_death;
extern ConVar asw_cam_marine_pitch_death;
extern ConVar asw_cam_marine_yaw_death_rate;
extern ConVar asw_cam_marine_shift_z_death;

extern ConVar asw_cam_marine_shift_ratex;
extern ConVar asw_cam_marine_shift_ratey;
extern ConVar asw_cam_marine_shift_ratey_south;
extern ConVar asw_cam_marine_shift_maxx;
extern ConVar asw_cam_marine_shift_maxy;
extern ConVar asw_cam_marine_shift_maxy_south;
extern ConVar asw_cam_marine_shift_deadspace;
extern ConVar asw_cam_marine_blend;

extern ConVar asw_cam_marine_test;
extern ConVar asw_cam_marine_sphere_min;
extern ConVar asw_cam_marine_sphere_max;

extern ConVar asw_cam_marine_spring_vel_max;
extern ConVar asw_cam_marine_spring_const;
extern ConVar asw_cam_marine_spring_dampening;

extern ConVar asw_cam_marine_yshift_static;

ConVar asw_cam_marine_shift_enable( "asw_cam_marine_shift_enable", "1", FCVAR_ARCHIVE | FCVAR_USERINFO, "Camera shifting enable/disable." );

// Vehicle Camera ConVars.
extern ConVar asw_vehicle_cam_height;
extern ConVar asw_vehicle_cam_pitch;
extern ConVar asw_vehicle_cam_dist;
extern ConVar asw_vehicle_cam_speed;
extern ConVar asw_vehicle_cam_shift_enable;

extern ConVar asw_cam_marine_dist_2;
extern ConVar asw_cam_marine_pitch_2;
extern ConVar asw_cam_marine_yaw_2;
extern ConVar asw_cam_marine_speed_2;

extern kbutton_t in_zoom;
extern ConVar cam_command;
extern ConVar joy_pan_camera;

#define	DIST	 2

//-----------------------------------------------------------------------------
// Purpose: Alien Swarm camera pitch.
//-----------------------------------------------------------------------------
float CASWInput::ASW_GetCameraPitch( const float *pfDeathCamInterp /*= NULL*/ )
{
	// Get the given pitch.
	float flPitch = asw_cam_marine_pitch.GetFloat();

	float fDeathCamInterp;
	if ( pfDeathCamInterp )
	{
		fDeathCamInterp = *pfDeathCamInterp;
	}
	else
	{
		fDeathCamInterp = ( ASWGameRules() ? ASWGameRules()->GetMarineDeathCamInterp() : 0.0f );
	}

	if ( fDeathCamInterp > 0.0f )
	{
		flPitch = ( 1.0f - fDeathCamInterp ) * flPitch + fDeathCamInterp * asw_cam_marine_pitch_death.GetFloat();
	}

	C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer();
	C_ASW_Inhabitable_NPC *pNPC = pPlayer ? pPlayer->GetViewNPC() : NULL;
	if ( pNPC )
	{
		C_ASW_Marine *pMarine = C_ASW_Marine::AsMarine( pNPC );
		if ( pMarine && pMarine->IsInVehicle() )
		{
			flPitch = asw_vehicle_cam_pitch.GetFloat();

			if ( IASW_Client_Vehicle *pVehicle = pMarine->GetASWVehicle() )
			{
				pVehicle->ASWGetCameraOverrides( NULL, &flPitch, NULL, NULL );
			}
		}

		float fCameraVolumePitch = C_ASW_Camera_Volume::IsPointInCameraVolume( pNPC->GetAbsOrigin() );
		if ( fCameraVolumePitch != -1 )
		{
			flPitch = fCameraVolumePitch;
		}
	}

	if ( m_fCurrentCameraPitch != flPitch )
	{
		float flDelta = MIN( 0.2f, gpGlobals->frametime );
		m_fCurrentCameraPitch = ASW_ClampYaw( asw_cam_marine_pitch_rate.GetFloat(), m_fCurrentCameraPitch, flPitch, flDelta );
	}

	return m_fCurrentCameraPitch;
}

//-----------------------------------------------------------------------------
// Purpose: Alien Swarm camera yaw.
//-----------------------------------------------------------------------------
float CASWInput::ASW_GetCameraYaw( const float *pfDeathCamInterp /*= NULL*/ )
{
	float fDeathCamInterp;
	if ( pfDeathCamInterp )
	{
		fDeathCamInterp = *pfDeathCamInterp;
	}
	else
	{
		fDeathCamInterp = ( ASWGameRules() ? ASWGameRules()->GetMarineDeathCamInterp() : 0.0f );
	}

	if ( fDeathCamInterp > 0.0f )
	{
		float fRotate = gpGlobals->curtime * asw_cam_marine_yaw_death_rate.GetFloat() + ASWGameRules()->m_fDeathCamYawAngleOffset;
		float fFullRotations = static_cast< int >( fRotate / 360.0f );
		fRotate -= fFullRotations * 360.0f;

		fRotate = AngleNormalize( fRotate );

		return ( 1.0f - fDeathCamInterp ) * asw_cam_marine_yaw.GetFloat() + fDeathCamInterp * ( asw_cam_marine_yaw.GetFloat() + fRotate );
	}

	C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer();
	// BenLubar: When spectating a player, use their camera yaw.
	C_ASW_Inhabitable_NPC *pSpectatingNPC = pPlayer ? pPlayer->GetSpectatingNPC() : NULL;
	if ( pSpectatingNPC && pSpectatingNPC->IsInhabited() )
	{
		pPlayer = pSpectatingNPC->GetCommander();
	}

	if ( pPlayer && pPlayer->GetASWControls() != ASWC_TOPDOWN )
	{
		if ( pSpectatingNPC && !pSpectatingNPC->IsInhabited() )
		{
			return pSpectatingNPC->EyeAngles().y;
		}

		return pPlayer->EyeAngles().y;
	}

	if ( pPlayer )
	{
		float flDesiredYaw = pPlayer->m_flMovementAxisYaw;
		float flCurrentYaw = asw_cam_marine_yaw.GetFloat();

		if ( m_fCamYawRotStartTime != 0.0f || flCurrentYaw != flDesiredYaw )
		{
			if ( rd_cam_marine_yaw_desired.GetFloat() != flDesiredYaw )
			{
				g_bSendDesiredYaw = false;
				rd_cam_marine_yaw_desired.SetValue( flDesiredYaw );
				g_bSendDesiredYaw = true;
			}

			float flRate = rd_cam_marine_yaw_rate.GetFloat();

			if ( m_fCamYawRotStartTime == 0.0f )
			{
				m_flCamYawRotStartYaw = flCurrentYaw;
				m_flCamYawRotTargetYaw = flDesiredYaw;
				m_fCamYawRotStartTime = gpGlobals->realtime;
			}
			else if ( m_flCamYawRotTargetYaw != flDesiredYaw )
			{
				// Rebase smoothly from the current interpolated visual yaw when target changes mid-rotation.
				float flVisualYaw = flCurrentYaw;
				if ( flRate > 0.0f )
				{
					float flProgress = clamp( ( gpGlobals->realtime - m_fCamYawRotStartTime ) / flRate, 0.0f, 1.0f );
					flVisualYaw = AngleNormalizePositive( m_flCamYawRotStartYaw + AngleDiff( m_flCamYawRotTargetYaw, m_flCamYawRotStartYaw ) * flProgress );
				}
				m_flCamYawRotStartYaw = flVisualYaw;
				m_flCamYawRotTargetYaw = flDesiredYaw;
				m_fCamYawRotStartTime = gpGlobals->realtime;
			}

			float fCamYawRotEndTime = m_fCamYawRotStartTime + flRate;

			if ( flRate <= 0.0f || gpGlobals->realtime >= fCamYawRotEndTime )
			{
				// finish rotation
				asw_cam_marine_yaw.SetValue( flDesiredYaw );
				m_fCamYawRotStartTime = 0.0f;
				m_flCamYawRotStartYaw = flDesiredYaw;
				m_flCamYawRotTargetYaw = flDesiredYaw;
			}
			else
			{
				// a value from 0 to 1
				float fRotProgress = clamp( ( gpGlobals->realtime - m_fCamYawRotStartTime ) / flRate, 0.0f, 1.0f );
				float fTotalDegreesToChange = AngleDiff( m_flCamYawRotTargetYaw, m_flCamYawRotStartYaw );
				float fNewYaw = AngleNormalizePositive( m_flCamYawRotStartYaw + fTotalDegreesToChange * fRotProgress );

				return fNewYaw;
			}
		}
	}

	return asw_cam_marine_yaw.GetFloat();
}

extern ConVar fov_desired;
//-----------------------------------------------------------------------------
// Purpose: Alien Swarm camera distance.
//-----------------------------------------------------------------------------
float CASWInput::ASW_GetCameraDist( const float *pfDeathCamInterp /*= NULL*/ )
{
#ifdef VARIABLE_CAMERA
	// Are we using a valid FOV, if not use the default distance.
	float flFOV = fov_desired.GetFloat();
	if ( !( flFOV == 75.0f || flFOV == 50.0f ) )
		return asw_cam_marine_dist.GetFloat();

	// Do we have a missionchooser, if not use the default distance.
	if ( !missionchooser || !missionchooser->RandomMissions() )
		return asw_cam_marine_dist.GetFloat();

	// Do we have a valid player and marine, if not use the default distance.
	C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer();
	if ( !pPlayer || !pPlayer->GetViewMarine() )
		return asw_cam_marine_dist.GetFloat();

	// Do we have a valid room, if not use the default distance.
	IASW_Room_Details *pRoom = missionchooser->RandomMissions()->GetRoomDetails( pPlayer->GetViewMarine()->GetAbsOrigin() );
	if ( !pRoom )
		return asw_cam_marine_dist.GetFloat();

	// Get the desired distance for the room.
	float flDesiredDist = s_flCameraHeights[pRoom->GetTileType()];
	if ( flFOV == 50 )
	{
		flDesiredDist = s_flCameraHeights55[pRoom->GetTileType()];
	}

	float flCameraDelta = fabs( m_flCurrentCameraDist - flDesiredDist );
	// Check against a tolerance so we don't oscillate forever.
	if ( flCameraDelta > 0.2f )
	{
		// Get frametime = delta time
		float flFrameTime = gpGlobals->frametime;

		float flAccel = fabs( flDesiredDist - m_flCurrentCameraDist ) * asw_cam_marine_spring_const.GetFloat();
		float flZDampening = asw_cam_marine_spring_dampening.GetFloat() * m_vecCameraVelocity.z;
		flAccel -= flZDampening;
		float flZVelocity = flAccel * flFrameTime;
		m_vecCameraVelocity.z += flZVelocity;
		m_vecCameraVelocity.z = clamp( m_vecCameraVelocity.z, 0.1f, asw_cam_marine_spring_vel_max.GetFloat() );
		if ( m_flCurrentCameraDist < flDesiredDist )
		{
			m_flCurrentCameraDist += m_vecCameraVelocity.z * flFrameTime;
		}
		else
		{
			m_flCurrentCameraDist -= m_vecCameraVelocity.z * flFrameTime;
		}
	}
	else
	{
		m_vecCameraVelocity.z = 0.0f;
		m_flCurrentCameraDist = flDesiredDist;
	}

	return m_flCurrentCameraDist;
#else
	float fDeathCamInterp;
	if ( pfDeathCamInterp )
	{
		fDeathCamInterp = *pfDeathCamInterp;
	}
	else
	{
		fDeathCamInterp = ( ASWGameRules() ? ASWGameRules()->GetMarineDeathCamInterp() : 0.0f );
	}

	if ( fDeathCamInterp > 0.0f )
	{
		return ( 1.0f - fDeathCamInterp ) * asw_cam_marine_dist.GetFloat() + fDeathCamInterp * asw_cam_marine_dist_death.GetFloat();
	}

	return asw_cam_marine_dist.GetFloat();
#endif
}

extern void UpdateOrderArrow();

void CASWInput::CAM_Think( void )
{
	Assert( engine->IsLocalPlayerResolvable() );

	UpdateOrderArrow();	// update the arrow direction if we're in the middle of ordering a marine (see in_main.cpp)

	switch ( GetPerUser().m_nCamCommand )
	{
	case CAM_COMMAND_TOTHIRDPERSON:
		CAM_ToThirdPerson();
		break;

	case CAM_COMMAND_TOFIRSTPERSON:
		CAM_ToFirstPerson();
		break;

	case CAM_COMMAND_NONE:
	default:
		break;
	}

	C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer();
	if ( !pPlayer )
		return;

	switch ( pPlayer->GetASWControls() )
	{
	case ASWC_FIRSTPERSON:
	{
		break;
	}
	case ASWC_TOPDOWN:
	{
		GetPerUser().m_vecCameraOffset[PITCH] = ASW_GetCameraPitch();
		GetPerUser().m_vecCameraOffset[YAW] = ASW_GetCameraYaw();
		GetPerUser().m_vecCameraOffset[DIST] = ASW_GetCameraDist();
		break;
	}
	case ASWC_THIRDPERSONSHOULDER:
	{
		CASW_Inhabitable_NPC *pNPC = pPlayer->GetViewNPC();
		CBaseCombatCharacter *pCharacter = pNPC;
		if ( pNPC && pNPC->IsInhabited() )
			pCharacter = pNPC->GetCommander();
		if ( !pCharacter )
			pCharacter = pPlayer;


		float flPitch = asw_cam_marine_pitch_2.GetFloat();
		float flYaw = asw_cam_marine_yaw_2.GetFloat();
		float flDist = asw_cam_marine_dist_2.GetFloat();
		float flHeight = 0.0f;
		float flSpeed = asw_cam_marine_speed_2.GetFloat();

		CASW_Marine *pMarine = CASW_Marine::AsMarine( pNPC );
#ifdef GAME_DLL
		IASW_Vehicle *pVehicle = pMarine && pMarine->IsInVehicle() ? pMarine->GetASWVehicle() : NULL;
#else
		IASW_Client_Vehicle *pVehicle = pMarine && pMarine->IsInVehicle() ? pMarine->GetASWVehicle() : NULL;
#endif
		if ( pVehicle )
		{
			flPitch = asw_vehicle_cam_pitch.GetFloat();
			flYaw = 0.0f;
			flDist = asw_vehicle_cam_dist.GetFloat();
			flHeight = asw_vehicle_cam_height.GetFloat();
			flSpeed = asw_vehicle_cam_speed.GetFloat();
			pVehicle->ASWGetCameraOverrides( NULL, &flPitch, &flDist, &flHeight );
		}

		QAngle angles = pCharacter->EyeAngles();
		angles[PITCH] += flPitch;
		angles[YAW] += flYaw;
		GetPerUser().m_vecCameraOffset[PITCH] = angles[PITCH];
		GetPerUser().m_vecCameraOffset[YAW] = angles[YAW];

		Vector forward;
		AngleVectors( angles, &forward );

		Vector position = pNPC ? pNPC->EyePosition() : pCharacter->EyePosition();
		position.z += flHeight;
		trace_t tr;
		CTraceFilterSkipTwoEntities filter( pCharacter, pVehicle ? pVehicle->GetEntity() : NULL, ASW_COLLISION_GROUP_PASSABLE );
		UTIL_TraceHull( position, position - forward * flDist, Vector( -16, -16, -16 ), Vector( 16, 16, 16 ), MASK_VISIBLE, &filter, &tr );

		float flTraceDist = tr.fraction * flDist;
		if ( GetPerUser().m_vecCameraOffset[DIST] > flTraceDist )
		{
			GetPerUser().m_vecCameraOffset[DIST] = flTraceDist;
		}
		else
		{
			GetPerUser().m_vecCameraOffset[DIST] = MIN( GetPerUser().m_vecCameraOffset[DIST] + flSpeed * gpGlobals->frametime, flTraceDist );
		}
		break;
	}
	}
}

void CASWInput::CAM_ToThirdPerson( void )
{
	CInput::CAM_ToThirdPerson();
}

void CASWInput::CAM_ToFirstPerson( void )
{
	CInput::CAM_ToFirstPerson();
}

extern int g_asw_iPlayerListOpen;
extern int g_asw_iTabbedGridDetailsOpen;

//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
void CASWInput::CalculateCameraShift( C_ASW_Player *pPlayer, float flDeltaX, float flDeltaY, float &flShiftX, float &flShiftY )
{
	// Init.
	flShiftX = 0.0f;
	flShiftY = 0.0f;

	if ( !asw_cam_marine_shift_enable.GetBool() )
		return;

	C_ASW_Marine *pMarine = C_ASW_Marine::AsMarine( pPlayer ? pPlayer->GetViewNPC() : NULL );
	if ( pMarine && pMarine->IsInVehicle() && !asw_vehicle_cam_shift_enable.GetBool() )
		return;

	if ( m_bCameraFixed || Holdout_Resupply_Frame::HasResupplyFrameOpen() || g_asw_iPlayerListOpen > 0 || g_asw_iTabbedGridDetailsOpen > 0 || ( pPlayer && pPlayer->GetSpectatingNPC() && !pPlayer->GetSpectatingNPC()->IsInhabited() ) )
	{
		m_fShiftFraction = Approach( 0.0f, m_fShiftFraction, gpGlobals->frametime );
	}
	else
	{
		m_fShiftFraction = Approach( 1.0f, m_fShiftFraction, gpGlobals->frametime );
	}

	if ( ASWGameRules() )
	{
		m_fShiftFraction = m_fShiftFraction * ( 1.0f - ASWGameRules()->GetMarineDeathCamInterp() );
	}

	flShiftX = flDeltaX * asw_cam_marine_shift_maxx.GetFloat() * m_fShiftFraction;
	float camshifty = ( flDeltaY < 0 ) ? asw_cam_marine_shift_maxy.GetFloat() : asw_cam_marine_shift_maxy_south.GetFloat();
	flShiftY = flDeltaY * camshifty * m_fShiftFraction;
}

//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
void CASWInput::SmoothCamera( C_ASW_Player *pPlayer, Vector &vecCameraLocation )
{
	// Override smoothing enabled.
	if ( !asw_cam_marine_blend.GetBool() )
		return;

	// Apply smoothing from the previous position if we did change marine
	if ( !pPlayer->SmoothMarineChangeCamera( vecCameraLocation ) )
	{
		// Apply Z smoothing to the camera if we didn't change marine.
		pPlayer->SmoothCameraZ( vecCameraLocation );
	}
}

//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
void CASWInput::ASW_GetCameraLocation( C_ASW_Player *pPlayer, Vector &vecCameraLocation, QAngle &angCamera, int &nMouseX, int &nMouseY, bool bApplySmoothing )
{
	// Verify data.
	Assert( pPlayer != NULL );
	if ( !pPlayer )
		return;

	Assert( ASWInput() != NULL );
	if ( !ASWInput() )
		return;

	// Get the current camera position.
	vecCameraLocation = pPlayer->EyePosition();

	// Get the camera angles and calculate the camera view directions.
	if ( pPlayer->GetASWControls() == ASWC_TOPDOWN )
	{
		Vector vecCameraDirection;
		::input->CAM_GetCameraOffset( vecCameraDirection );

		angCamera[PITCH] = vecCameraDirection[PITCH];
		angCamera[YAW] = vecCameraDirection[YAW];
		angCamera[ROLL] = 0;
	}
	else
	{
		angCamera = pPlayer->EyeAngles();
	}

	Vector vecCamForward, vecCamRight, vecCamUp;
	AngleVectors( angCamera, &vecCamForward, &vecCamRight, &vecCamUp );

	// Get the window center.
	int nCenterX, nCenterY;
	ASWInput()->ASW_GetWindowCenter( nCenterX, nCenterY );

	// Get the position change.
	ASWInput()->GetSimulatedFullscreenMousePos( &nMouseX, &nMouseY );

	// Calculate the movement delta - only needed for mouse control or controller with pan enabled.
	int nDeltaX = 0;
	int nDeltaY = 0;
	if ( !ASWInput()->ControllerModeActiveMouse() || joy_pan_camera.GetBool() )
	{
		nDeltaX = nMouseX - nCenterX;
		nDeltaY = nMouseY - nCenterY;

		// Calculate the camera shift and move the camera.
		float flShiftX, flShiftY;
		CalculateCameraShift( pPlayer, ( float )nDeltaX / ( nCenterX * 2.0f ), ( float )nDeltaY / ( nCenterY * 2.0f ), flShiftX, flShiftY );

		VectorMA( vecCameraLocation, flShiftX, vecCamRight, vecCameraLocation );
		vecCamUp.z = 0;	// don't want the camera changing z
		vecCamUp.NormalizeInPlace();
		VectorMA( vecCameraLocation, -flShiftY, vecCamUp, vecCameraLocation );
	}

	bool bDeathcam = ASWGameRules() && ( ASWGameRules()->GetMarineDeathCamInterp() > 0.0f );

	// Smooth the camera movement.
	if ( bApplySmoothing && !bDeathcam )
	{
		SmoothCamera( pPlayer, vecCameraLocation );
		pPlayer->m_vecLastCameraPosition = vecCameraLocation;
	}

	// Update the player camera data.
	pPlayer->m_nLastCameraFrame = gpGlobals->framecount;
	pPlayer->m_angLastCamera = angCamera;

	if ( ASWDeathmatchMode() && pPlayer->m_hLastNPC == NULL && !pPlayer->GetSpectatingNPC() && pPlayer->GetNPC() )
	{
		IGameEvent *event = gameeventmanager->CreateEvent( "general_hint" );
		if ( event )
		{
			gameeventmanager->FireEventClientSide( event );
		}
	}
	pPlayer->m_hLastNPC = pPlayer->GetViewNPC();
}

/*
==============================
CAM_StartMouseMove

==============================
*/
void CASWInput::CAM_StartMouseMove( void )
{
	GetPerUser().m_fCameraMovingWithMouse = false;
	GetPerUser().m_fCameraInterceptingMouse = false;
}

/*
==============================
CAM_StartDistance

routines to start the process of moving the cam in or out 
using the mouse
==============================
*/
void CASWInput::CAM_StartDistance( void )
{
	// asw
	GetPerUser().m_fCameraDistanceMove = false;
	GetPerUser().m_fCameraMovingWithMouse = false;
	GetPerUser().m_fCameraInterceptingMouse = false;
}


/*
==============================
Init_Camera

==============================
*/
void CASWInput::Init_Camera( void )
{
	for ( int i = 0; i < MAX_SPLITSCREEN_PLAYERS; ++i )
	{
		m_PerUser[i].m_fCameraInThirdPerson = true;
		m_PerUser[i].m_CameraIsOrthographic = false;
		// TODO: make this part of the per user data
		m_fCurrentCameraPitch = 0.0f;
		m_flCurrentCameraDist = asw_cam_marine_dist.GetFloat();
		m_vecCameraVelocity.Init();

		m_fShiftFraction = 1.0f;
		m_bCameraFixed = false;
		m_fCamYawRotStartTime = 0.0f;
		m_flCamYawRotStartYaw = asw_cam_marine_yaw.GetFloat();
		m_flCamYawRotTargetYaw = asw_cam_marine_yaw.GetFloat();
		m_nPendingCameraRotateSteps[i] = 0;
	}
}

void CASWInput::UpdateASWControls()
{
	ASSERT_LOCAL_PLAYER_RESOLVABLE();

	C_ASW_Player *pPlayer = C_ASW_Player::GetLocalASWPlayer();
	if ( !pPlayer || pPlayer->GetASWControls() == ASWC_TOPDOWN )
	{
		CAM_ToThirdPerson();
	}
	else
	{
		CAM_ToFirstPerson();
	}
}

// asw - sets us up for moving the camera around in demos
void ASWDemoCamera_f()
{
	if ( !engine->IsPlayingDemo() )
		return;

	engine->ClientCmd( "firstperson" );
	engine->ClientCmd( "asw_hl2_camera 1" );
	engine->ClientCmd( "asw_controls 0" );
}
ConCommand asw_demo_camera( "asw_demo_camera", ASWDemoCamera_f );
