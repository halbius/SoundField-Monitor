/*
 *  SFDSP_Parameters.cpp
 */
#include "SFDSP_Parameters.h"
#include "SFDSP_Defs.h"
#include "SFDSP_Alg.h"

#include "AAX_CParameter.h"
#include "AAX_CBinaryTaperDelegate.h"
#include "AAX_CBinaryDisplayDelegate.h"
#include "AAX_CLinearTaperDelegate.h"
#include "AAX_CNumberDisplayDelegate.h"
#include "AAX_CUnitDisplayDelegateDecorator.h"
#include "AAX_CStateTaperDelegate.h"
#include "AAX_CStringDisplayDelegate.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <memory>

namespace
{
	// Kapselreihenfolge: alle 24 Permutationen von FLU, FRD, BLD, BRU
	const sf::Capsule kCaps[4]     = { sf::Capsule::FLU, sf::Capsule::FRD, sf::Capsule::BLD, sf::Capsule::BRU };
	const char* const kCapNames[4] = { "FLU", "FRD", "BLD", "BRU" };

	struct SOrderTable
	{
		int perm[24][4];
		std::map<int32_t, AAX_CString> names;

		SOrderTable()
		{
			int n = 0;
			for (int a = 0; a < 4; ++a)
			for (int b = 0; b < 4; ++b) if (b != a)
			for (int c = 0; c < 4; ++c) if (c != a && c != b)
			{
				const int d = 6 - a - b - c;
				perm[n][0] = a; perm[n][1] = b; perm[n][2] = c; perm[n][3] = d;
				char text[24];
				std::snprintf(text, sizeof text, "%s %s %s %s",
				              kCapNames[a], kCapNames[b], kCapNames[c], kCapNames[d]);
				names[n] = AAX_CString(text);
				++n;
			}
		}
	};
	const SOrderTable& OrderTable() { static const SOrderTable t; return t; }

	// Lautsprecher -> Pattern-Trim-Parameter und Pegelgruppe
	struct SChannelParam
	{
		const char* speaker;    // Name aus sf::channelName()
		const char* trimID;
		const char* trimName;
		const char* groupID;
	};
	const SChannelParam kChannelParams[] =
	{
		{ "L",   "PT_L",   "Pat Trim L",   "Lvl_LR"   },
		{ "R",   "PT_R",   "Pat Trim R",   "Lvl_LR"   },
		{ "C",   "PT_C",   "Pat Trim C",   "Lvl_C"    },
		{ "Ls",  "PT_Ls",  "Pat Trim Ls",  "Lvl_Side" },
		{ "Rs",  "PT_Rs",  "Pat Trim Rs",  "Lvl_Side" },
		{ "Lss", "PT_Lss", "Pat Trim Lss", "Lvl_Side" },
		{ "Rss", "PT_Rss", "Pat Trim Rss", "Lvl_Side" },
		{ "Lsr", "PT_Lsr", "Pat Trim Lsr", "Lvl_Rear" },
		{ "Rsr", "PT_Rsr", "Pat Trim Rsr", "Lvl_Rear" },
		{ "Ltf", "PT_Ltf", "Pat Trim Ltf", "Lvl_TF"   },
		{ "Rtf", "PT_Rtf", "Pat Trim Rtf", "Lvl_TF"   },
		{ "Ltr", "PT_Ltr", "Pat Trim Ltr", "Lvl_TR"   },
		{ "Rtr", "PT_Rtr", "Pat Trim Rtr", "Lvl_TR"   }
	};

	struct SGroupParam { const char* id; const char* name; const char* name5x; };
	const SGroupParam kGroupParams[] =
	{
		{ "Lvl_LR",   "Pegel L+R",     "Pegel L+R"   },
		{ "Lvl_C",    "Pegel C",       "Pegel C"     },
		{ "Lvl_Side", "Pegel Lss+Rss", "Pegel Ls+Rs" },
		{ "Lvl_Rear", "Pegel Lsr+Rsr", "Pegel Lsr+Rsr" },
		{ "Lvl_TF",   "Pegel Ltf+Rtf", "Pegel Ltf+Rtf" },
		{ "Lvl_TR",   "Pegel Ltr+Rtr", "Pegel Ltr+Rtr" }
	};

	const SChannelParam* FindChannel(const char* speaker)
	{
		for (size_t i = 0; i < sizeof(kChannelParams) / sizeof(kChannelParams[0]); ++i)
			if (std::strcmp(kChannelParams[i].speaker, speaker) == 0)
				return &kChannelParams[i];
		return nullptr;
	}

	bool IsSurround(sf::Layout l)
	{
		return l == sf::Layout::L5_1 || l == sf::Layout::L7_1 ||
		       l == sf::Layout::L5_1_4 || l == sf::Layout::L7_1_4;
	}

	sf::Layout LayoutFromStem(AAX_EStemFormat f)
	{
		switch (f)
		{
			case AAX_eStemFormat_Mono:       return sf::Layout::Mono;
			case AAX_eStemFormat_Stereo:     return sf::Layout::Stereo;
			case AAX_eStemFormat_Ambi_1_ACN: return sf::Layout::AmbiX_FOA;
			case AAX_eStemFormat_5_1:        return sf::Layout::L5_1;
			case AAX_eStemFormat_7_1_DTS:    return sf::Layout::L7_1;
			case AAX_eStemFormat_5_1_4:      return sf::Layout::L5_1_4;
			case AAX_eStemFormat_7_1_4:
			default:                         return sf::Layout::L7_1_4;
		}
	}
}

// *******************************************************************************
AAX_CEffectParameters* AAX_CALLBACK SFDSP_Parameters::Create()
{
	return new SFDSP_Parameters();
}

SFDSP_Parameters::SFDSP_Parameters()
	: AAX_CEffectParameters()
	, mStemFormat(AAX_eStemFormat_7_1_4)
{
}

// *******************************************************************************
// Hilfsfunktionen zum Anlegen; jeder Klang-Parameter loest dasselbe Paket aus
// *******************************************************************************
void SFDSP_Parameters::AddFloatParam(const char* id, const char* name, float def,
                                     float lo, float hi, const char* unit, int32_t steps)
{
	std::unique_ptr<AAX_IParameter> param(new AAX_CParameter<float>(
		id, AAX_CString(name), def,
		AAX_CLinearTaperDelegate<float>(lo, hi),
		AAX_CUnitDisplayDelegateDecorator<float>(AAX_CNumberDisplayDelegate<float>(), unit),
		true));
	param->SetNumberOfSteps(steps);
	param->SetType(AAX_eParameterType_Continuous);
	mParameterManager.AddParameter(param.release());
	mPacketDispatcher.RegisterPacket(id, eAlgPortID_CoefsIn,
		this, &SFDSP_Parameters::UpdatePacket_Coefs);
}

void SFDSP_Parameters::AddListParam(const char* id, const char* name,
                                    const std::map<int32_t, AAX_CString>& states)
{
	const int32_t n = static_cast<int32_t>(states.size());
	std::unique_ptr<AAX_IParameter> param(new AAX_CParameter<int32_t>(
		id, AAX_CString(name), static_cast<int32_t>(0),
		AAX_CStateTaperDelegate<int32_t>(0, n - 1),
		AAX_CStringDisplayDelegate<int32_t>(states), true));
	param->SetNumberOfSteps(n);
	param->SetType(AAX_eParameterType_Discrete);
	mParameterManager.AddParameter(param.release());
	mPacketDispatcher.RegisterPacket(id, eAlgPortID_CoefsIn,
		this, &SFDSP_Parameters::UpdatePacket_Coefs);
}

// *******************************************************************************
AAX_Result SFDSP_Parameters::EffectInit()
{
	// Ausgangsformat steht pro Instanz fest (Eingang immer HOA 1st)
	Controller()->GetOutputStemFormat(&mStemFormat);
	const sf::Layout layout = LayoutFromStem(mStemFormat);

	// Bypass (wie PreampCtrl)
	{
		AAX_CString id = cDefaultMasterBypassID;
		std::unique_ptr<AAX_IParameter> param(new AAX_CParameter<bool>(
			id, AAX_CString("Master Bypass"), false,
			AAX_CBinaryTaperDelegate<bool>(),
			AAX_CBinaryDisplayDelegate<bool>("bypass", "on"), true));
		param->SetNumberOfSteps(2);
		param->SetType(AAX_eParameterType_Discrete);
		mParameterManager.AddParameter(param.release());
		mPacketDispatcher.RegisterPacket(id.CString(), eAlgPortID_BypassIn);
	}

	// --- Eingang und Mikrofon ------------------------------------------------
	{
		std::map<int32_t, AAX_CString> m;
		m[0] = AAX_CString("NT-SF1 (A-Format)");
		m[1] = AAX_CString("B-Format (FuMa)");
		m[2] = AAX_CString("B-Format (AmbiX)");
		AddListParam(SFDSP_ParamID_Input, "Eingang", m);
	}
	AddListParam(SFDSP_ParamID_Order, "Kapselreihenfolge", OrderTable().names);
	{
		std::map<int32_t, AAX_CString> m;
		m[0] = AAX_CString("stehend");
		m[1] = AAX_CString("haengend");
		m[2] = AAX_CString("End-Fire");
		AddListParam(SFDSP_ParamID_Mount, "Montage", m);
	}

	AddFloatParam(SFDSP_ParamID_Yaw,       "Drehung",       0.0f, -180.0f,   180.0f, " deg", 361);
	AddFloatParam(SFDSP_ParamID_Pitch,     "Neigung",       0.0f,  -90.0f,    90.0f, " deg", 181);
	AddFloatParam(SFDSP_ParamID_Roll,      "Seite",         0.0f,  -90.0f,    90.0f, " deg", 181);

	// --- Virtuelle Mikrofone ---------------------------------------------------
	if (layout != sf::Layout::AmbiX_FOA)
		AddFloatParam(SFDSP_ParamID_Pattern, "Pattern",     0.5f,    0.0f,     1.0f, "",     101);
	if (layout == sf::Layout::Stereo)
		AddFloatParam(SFDSP_ParamID_StereoAng, "Stereo-Winkel", 45.0f, 0.0f, 90.0f, " deg",   91);

	// Pattern-Trim pro Lautsprecher (auf den Hauptwert addiert), ab Stereo
	if (layout == sf::Layout::Stereo || IsSurround(layout))
	{
		for (int ch = 0; ch < sf::numOutputs(layout); ++ch)
			if (const SChannelParam* cp = FindChannel(sf::channelName(layout, ch)))
				AddFloatParam(cp->trimID, cp->trimName, 0.0f, -1.0f, 1.0f, "", 201);
	}

	// --- Pegel -----------------------------------------------------------------
	AddFloatParam(SFDSP_ParamID_Gain,      "Gain",          0.0f,  -24.0f,    12.0f, " dB",  361);
	if (IsSurround(layout))
	{
		const bool is5x = (layout == sf::Layout::L5_1 || layout == sf::Layout::L5_1_4);
		for (size_t g = 0; g < sizeof(kGroupParams) / sizeof(kGroupParams[0]); ++g)
		{
			// Gruppe nur anlegen, wenn das Layout einen ihrer Lautsprecher hat
			bool used = false;
			for (int ch = 0; ch < sf::numOutputs(layout); ++ch)
				if (const SChannelParam* cp = FindChannel(sf::channelName(layout, ch)))
					used = used || std::strcmp(cp->groupID, kGroupParams[g].id) == 0;
			if (used)
				AddFloatParam(kGroupParams[g].id, is5x ? kGroupParams[g].name5x : kGroupParams[g].name,
				              0.0f, -60.0f, 12.0f, " dB", 721);
		}
	}
	if (sf::lfeIndex(layout) >= 0)
		AddFloatParam(SFDSP_ParamID_LFE,   "Pegel LFE",  -120.0f, -120.0f,     0.0f, " dB",  241);

	// --- Kapselkorrektur (nur NT-SF1) ------------------------------------------
	AddFloatParam(SFDSP_ParamID_WShelf,    "W Shelf",       0.0f,   -6.0f,     6.0f, " dB",  121);
	AddFloatParam(SFDSP_ParamID_XYZShelf,  "XYZ Shelf",     0.0f,   -6.0f,     6.0f, " dB",  121);
	AddFloatParam(SFDSP_ParamID_ShelfFreq, "Shelf Freq", 5000.0f, 1000.0f, 12000.0f, " Hz",  111);

	return AAX_SUCCESS;
}

// *******************************************************************************
float SFDSP_Parameters::GetFloat(AAX_CParamID id)
{
	float v = 0.0f;
	if (AAX_IParameter* p = mParameterManager.GetParameterByID(id))
		p->GetValueAsFloat(&v);
	return v;
}

int32_t SFDSP_Parameters::GetInt(AAX_CParamID id)
{
	int32_t v = 0;
	if (AAX_IParameter* p = mParameterManager.GetParameterByID(id))
		p->GetValueAsInt32(&v);
	return v;
}

void SFDSP_Parameters::FillParams(sf::Params& p)
{
	AAX_CSampleRate sr = 0;
	Controller()->GetSampleRate(&sr);
	p.sampleRate = sr > 0 ? sr : 48000.0;

	p.layout = LayoutFromStem(mStemFormat);
	if (p.layout == sf::Layout::Stereo)
		p.stereoAngleDeg = GetFloat(SFDSP_ParamID_StereoAng);

	switch (GetInt(SFDSP_ParamID_Input))
	{
		case 1:  p.input = sf::InputFormat::BFormat_FuMa;  break;
		case 2:  p.input = sf::InputFormat::BFormat_AmbiX; break;
		default: p.input = sf::InputFormat::NTSF1_AFormat; break;
	}

	// Pattern-Trim und Pegel pro Kanal (fehlende Parameter liefern 0)
	for (int ch = 0; ch < sf::numOutputs(p.layout); ++ch)
	{
		const SChannelParam* cp = FindChannel(sf::channelName(p.layout, ch));
		if (!cp) continue;
		p.patternTrim[ch]   = GetFloat(cp->trimID);
		p.channelGainDb[ch] = GetFloat(cp->groupID);
	}

	int32_t order = GetInt(SFDSP_ParamID_Order);
	if (order < 0 || order > 23) order = 0;
	for (int i = 0; i < 4; ++i)
		p.inputCapsule[i] = kCaps[OrderTable().perm[order][i]];

	switch (GetInt(SFDSP_ParamID_Mount))
	{
		case 1:  p.mount = sf::Mount::Inverted; break;
		case 2:  p.mount = sf::Mount::EndFire;  break;
		default: p.mount = sf::Mount::Upright;  break;
	}

	p.yawDeg     = GetFloat(SFDSP_ParamID_Yaw);
	p.pitchDeg   = GetFloat(SFDSP_ParamID_Pitch);
	p.rollDeg    = GetFloat(SFDSP_ParamID_Roll);
	p.pattern    = GetFloat(SFDSP_ParamID_Pattern);
	p.outGainDb  = GetFloat(SFDSP_ParamID_Gain);
	p.lfeGainDb  = GetFloat(SFDSP_ParamID_LFE);
	p.wShelfDb   = GetFloat(SFDSP_ParamID_WShelf);
	p.xyzShelfDb = GetFloat(SFDSP_ParamID_XYZShelf);
	p.wShelfHz   = p.xyzShelfHz = GetFloat(SFDSP_ParamID_ShelfFreq);
}

// *******************************************************************************
// Packet-Handler: berechnet bei jeder Aenderung den kompletten Block neu
// *******************************************************************************
AAX_Result SFDSP_Parameters::UpdatePacket_Coefs(AAX_CPacket& ioPacket)
{
	sf::Params p;
	FillParams(p);
	sf::computeCoeffs(p, ioPacket.GetPtr<SFCoeffs>());
	return AAX_SUCCESS;
}
