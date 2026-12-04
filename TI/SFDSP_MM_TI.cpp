/*================================================================================================*/
/*
 *  SoundField Monitor DSP
 *  TI DSP Algorithm Entry Points (nach dem Muster von PreampCtrl_MM_TI.cpp)
 */
/*================================================================================================*/

// Host Alg wrapper shim headers
#include "SFDSP_AlgProc.cpp"
#include "SFCore.c"
#include "elf_linkage_aax_ccsv5.h"

// Verarbeitung
extern "C"
TI_EXPORT
void AlgEntry(  SSFDSP_Alg_Context * const      inInstancesBegin [],
                const void *                    inInstancesEnd)
{
    SFDSP_AlgorithmProcessFunction(
        inInstancesBegin,
        inInstancesEnd);
}

// Instanz-Init (Zustand loeschen beim Anlegen / Reset)
extern "C"
TI_EXPORT
int32_t AlgInit(const SSFDSP_Alg_Context *       inInstanceContext,
                AAX_EComponentInstanceInitAction inAction)
{
    return SFDSP_AlgorithmInitFunction(inInstanceContext, inAction);
}
