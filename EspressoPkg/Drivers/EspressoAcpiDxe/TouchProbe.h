#ifndef TOUCH_PROBE_H_
#define TOUCH_PROBE_H_

#include <Uefi.h>

/**
  Power the touch panel and look for an RMI4 controller.
  GPIO2, I2C1 and I2C3 must already be clocked.
**/
BOOLEAN
ProbeRmi4Touch (
  VOID
  );

#endif
