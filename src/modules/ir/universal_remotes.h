#ifndef __UNIVERSAL_REMOTES_H
#define __UNIVERSAL_REMOTES_H
#include <Arduino.h>

// Opens the "Universal Remotes" screen: pick TV/Audio/Projector/AC,
// pick a button (Power, Vol_up, ...), then cycles every known brand's
// code for that button until SEL confirms it worked or ESC cancels.
void universalRemoteMenu();

#endif
