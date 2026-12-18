#ifndef GPB_API_H
#define GPB_API_H

/* GP Bikes data version 12, interface version 9.
   Keep field types and ordering in sync with PiBoSo's Win64 example:
   https://www.gp-bikes.com/downloads/gpb_example.c */

typedef struct {
    int m_iRPM;
    float m_fEngineTemperature;
    float m_fWaterTemperature;
    int m_iGear;
    float m_fFuel;
    float m_fSpeedometer; /* m/s */
    float m_fPosX, m_fPosY, m_fPosZ;
    float m_fVelocityX, m_fVelocityY, m_fVelocityZ;
    float m_fAccelerationX, m_fAccelerationY, m_fAccelerationZ;
    float m_aafRot[3][3];
    float m_fYaw, m_fPitch, m_fRoll;
    float m_fYawVelocity, m_fPitchVelocity, m_fRollVelocity;
    float m_fPitchRel, m_fRollRel;
    float m_afSuspLength[2]; /* metres, front then rear */
    float m_afSuspVelocity[2];
    int m_iCrashed;
    float m_fSteer;
    float m_fInputThrottle;
    float m_fThrottle;
    float m_fFrontBrake;
    float m_fRearBrake;
    float m_fClutch;
    float m_afWheelSpeed[2];
    int m_aiWheelMaterial[2];
    float m_aafTreadTemperature[2][3];
    float m_afBrakePressure[2];
    float m_fSteerTorque;
    int m_iPitLimiter;
    int m_iECUMode;
    char m_szEngineMapping[3];
    int m_iTractionControl;
    int m_iEngineBraking;
    int m_iAntiWheeling;
    int m_iECUState;
    float m_fRiderLRLean;
} SPluginsBikeData_t;

typedef struct {
    float m_aafPos[4][2]; /* counterclockwise, (0,0) top left to (1,1) bottom right */
    int m_iSprite;        /* 1-based sprite index, 0 = solid color */
    unsigned long m_ulColor; /* ABGR on Win64 (32-bit unsigned long) */
} SPluginQuad_t;

_Static_assert(sizeof(SPluginsBikeData_t) == 256,
               "GP Bikes telemetry layout changed");
#ifdef _WIN32
_Static_assert(sizeof(SPluginQuad_t) == 40, "GP Bikes quad layout changed");
#endif

#endif
