/*
 *  SFDSP_Parameters.h
 *  Data Model: Parameter verwalten, Koeffizienten berechnen.
 *  Alle Klang-Parameter haengen ueber den Packet Dispatcher an einem
 *  gemeinsamen Paket (wie die Audio-Parameter in PreampCtrl).
 */
#pragma once
#ifndef SFDSP_PARAMETERS_H
#define SFDSP_PARAMETERS_H

#include "AAX_CEffectParameters.h"
#include "AAX_CString.h"
#include "SFCoeffs.h"

#include <map>

class SFDSP_Parameters : public AAX_CEffectParameters
{
public:
	SFDSP_Parameters();
	~SFDSP_Parameters() AAX_OVERRIDE {}

	static AAX_CEffectParameters* AAX_CALLBACK Create();

	AAX_Result EffectInit() AAX_OVERRIDE;

private:
	AAX_Result UpdatePacket_Coefs(AAX_CPacket& ioPacket);

	void    AddFloatParam(const char* id, const char* name, float def, float lo, float hi,
	                      const char* unit, int32_t steps);
	void    AddListParam(const char* id, const char* name, const std::map<int32_t, AAX_CString>& states);
	float   GetFloat(AAX_CParamID id);
	int32_t GetInt(AAX_CParamID id);
	void    FillParams(sf::Params& p);

	AAX_EStemFormat mStemFormat;
};

#endif // SFDSP_PARAMETERS_H
