/*
 *  SFDSP_Alg.h
 *  Algorithmus-Kontext. Wird von Native und TI gemeinsam verwendet.
 */
#ifndef SFDSP_ALG_H
#define SFDSP_ALG_H

#include "AAX.h"

// Koeffizienten- und Zustandsstrukturen mit AAX-Alignment (wie PreampCtrl)
#include AAX_ALIGN_FILE_BEGIN
#include AAX_ALIGN_FILE_ALG
#include AAX_ALIGN_FILE_END
#include "SFCore.h"
#include AAX_ALIGN_FILE_BEGIN
#include AAX_ALIGN_FILE_RESET
#include AAX_ALIGN_FILE_END

// ----------------------------------------------------------------------------
// Kontext-Struktur
// ----------------------------------------------------------------------------
struct SSFDSP_Alg_Context
{
    int32_t*    mCtrlBypassP;   // Data-In-Port: Master-Bypass
    SFCoeffs*   mCoefsP;        // Data-In-Port: kompletter Koeffizientenblock
    SFState*    mStateP;        // Private Data: Filter- und Glaettungszustand

    float**     mInputPP;       // 4 Kanaele A-Format (HOA-1st-Spur)
    float**     mOutputPP;      // 1, 2, 4, 6, 8, 10 oder 12 Kanaele je nach Komponente
    int32_t*    mBufferSize;
};

enum ESFDSP_Alg_PortID
{
    eAlgPortID_BypassIn     = AAX_FIELD_INDEX(SSFDSP_Alg_Context, mCtrlBypassP),
    eAlgPortID_CoefsIn      = AAX_FIELD_INDEX(SSFDSP_Alg_Context, mCoefsP),
    eAlgFieldID_State       = AAX_FIELD_INDEX(SSFDSP_Alg_Context, mStateP),

    eAlgFieldID_AudioIn     = AAX_FIELD_INDEX(SSFDSP_Alg_Context, mInputPP),
    eAlgFieldID_AudioOut    = AAX_FIELD_INDEX(SSFDSP_Alg_Context, mOutputPP),
    eAlgFieldID_BufferSize  = AAX_FIELD_INDEX(SSFDSP_Alg_Context, mBufferSize)
};

// ----------------------------------------------------------------------------
// Callbacks
// ----------------------------------------------------------------------------
void
AAX_CALLBACK
SFDSP_AlgorithmProcessFunction(
    SSFDSP_Alg_Context* const   inInstancesBegin[],
    const void*                 inInstancesEnd);

int32_t
AAX_CALLBACK
SFDSP_AlgorithmInitFunction(
    const SSFDSP_Alg_Context*        inInstanceContext,
    AAX_EComponentInstanceInitAction inAction);

#endif // SFDSP_ALG_H
