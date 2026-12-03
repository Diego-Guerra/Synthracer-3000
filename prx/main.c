#include <pspsdk.h>
#include <pspkernel.h>
#include <pspctrl.h>
#include <pspsysmem_kernel.h>
#include <systemctrl.h>

PSP_MODULE_INFO("volmon", PSP_MODULE_KERNEL, 1, 0);

typedef int (*ImposeGetParamFn)(int param);
static ImposeGetParamFn g_impose_get_param = NULL;

int volmon_get_state(unsigned int *out_btns, int *out_vol) {
    u32 k1 = pspSdkSetK1(0);

    SceCtrlData kpad;
    if (sceCtrlPeekBufferPositive(&kpad, 1) >= 0) {
        if (out_btns) *out_btns = kpad.Buttons;
    } else {
        if (out_btns) *out_btns = 0;
    }

    int vol = -1;
    if (g_impose_get_param) {
        int mute = g_impose_get_param(0x8); /* PSP_IMPOSE_MUTE */
        if (mute == 1) {
            vol = 0;
        } else {
            int raw = g_impose_get_param(0x1); /* PSP_IMPOSE_MAIN_VOLUME (0..30) */
            if (raw >= 0 && raw <= 30) vol = raw;
        }
    }
    if (out_vol) *out_vol = vol;

    pspSdkSetK1(k1);
    return 0;
}

int module_start(SceSize args, void *argp) {
    u32 addr = (u32)sctrlHENFindFunction(
        "sceImpose_Driver", "sceImpose_driver", 0xDC3BECFF);
    /* Reject NULL and PSP error codes (0x80xxxxxx); valid kernel code lives in 0x88000000..0x8BFFFFFF. */
    if ((addr & 0xFC000000u) == 0x88000000u) {
        g_impose_get_param = (ImposeGetParamFn)addr;
    } else {
        g_impose_get_param = NULL;
    }
    return 0;
}

int module_stop(void) {
    return 0;
}
