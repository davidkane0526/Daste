#pragma once
#include "MaterialParameters.h"
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
#define DKM_CALL __stdcall
#else
#define DKM_CALL
#endif

enum DkmConstants {
    DKM_ABI_VERSION_1 = 1
};

// All functions are noexcept internally and return HRESULT (0 = S_OK).
// A window may only hold one active DKMaterial session at a time.
int32_t DKM_CALL dkm_attach_v1(
    uintptr_t hwnd,
    uint32_t role,
    uint32_t kind,
    const dk::material::GlassParamsV1* params) noexcept;

int32_t DKM_CALL dkm_update_v1(
    uintptr_t hwnd,
    const dk::material::GlassParamsV1* params) noexcept;

int32_t DKM_CALL dkm_set_visible(uintptr_t hwnd, int32_t visible) noexcept;
int32_t DKM_CALL dkm_set_opacity(uintptr_t hwnd, float opacity) noexcept;
int32_t DKM_CALL dkm_set_bubble_beak(uintptr_t hwnd, float beakHeightDip, int32_t direction) noexcept;
int32_t DKM_CALL dkm_resize(uintptr_t hwnd, uint32_t widthPx, uint32_t heightPx, float dpi) noexcept;
int32_t DKM_CALL dkm_sync(uintptr_t hwnd) noexcept;
void DKM_CALL dkm_detach(uintptr_t hwnd) noexcept;

int32_t DKM_CALL dkm_query_result_v1(
    uintptr_t hwnd,
    dk::material::MaterialResult* outResult) noexcept;

int32_t DKM_CALL dkm_last_error(void) noexcept;

#ifdef __cplusplus
}
#endif
