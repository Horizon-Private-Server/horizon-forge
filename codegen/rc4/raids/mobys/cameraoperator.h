#ifndef RAIDS_CAMERAOPERATOR_H
#define RAIDS_CAMERAOPERATOR_H

#define CAMERAOPERATOR_OCLASS (9258)
#define CAMERAOPERATOR_ALT_OCLASS (8269)

enum CameraOperatorState
{
  CAMERAOPERATOR_STATE_FLOATING = 1,
  CAMERAOPERATOR_STATE_FALLING
};

struct CameraOperatorPVar
{
  float BaseZ;
  float BobPhase;
  float FallTime;
  float FallSpeed;
};

void cameraoperatorInit(void);

#endif // RAIDS_CAMERAOPERATOR_H
