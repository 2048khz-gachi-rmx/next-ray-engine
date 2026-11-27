#include "stdafx.h"
#include "igame_level.h"
#include "IGame_Persistent.h"
#include "igame_objectpool.h"
#include "xr_object.h"

IGame_ObjectPool::IGame_ObjectPool(void)
{
}

IGame_ObjectPool::~IGame_ObjectPool(void)
{
	R_ASSERT(m_PrefetchObjects.empty());
}

void IGame_ObjectPool::prefetch()
{
	R_ASSERT(m_PrefetchObjects.empty());

	int p_count = 0;
	::Render->model_Logging(FALSE);

	string256 section;
	// prefetch objects
	strconcat(sizeof(section), section, "prefetch_objects_", g_pGamePersistent->m_game_params.m_game_type);
	CInifile::Sect const& sect = pSettings->r_section(section);
	for (CInifile::SectCIt I = sect.Data.begin(); I != sect.Data.end(); I++)
	{
		const CInifile::Item& item = *I;
		CLASS_ID CLS = pSettings->r_clsid(item.first.c_str(), "class");
		p_count++;
		CObject* pObject = (CObject*)NEW_INSTANCE(CLS);
		pObject->Load(item.first.c_str());
		VERIFY2(pObject->cNameSect().c_str(), item.first.c_str());
		m_PrefetchObjects.push_back(pObject);
	}

	// out statistic
	::Render->model_Logging(TRUE);
}

void IGame_ObjectPool::clear()
{
	// Clear POOL
	ObjectVecIt it = m_PrefetchObjects.begin();
	ObjectVecIt itE = m_PrefetchObjects.end();
	for (; it != itE; it++)
		xr_delete(*it);
	m_PrefetchObjects.clear();
}

CObject* IGame_ObjectPool::create(LPCSTR name)
{
	CLASS_ID CLS;
	{
		PROF_EVENT("pool: r_clsid");
		CLS = pSettings->r_clsid(name, "class");
	}
	CObject* O;
	{
		PROF_EVENT("pool: NEW_INSTANCE");
		O = (CObject*)NEW_INSTANCE(CLS);
	}

    if (O)
    {
        O->cNameSect_set(name);
        PROF_EVENT("pool: Load");
        // per-class rows "pool: Load <class>" - which object classes cost the most to construct
        static xr_unordered_flat_map<CLASS_ID, xr_prof::desc*> by_class;
        xr_prof::desc*& d = by_class[CLS];
        if (!d)
        {
            string16 cls;
            CLSID2TEXT(CLS, cls);
            string64 nm;
            xr_sprintf(nm, "pool: Load %s", _Trim(cls));
            d = xr_new<xr_prof::desc>("", xr_strdup(nm));
        }
        xr_prof::scope class_scope(*d);
        O->Load(name);
    }
	
	return O;
}

void IGame_ObjectPool::destroy(CObject* O)
{
	xr_delete(O);
}

/*
void IGame_ObjectPool::prefetch ()
{
R_ASSERT (map_POOL.empty());

size_t mem_0 = Memory.mem_usage();
float p_time = 1000.f*Device.GetTimerGlobal()->GetElapsed_sec();
int p_count = 0;
::Render->model_Logging (FALSE);

string256 section;
// prefetch objects
strconcat (section,"prefetch_objects_",g_pGamePersistent->m_game_params.m_game_type);
CInifile::Sect& sect = pSettings->r_section(section);
for (CInifile::SectIt I=sect.begin(); I!=sect.end(); I++) {
CInifile::Item& item= *I;
CLASS_ID CLS = pSettings->r_clsid(item.first.c_str(),"class");
int count = atoi(item.second.c_str());
count += (count==0)?1:0;
R_ASSERT2 ((count>0) && (count<=128), "Too many objects for prefetching");
p_count += count;
for (int c=0; c<count; c++){
CObject* pObject= (CObject*) NEW_INSTANCE(CLS);
pObject->Load (item.first.c_str());
VERIFY2 (pObject->cNameSect().c_str(),item.first.c_str());
map_POOL.insert (mk_pair(pObject->cNameSect(),pObject));
}
}

// out statistic
::Render->model_Logging (TRUE);
p_time = 1000.f*Device.GetTimerGlobal()->GetElapsed_sec() - p_time;
size_t p_mem = Memory.mem_usage() - mem_0;
if (p_count){
float a_time = float(p_time)/float(p_count);
Msg ("* [Object-prefetch] objects: %d", p_count);
Msg ("* [Object-prefetch] time: %d ms", iFloor(p_time));
Msg ("* [Object-prefetch] memory: %lldKb", p_mem/1024);
Msg ("* [Object-prefetch] average: %2.2f ms, %lld bytes", a_time, p_mem/p_count);
}
}

void IGame_ObjectPool::clear ( )
{
// Clear POOL
for (POOL_IT it=map_POOL.begin(); it!=map_POOL.end(); it++)
xr_delete (it->second);
map_POOL.clear();
}

CObject* IGame_ObjectPool::create ( LPCSTR name )
{
string256 l_name;
POOL_IT it = map_POOL.find (shared_str(strlwr(xr_strcpy(l_name,name))));
if (it!=map_POOL.end())
{
// Instance found
CObject* O = it->second;
map_POOL.erase (it);
return O;
} else {
// Create and load _new instance
// Msg ("! Uncached loading '%s'...",name);
CLASS_ID CLS = pSettings->r_clsid (name,"class");
CObject* O = (CObject*) NEW_INSTANCE (CLS);
O->Load (name);
return O;
}
}

void IGame_ObjectPool::destroy ( CObject* O )
{
map_POOL.insert (mk_pair(O->cNameSect(),O));
}
*/
