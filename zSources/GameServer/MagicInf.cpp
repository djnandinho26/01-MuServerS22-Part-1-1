//////////////////////////////////////////////////////////////////////
// MagicInf.cpp
#include "stdafx.h"
#include "MagicInf.h"
#include "TLog.h"
#include "GameMain.h"
#include "MasterLevelSkillTreeSystem.h"
// GS-N 0.99.60T 0x0046DE00
//	GS-N	1.00.18	JPN	0x00484870	-	Completed

CMagicInf DefMagicInf[MAX_SKILL-1];



CMagicInf::CMagicInf()
{
	this->Clear();
}



CMagicInf::~CMagicInf()
{
	this->m_DamageMin  = 0;
	this->m_DamageMax  = 0;
}



void CMagicInf::Clear()
{
	this->m_Skill  = -1;
	this->m_Level  = 0;
	this->m_Pass = 0;
	this->m_i4thGroup = -1;
	this->m_i4thLink = -1;
	this->m_btFlag = 0;
}



BOOL CMagicInf::IsMagic()
{
	if ( this->m_Skill == -1 )
	{
		return false;
	}
	return true;
}



// S22 IGC.GameServer_R_dump.exe sub_140506A40, called by sub_14068ED70. Complete Crusader bead mappings; other SDK mappings are preserved.
int GetSkillNumberInex(int type, int Index, int level)
{
	int skillnumber = -1;

	if (type == 15)
	{
		if (Index >= 0 && Index < 16)
		{
			skillnumber = Index + 1;
		}
		else if (Index == 16)
		{
			skillnumber = 38;
		}
		else if (Index == 17)
		{
			skillnumber = 39;
		}
		else if (Index == 18)
		{
			skillnumber = 40;
		}
		else if (Index == 19)
		{
			skillnumber = AT_SKILL_CHAIN_LIGHTING;
		}
		else if (Index == 20)
		{
			skillnumber = AT_SKILL_DRAIN_LIFE;
		}
		else if (Index == 21)
		{
			skillnumber = AT_SKILL_LIGHTING_SHOCK;
		}
		else if (Index == 22)
		{
			skillnumber = AT_SKILL_DAMAGE_REFLECT;
		}
		else if (Index == 23)
		{
			skillnumber = AT_SKILL_SWORD_POWER;
		}
		else if (Index == 24)
		{
			skillnumber = AT_SKILL_SLEEP;
		}
		else if (Index == 26)
		{
			skillnumber = AT_SKILL_WEAKNESS;
		}
		else if (Index == 27)
		{
			skillnumber = AT_SKILL_INNOVATION;
		}
		else if (Index == 28)
		{
			skillnumber = AT_SKILL_MAGIC_CIRCLE;
		}
		else if (Index == 29)
		{
			skillnumber = AT_SKILL_GIGANTIC_STORM;
		}
		else if (Index == 30)
		{
			skillnumber = AT_SKILL_CHAIN_DRIVE;
		}
		else if (Index == 31)
		{
			skillnumber = AT_SKILL_DARK_SIDE;
		}
		else if (Index == 32)
		{
			skillnumber = AT_SKILL_DRAGON_ROAR;
		}
		else if (Index == 33)
		{
			skillnumber = AT_SKILL_DRAGON_SLASH;
		}
		else if (Index == 34)
		{
			skillnumber = AT_SKILL_REDARMOR_IGNORE;
		}
		else if (Index == 35)
		{
			skillnumber = AT_SKILL_FITNESS;
		}
		else if (Index == 36)
		{
			skillnumber = AT_SKILL_DSRINCREASE;
		}
		else if (Index == 37) { skillnumber = 283; }
		else if (Index == 38) { skillnumber = 284; }
		else if (Index == 39) { skillnumber = 285; }
		else if (Index == 40) { skillnumber = 286; }
		else if (Index == 41) { skillnumber = 287; }
		else if (Index == 42) { skillnumber = 223; }
		else if (Index == 43) { skillnumber = 224; }
		else if (Index == 44) { skillnumber = 225; }
		else if (Index == 45) { skillnumber = 288; }
		else if (Index == 46) { skillnumber = 289; }
		else if (Index == 47) { skillnumber = 241; }
		else if (Index == 48) { skillnumber = 242; }
		else if (Index == 49) { skillnumber = 243; }
		else if (Index == 50) { skillnumber = 244; }
		else if (Index == 51) { skillnumber = 245; }
		else if (Index == 52) { skillnumber = 246; }
		else if (Index == 53) { skillnumber = 247; }
		else if (Index == 54) { skillnumber = 2007; }
		else if (Index == 55) { skillnumber = 2009; }
		else if (Index == 56) { skillnumber = 2010; }
		else if (Index == 57) { skillnumber = 2008; }
		else if (Index == 58) { skillnumber = 2011; }
		else if (Index == 59) { skillnumber = 2021; }
		else if (Index == 63) { skillnumber = 2090; }
		else if (Index == 64) { skillnumber = 2091; }
		else if (Index == 65) { skillnumber = 2092; }
		else if (Index == 66) { skillnumber = 2093; }
		else if (Index == 67) { skillnumber = 2095; }
		else if (Index == 68) { skillnumber = 2097; }
		else if (Index == 69) { skillnumber = 2100; }
		else if (Index == 70) { skillnumber = 2101; }
		else if (Index == 71) { skillnumber = 2102; }
		else if (Index == 72)
		{
			skillnumber = AT_SKILL_HOLY_SWEEP;
		}
		else if (Index == 73)
		{
			skillnumber = AT_SKILL_DIVINE_FALL;
		}
		else if (Index == 74)
		{
			skillnumber = AT_SKILL_SACRED_IMPACT;
		}
		else if (Index == 77)
		{
			skillnumber = AT_SKILL_LUGARD_PROTECTION;
		}
	}

	else if (type == 12)
	{
		switch (Index)
		{
		case 7:
			skillnumber = 41;
			break;
		case 8:
			skillnumber = 26;
			break;
		case 9:
			skillnumber = 27;
			break;
		case 10:
			skillnumber = 28;
			break;
		case 12:
			skillnumber = 42;
			break;
		case 13:
			skillnumber = 47;
			break;
		case 14:
			skillnumber = 48;
			break;
		case 19:
			skillnumber = 43;
			break;
		case 17:
			skillnumber = 52;
			break;
		case 18:
			skillnumber = 51;
			break;
		case 16:
			skillnumber = 55;
			break;
		case 21:
			skillnumber = 61;
			break;
		case 22:
			skillnumber = 63;
			break;
		case 23:
			skillnumber = 64;
			break;
		case 24:
			skillnumber = 65;
			break;
		case 11:
			skillnumber = level + 30;
			break;
		case 35:
			skillnumber = 78;
			break;
		case 44:
			skillnumber = 232;
			break;
		case 45:
			skillnumber = 235;
			break;
		case 46:
			skillnumber = 234;
			break;
		case 47:
			skillnumber = 236;
			break;
		case 48:
			skillnumber = 238;
			break;
		case 271:
			skillnumber = 271;
			break;
		case 272:
			skillnumber = 273;
			break;
		case 273:
			skillnumber = 274;
			break;
		case 274:
			skillnumber = 276;
			break;
		case 275:
			skillnumber = 277;
			break;
		case 276:
			skillnumber = 278;
			break;
		case 277:
			skillnumber = 279;
			break;
		case 87: skillnumber = 2032; break;
		case 88: skillnumber = 2031; break;
		case 89: skillnumber = 2028; break;
		case 90: skillnumber = 2029; break;
		case 91: skillnumber = 2030; break;
		case 95: skillnumber = 2036; break;
		case 98: skillnumber = 2085; break;
		case 162: skillnumber = 2012; break;
		case 163: skillnumber = 2013; break;
		case 164: skillnumber = 2014; break;
		case 165: skillnumber = 2015; break;
		case 166: skillnumber = 2016; break;
		case 167: skillnumber = 2023; break;
		case 168: skillnumber = 2024; break;
		case 169: skillnumber = 2025; break;
		case 170: skillnumber = 2026; break;
		case 171: skillnumber = 2027; break;
		case 289: skillnumber = 723; break;
		case 290: skillnumber = 724; break;
		case 291: skillnumber = 725; break;
		case 292: skillnumber = 726; break;
		case 293: skillnumber = 727; break;
		case 295: skillnumber = 729; break;
		case 296: skillnumber = 730; break;
		case 297: skillnumber = 731; break;
		case 298: skillnumber = 732; break;
		case 299: skillnumber = 733; break;
		case 300: skillnumber = 734; break;
		case 303: skillnumber = 737; break;
		case 305: skillnumber = 739; break;
		case 413: skillnumber = 282; break;
		case 476: skillnumber = 292; break;
		case 477: skillnumber = 293; break;
		case 478: skillnumber = 295; break;
		case 479: skillnumber = 294; break;
		case 482: skillnumber = 297; break;
		case 485: skillnumber = 1500; break;
		case 486: skillnumber = 1501; break;
		case 487: skillnumber = 1502; break;
		case 488: skillnumber = 1503; break;
		case 491: skillnumber = 2001; break;
		case 492: skillnumber = 2002; break;
		case 493: skillnumber = 2003; break;
		case 494: skillnumber = 2004; break;
		case 495: skillnumber = 2005; break;
		case 498: skillnumber = 2006; break;
		}
	}

	return skillnumber;
}



int CMagicInf::Set(BYTE aType, WORD aIndex, BYTE aLevel)
{
	if ( this->m_Skill != -1 )
	{
		g_Log.Add("No space to add %s %d", __FILE__, __LINE__);
		return -1;
	}

	this->m_Level = aLevel;
	this->m_Skill = GetSkillNumberInex(aType, aIndex, aLevel);
	
	if ( this->m_Skill < 0 )
	{
		this->m_Skill = 1;
	}

	int damage = MagicDamageC.SkillGet(this->m_Skill);
	this->m_DamageMin = damage;
	this->m_DamageMax = damage + damage/2;

	return this->m_Skill;
}



int CMagicInf::GetDamage()
{
	int damage = 0;

	if ( this->m_Skill == -1 )
	{
		g_Log.Add("Damage value doesn't exist (%s %d)", __FILE__, __LINE__);
		return 0;
	}

	int subd = this->m_DamageMax - this->m_DamageMin;

	__try
	{
		damage = this->m_DamageMin + (rand() % 1);
	}
	__except(subd=1,1)
	{
		g_Log.Add("error2 : %s %d", __FILE__, __LINE__);
	}

	return damage;
}




int CMagicInf::Set(int aSkill, BYTE aLevel)
{
	if ( this->m_Skill != -1 )
	{
		return -1;
	}

	this->m_Skill = aSkill;
	this->m_Level = aLevel;
	int damage;

	if ( g_MasterLevelSkillTreeSystem.CheckMasterLevelSkill(aSkill) == true )
	{
		if ( MagicDamageC.GetSkillUseType(aSkill) == 4 )
		{
			int nBrandOfSkill = MagicDamageC.GetNormalBrandOfSkill(aSkill);

			if ( nBrandOfSkill <= 0 || nBrandOfSkill == aSkill )
			{
				float fValue = g_MasterLevelSkillTreeSystem.GetMasterSkillValue(MagicDamageC.SkillGet(this->m_Skill), this->m_Level);

				if ( fValue == 0.0 )
				{
					damage = 1;
				}

				else
				{
					damage = fValue;
				}
			}

			else if ( g_MasterLevelSkillTreeSystem.CheckMasterLevelSkill(nBrandOfSkill) == true ) 
			{
				float fValue = g_MasterLevelSkillTreeSystem.GetMasterSkillValue(MagicDamageC.SkillGet(nBrandOfSkill), 10);

				if ( fValue == 0.0 )
				{
					damage = 1;
				}

				else
				{
					damage = fValue;
				}
			}

			else
			{
				damage = MagicDamageC.SkillGet(nBrandOfSkill);
			}
		}

		else
		{
			float fValue = g_MasterLevelSkillTreeSystem.GetMasterSkillValue(MagicDamageC.SkillGet(this->m_Skill), this->m_Level);

			if ( fValue == 0.0 )
			{
				damage = 1;
			}

			else
			{
				damage = fValue;
			}
		}
	}

	else
	{
		damage = MagicDamageC.SkillGet(this->m_Skill);
	}

	this->m_DamageMin = damage;
	this->m_DamageMax = damage + damage/2;

	return this->m_Skill;
}

int CMagicInf::UpdateMasterSkill(int iSkill, BYTE btLevel)
{
	if ( this->m_Skill == -1 )
	{
		g_Log.Add("[MasterSkill] [ERROR!!] Fail - Update Master Skill:%d, Level:%d", iSkill, btLevel);
		return -1;
	}

	this->m_Skill = iSkill;
	this->m_Level = btLevel;

	int damage;

	if ( MagicDamageC.GetSkillUseType(this->m_Skill) == 4 )
	{
		int nBrandOfSkill = MagicDamageC.GetNormalBrandOfSkill(this->m_Skill);

		if ( nBrandOfSkill <= 0 || nBrandOfSkill == this->m_Skill )
		{
			float fValue = g_MasterLevelSkillTreeSystem.GetMasterSkillValue(MagicDamageC.SkillGet(this->m_Skill), this->m_Level);

			if ( fValue == 0.0 )
			{
				damage = 1;
			}

			else
			{
				damage = fValue;
			}
		}

		else if ( g_MasterLevelSkillTreeSystem.CheckMasterLevelSkill(nBrandOfSkill) == true ) 
		{
			float fValue = g_MasterLevelSkillTreeSystem.GetMasterSkillValue(MagicDamageC.SkillGet(nBrandOfSkill), 10);

			if ( fValue == 0.0 )
			{
				damage = 1;
			}

			else
			{
				damage = fValue;
			}
		}

		else
		{
			damage = MagicDamageC.SkillGet(nBrandOfSkill);
		}
	}

	else
	{
		float fValue = g_MasterLevelSkillTreeSystem.GetMasterSkillValue(MagicDamageC.SkillGet(this->m_Skill), this->m_Level);

		if ( fValue == 0.0 )
		{
			damage = 1;
		}

		else
		{
			damage = fValue;
		}
	}

	this->m_DamageMin = damage;
	this->m_DamageMax = damage + damage/2;

	return this->m_Skill;
}

void MagicByteConvert(unsigned char* buf, CMagicInf* const Magici, int maxmagic)
{
	for (int index = 0; index < maxmagic; index++, buf += MAX_MAGIC_INFO)
	{
		buf[DBM_SKILL_H] = HIBYTE(Magici[index].m_Skill);
		buf[DBM_SKILL_L] = LOBYTE(Magici[index].m_Skill);
		buf[DBM_LEVEL] = Magici[index].m_Level;
		buf[DBM_4TH_GROUP] = Magici[index].m_i4thGroup;
		buf[DBM_4TH_LINK] = Magici[index].m_i4thLink;
	}
}





//////////////////////////////////////////////////////////////////////
// iDev.Games - MuOnline S9EP2 IGC9.5 - TRONG.WIN - DAO VAN TRONG     
//////////////////////////////////////////////////////////////////////

