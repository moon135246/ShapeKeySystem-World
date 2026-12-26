// Experimental in-process API, separate from WPH ABI v1. x64, default packing.
#pragma once
#include <windows.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef enum WphMirrorOp {
    WPH_MIRROR_FACE=0, WPH_MIRROR_TORSO=1, WPH_MIRROR_FULL=2,
    WPH_MIRROR_CLOSE=3, WPH_MIRROR_LEFT=4, WPH_MIRROR_RIGHT=5,
    WPH_MIRROR_SMALLER=6, WPH_MIRROR_LARGER=7, WPH_MIRROR_RESET=8,
    WPH_MIRROR_FREE=9, WPH_MIRROR_CLASSIC=10, WPH_MIRROR_FOLD=11,
    WPH_MIRROR_TOGGLE=12, WPH_MIRROR_OPEN=13
} WphMirrorOp;
typedef struct WphOverlayState {
    UINT size;             // caller initializes to sizeof(WphOverlayState)
    BOOL ready;            // presenter active on a compatible target
    UINT width,height;     // back buffer physical pixels
    BOOL mirror;           // open even during loading
    BOOL loaded;           // model preview has rendered
    UINT view;             // 0 face, 1 torso, 2 full
    BOOL classic,folded;
    UINT zoomPercent;
} WphOverlayState;
typedef struct WphOverlayClient {
    UINT size,version;     // sizeof(WphOverlayClient), 1
    HWND game;
    BOOL (WINAPI *state)(WphOverlayState* out);
    BOOL (WINAPI *command)(UINT op);
    // Opaque top-down BGRX 32 bpp, tightly packed. Copied on return.
    // Physical pixels x,y from top left. Maximum 2048 x 2048. NULL clears.
    BOOL (WINAPI *panel)(const void* pixels,UINT width,UINT height,UINT x,UINT y);
} WphOverlayClient;
// Hub exports this symbol. TRUE if accepted. Both modules process-lifetime.
// SKS retries from worker until TRUE. Hub must copy the table before returning.
// Check state.ready and use preview mode only while ready and game is foreground.
// Opt-in: nativePC/plugins/WorldShapeKeys/overlay.preview and ScreenMode=FullScreen.
typedef BOOL (WINAPI *WphRegisterOverlayPreviewV1Fn)(const WphOverlayClient* client);
#define WPH_OVERLAY_PREVIEW_EXPORT "WphRegisterOverlayPreviewV1"
#ifdef __cplusplus
}
#endif
