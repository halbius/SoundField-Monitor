/*
 *  SFDSP_Defs.h
 *  IDs und Parameter-IDs fuer den latenzfreien NT-SF1-Abhoerdecoder.
 */
#ifndef SFDSP_DEFS_H
#define SFDSP_DEFS_H

#include "AAX.h"

// ----------------------------------------------------------------------------
// IDs
// Manufacturer-ID: ueblich ist EINE ID fuer alle eigenen Plugins (Hersteller,
// nicht Produkt). TODO: endgueltige ID festlegen. Bei PreampCtrl nur mit
// Vorsicht aendern, sonst erkennt Pro Tools gespeicherte Sessions nicht wieder.
// ----------------------------------------------------------------------------
const AAX_CTypeID cSFDSP_ManufactureID       = 'PrCA';   // TODO, vorerst wie PreampCtrl
const AAX_CTypeID cSFDSP_ProductID           = 'SFdp';

// Je Ausgangsformat ein Paar (Native, TI). Eingang immer HOA 1st (A-Format).
const AAX_CTypeID cSFDSP_PlugInID_Native_Mono = 'SFn1';
const AAX_CTypeID cSFDSP_PlugInID_TI_Mono     = 'SFt1';
const AAX_CTypeID cSFDSP_PlugInID_Native_St   = 'SFn2';
const AAX_CTypeID cSFDSP_PlugInID_TI_St       = 'SFt2';
const AAX_CTypeID cSFDSP_PlugInID_Native_51   = 'SFn5';
const AAX_CTypeID cSFDSP_PlugInID_TI_51       = 'SFt5';
const AAX_CTypeID cSFDSP_PlugInID_Native_71   = 'SFn7';
const AAX_CTypeID cSFDSP_PlugInID_TI_71       = 'SFt7';
const AAX_CTypeID cSFDSP_PlugInID_Native_514  = 'SFnA';
const AAX_CTypeID cSFDSP_PlugInID_TI_514      = 'SFtA';
const AAX_CTypeID cSFDSP_PlugInID_Native_714  = 'SFnB';
const AAX_CTypeID cSFDSP_PlugInID_TI_714      = 'SFtB';
const AAX_CTypeID cSFDSP_PlugInID_Native_FOA  = 'SFnF';   // AmbiX (ACN/SN3D)
const AAX_CTypeID cSFDSP_PlugInID_TI_FOA      = 'SFtF';

const AAX_CEffectID kEffectID_SFDSP = "com.christianalpen.aax.sfmonitor-dsp";


// ----------------------------------------------------------------------------
// Parameter-IDs
// ----------------------------------------------------------------------------
#define SFDSP_ParamID_Order      "Order"
#define SFDSP_ParamID_Mount      "Mount"
#define SFDSP_ParamID_Yaw        "Yaw"
#define SFDSP_ParamID_Pitch      "Pitch"
#define SFDSP_ParamID_Roll       "Roll"
#define SFDSP_ParamID_Pattern    "Pattern"
#define SFDSP_ParamID_Gain       "Gain"
#define SFDSP_ParamID_LFE        "LFE"
#define SFDSP_ParamID_WShelf     "WShelf"
#define SFDSP_ParamID_XYZShelf   "XYZShelf"
#define SFDSP_ParamID_ShelfFreq  "ShelfFreq"
#define SFDSP_ParamID_StereoAng  "StereoAng"   // nur Stereo
#define SFDSP_ParamID_Input      "Input"       // NT-SF1 / FuMa / AmbiX
// Pattern-Trims pro Lautsprecher: "PT_<Name>", Pegelgruppen: "Lvl_<Gruppe>"
// (Tabelle in SFDSP_Parameters.cpp)

#endif // SFDSP_DEFS_H
