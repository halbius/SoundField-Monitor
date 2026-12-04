/*
 *  SFDSP_Describe.cpp
 *  Beschreibung des Plugins: eine Komponente pro Ausgangslayout,
 *  jeweils Native + TI (HDX).
 */
#include "SFDSP_Describe.h"
#include "SFDSP_Defs.h"
#include "SFDSP_Alg.h"
#include "SFDSP_Parameters.h"

#include "AAX_ICollection.h"
#include "AAX_IComponentDescriptor.h"
#include "AAX_IEffectDescriptor.h"
#include "AAX_IPropertyMap.h"
#include "AAX_Exception.h"
#include "AAX_Errors.h"
#include "AAX_Assert.h"

namespace
{
    struct SLayoutDesc
    {
        AAX_EStemFormat outFormat;
        AAX_CTypeID     idNative;
        AAX_CTypeID     idTI;
    };

    // Eingang immer HOA 1st (A-Format), ein Eintrag pro Ausgangsformat
    // (wie beim Original). TODO: Stem-Formate gegen AAX_Enums.h pruefen.
    const SLayoutDesc kLayouts[] =
    {
        { AAX_eStemFormat_Mono,       cSFDSP_PlugInID_Native_Mono, cSFDSP_PlugInID_TI_Mono },
        { AAX_eStemFormat_Stereo,     cSFDSP_PlugInID_Native_St,   cSFDSP_PlugInID_TI_St   },
        { AAX_eStemFormat_5_1,        cSFDSP_PlugInID_Native_51,   cSFDSP_PlugInID_TI_51   },
        { AAX_eStemFormat_7_1_DTS,    cSFDSP_PlugInID_Native_71,   cSFDSP_PlugInID_TI_71   },
        { AAX_eStemFormat_5_1_4,      cSFDSP_PlugInID_Native_514,  cSFDSP_PlugInID_TI_514  },
        { AAX_eStemFormat_7_1_4,      cSFDSP_PlugInID_Native_714,  cSFDSP_PlugInID_TI_714  },
        { AAX_eStemFormat_Ambi_1_ACN, cSFDSP_PlugInID_Native_FOA,  cSFDSP_PlugInID_TI_FOA  }
    };
}

// ***************************************************************************
// ROUTINE:	DescribeAlgorithmComponent
// ***************************************************************************
static void DescribeAlgorithmComponent(AAX_IComponentDescriptor* outDesc,
	const SLayoutDesc& layout)
{
	AAX_CheckedResult err;

	err = outDesc->AddAudioIn(eAlgFieldID_AudioIn);
	err = outDesc->AddAudioOut(eAlgFieldID_AudioOut);
	err = outDesc->AddAudioBufferLength(eAlgFieldID_BufferSize);

	err = outDesc->AddDataInPort(eAlgPortID_BypassIn, sizeof(int32_t));
	err = outDesc->AddDataInPort(eAlgPortID_CoefsIn, sizeof(SFCoeffs));
	err = outDesc->AddPrivateData(eAlgFieldID_State, sizeof(SFState),
	                              AAX_ePrivateDataOptions_DefaultOptions);

	AAX_IPropertyMap* const properties = outDesc->NewPropertyMap();
	if (!properties)
		err = AAX_ERROR_NULL_OBJECT;

	err = properties->AddProperty(AAX_eProperty_ManufacturerID, cSFDSP_ManufactureID);
	err = properties->AddProperty(AAX_eProperty_ProductID, cSFDSP_ProductID);
	err = properties->AddProperty(AAX_eProperty_CanBypass, true);
	err = properties->AddProperty(AAX_eProperty_UsesClientGUI, true);   // generische Pro-Tools-Oberflaeche

	// Format-aendernd: HOA 1st rein, Abhoerformat raus
	err = properties->AddProperty(AAX_eProperty_InputStemFormat, AAX_eStemFormat_Ambi_1_ACN);
	err = properties->AddProperty(AAX_eProperty_OutputStemFormat, layout.outFormat);

	err = properties->AddProperty(AAX_eProperty_PlugInID_Native, layout.idNative);
	err = properties->AddProperty(AAX_eProperty_PlugInID_TI, layout.idTI);

	// Native
	err = properties->AddPointerProperty(AAX_eProperty_NativeProcessProc,
		reinterpret_cast<const void*>(&SFDSP_AlgorithmProcessFunction));
	err = properties->AddPointerProperty(AAX_eProperty_NativeInstanceInitProc,
		reinterpret_cast<const void*>(&SFDSP_AlgorithmInitFunction));

	// TI / HDX
	// TODO: Platzhalter, mit dem Cycle-Count-Tool messen und eintragen
	err = properties->AddProperty(AAX_eProperty_TI_InstanceCycleCount, 1000);
	err = properties->AddProperty(AAX_eProperty_TI_SharedCycleCount, 100);
	err = properties->AddProperty(AAX_eProperty_DSP_AudioBufferLength, AAX_eAudioBufferLengthDSP_Default);

	err = properties->AddPointerProperty(AAX_eProperty_TIDLLFileName, "SFDSP_MM_TI.dll");
	err = properties->AddPointerProperty(AAX_eProperty_TIProcessProc, "AlgEntry");
	err = properties->AddPointerProperty(AAX_eProperty_TIInstanceInitProc, "AlgInit");

	err = outDesc->AddProcessProc(properties);
}

// ***************************************************************************
// ROUTINE:	DescribeEffect
// ***************************************************************************
static AAX_Result DescribeEffect(AAX_IEffectDescriptor* outDescriptor)
{
	AAX_CheckedResult err;
	AAX_IComponentDescriptor* const compDesc = outDescriptor->NewComponentDescriptor();
	if (!compDesc)
		err = AAX_ERROR_NULL_OBJECT;

	err = outDescriptor->AddName("SoundField Monitor DSP");
	err = outDescriptor->AddName("SF Monitor DSP");
	err = outDescriptor->AddName("SF Mon");
	err = outDescriptor->AddName("SFMn");
	err = outDescriptor->AddName("SFM");
	err = outDescriptor->AddName("SF");
	err = outDescriptor->AddCategory(AAX_ePlugInCategory_SoundField);

	for (const SLayoutDesc& layout : kLayouts)
	{
		err = compDesc->Clear();
		DescribeAlgorithmComponent(compDesc, layout);
		err = outDescriptor->AddComponent(compDesc);
	}

	err = outDescriptor->AddProcPtr(reinterpret_cast<void*>(SFDSP_Parameters::Create),
	                                kAAX_ProcPtrID_Create_EffectParameters);
	err = outDescriptor->AddResourceInfo(AAX_eResourceType_PageTable, "SFDSPPages.xml");

	return err;
}

// ***************************************************************************
// ROUTINE:	GetEffectDescriptions
// ***************************************************************************
AAX_Result GetEffectDescriptions(AAX_ICollection* outCollection)
{
	AAX_CheckedResult err;
	AAX_IEffectDescriptor* const plugInDescriptor = outCollection->NewDescriptor();
	if (plugInDescriptor)
	{
		AAX_SWALLOW_MULT(
			err = DescribeEffect(plugInDescriptor);
			err = outCollection->AddEffect(kEffectID_SFDSP, plugInDescriptor);
		);
	}
	else
		err = AAX_ERROR_NULL_OBJECT;

	err = outCollection->SetManufacturerName("CPU (Christians PlugIn Units)");
	err = outCollection->AddPackageName("SoundField Monitor DSP");
	err = outCollection->AddPackageName("SF Monitor DSP");
	err = outCollection->AddPackageName("SFM");
	err = outCollection->SetPackageVersion(1);

	return err;
}
