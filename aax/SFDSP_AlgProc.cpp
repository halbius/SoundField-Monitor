/*
 *  SFDSP_AlgProc.cpp
 *  Algorithmus-Callbacks. Laeuft nativ und auf HDX (TI).
 *  Die eigentliche Verarbeitung steckt in SFCore.c.
 */
#include "SFDSP_Alg.h"
#include "AAX.h"

//==============================================================================
// Init: Zustand beim Anlegen und bei Reset (z. B. Transport-Stopp) loeschen
//==============================================================================
int32_t
AAX_CALLBACK
SFDSP_AlgorithmInitFunction(
    const SSFDSP_Alg_Context*        inInstanceContext,
    AAX_EComponentInstanceInitAction inAction)
{
    if (inAction == AAX_eComponentInstanceInitAction_AddingNewInstance ||
        inAction == AAX_eComponentInstanceInitAction_ResetInstance)
    {
        SFCore_Reset(inInstanceContext->mStateP);
    }
    return AAX_SUCCESS;
}

//==============================================================================
// Verarbeitung
//
// Format-aendernd: Eingang immer 4 Kanaele A-Format (HOA 1st),
// Ausgang je nach Komponente 1..12 Kanaele.
// Signalkette:  A-Format[4] -> A2B -> Kapselkorrektur -> Decoder -> Out[N]
// Bypass:       Kapseln 1..min(4, N) durchreichen, restliche Ausgaenge stumm
//==============================================================================
void
AAX_CALLBACK
SFDSP_AlgorithmProcessFunction(
    SSFDSP_Alg_Context* const   inInstancesBegin[],
    const void*                 inInstancesEnd)
{
    for (SSFDSP_Alg_Context* const* walk = inInstancesBegin; walk < inInstancesEnd; ++walk)
    {
        SSFDSP_Alg_Context* AAX_RESTRICT instance = *walk;

        const SFCoeffs* const AAX_RESTRICT coefs = instance->mCoefsP;
        SFState* const AAX_RESTRICT        state = instance->mStateP;
        const int32_t bypass     = *instance->mCtrlBypassP;
        const int32_t buffersize = *instance->mBufferSize;
        int32_t numCh            = coefs->numCh;

        const float* const* inputs  = instance->mInputPP;
        float* const*       outputs = instance->mOutputPP;

        if (numCh <= 0)
        {
            // Noch kein Koeffizientenpaket angekommen. Jede Komponente hat
            // mindestens einen Ausgang; nur der wird sicher stumm geschaltet.
            for (int t = 0; t < buffersize; ++t)
                outputs[0][t] = 0.0f;
            continue;
        }
        if (numCh > SF_MAX_OUT)
            numCh = SF_MAX_OUT;

        if (bypass)
        {
            const int32_t numPass = numCh < SF_NUM_IN ? numCh : SF_NUM_IN;
            for (int ch = 0; ch < numPass; ++ch)
                if (outputs[ch] != inputs[ch])
                    for (int t = 0; t < buffersize; ++t)
                        outputs[ch][t] = inputs[ch][t];
            for (int ch = numPass; ch < numCh; ++ch)
                for (int t = 0; t < buffersize; ++t)
                    outputs[ch][t] = 0.0f;

            // Filterzustand zuruecksetzen, damit nach dem Bypass nichts nachklingt
            SFCore_Reset(state);
            continue;
        }

        SFCore_Process(coefs, state, inputs, outputs, buffersize);
    }
}
