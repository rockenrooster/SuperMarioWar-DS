/* Our ARM7: calico's default ds7_maine without the wireless manager and
 * Maxmod, plus the local wireless radio (net7_radio.c), which
 * stays off until the ARM9 opens a session. Derived from devkitPro's combined
 * template (examples/nds/templates/combined/arm7), which carries this notice:
 *
 *   Copyright (C) 2005 - 2010 Michael Noland (joat), Jason Rogers (dovoto),
 *   Dave Murphy (WinterMute)
 *
 *   This software is provided 'as-is', without any express or implied
 *   warranty.  In no event will the authors be held liable for any damages
 *   arising from the use of this software. Permission is granted to anyone to
 *   use this software for any purpose, including commercial applications, and
 *   to alter it and redistribute it freely, subject to the following
 *   restrictions: 1. The origin of this software must not be misrepresented;
 *   2. Altered source versions must be plainly marked as such; 3. This notice
 *   may not be removed or altered from any source distribution. */
#include <calico.h>

#include "net7.h"

int main(void)
{
    /* Read settings from NVRAM */
    envReadNvramSettings();

    /* Extended keypad server (X/Y/hinge) */
    keypadStartExtServer();

    /* Configure and enable the VBlank interrupt */
    lcdSetIrqMask(DISPSTAT_IE_ALL, DISPSTAT_IE_VBLANK);
    irqEnable(IRQ_VBLANK);

    rtcInit();
    rtcSyncTime();
    pmInit();
    blkInit();

    touchInit();
    touchStartServer(80, MAIN_THREAD_PRIO);

    /* The ARM9's soundPlaySample and friends. The microphone is unused, but
     * libnds' first sound call waits for its server too: without it the ARM9
     * hangs there. */
    soundStartServer(MAIN_THREAD_PRIO - 0x10);
    micStartServer(MAIN_THREAD_PRIO - 0x18);

    net7Init();

    while (pmMainLoop())
        threadWaitForVBlank();

    return 0;
}
