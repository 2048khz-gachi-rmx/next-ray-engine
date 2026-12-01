////////////////////////////////////////////////////////////////////////////
//	Module 		: patrol_path_storage.cpp
//	Created 	: 15.06.2004
//  Modified 	: 15.06.2004
//	Author		: Dmitriy Iassenev
//	Description : Patrol path storage
////////////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "patrol_path_storage.h"
#include "patrol_path.h"
#include "patrol_point.h"
#include "levelgamedef.h"

CPatrolPathStorage::~CPatrolPathStorage()
{
	delete_data(m_registry);
}

void CPatrolPathStorage::load_raw(const CLevelGraph* level_graph, const CGameLevelCrossTable* cross, const CGameGraph* game_graph, IReader& stream)
{
	IReader* chunk = stream.open_chunk(WAY_PATROLPATH_CHUNK);

	if (!chunk)
		return;

	u32 chunk_iterator;
	for (IReader* sub_chunk = chunk->open_chunk_iterator(chunk_iterator); sub_chunk; sub_chunk = chunk->open_chunk_iterator(chunk_iterator, sub_chunk))
	{
		R_ASSERT(sub_chunk->find_chunk(WAYOBJECT_CHUNK_VERSION));
		R_ASSERT(sub_chunk->r_u16() == WAYOBJECT_VERSION);
		R_ASSERT(sub_chunk->find_chunk(WAYOBJECT_CHUNK_NAME));

		shared_str patrol_name;
		sub_chunk->r_stringZ(patrol_name);
		const_iterator I = m_registry.find(patrol_name);
		VERIFY3(I == m_registry.end(), "Duplicated patrol path found", *patrol_name);
		m_registry.insert(
			std::make_pair(
				patrol_name,
				&xr_new<CPatrolPath>(patrol_name)->load_raw(level_graph, cross, game_graph, *sub_chunk)
			)
		);
	}

	chunk->close();
}

void CPatrolPathStorage::load(IReader& stream)
{
	IReader* chunk;

	chunk = stream.open_chunk(0);
	u32 size = chunk->r_u32();
	chunk->close();

	m_registry.clear();

	PATROL_REGISTRY::value_type pair;

	chunk = stream.open_chunk(1);
	Msg("* %u patrol paths in the spawn", size);
	// The registry is a sorted vector, so inserting 16,026 paths one by one is a lower_bound over up to 16k keys plus
	// a memmove of the tail (128 KB on average) per insertion: ~110 ms of a load. Append them all and sort once
	xr_vector<PATROL_REGISTRY::value_type> paths;
	paths.reserve(size);
	for (u32 i = 0; i < size; ++i)
	{
		IReader* chunk1;
		chunk1 = chunk->open_chunk(i);

		IReader* chunk2;
		chunk2 = chunk1->open_chunk(0);
		load_data(pair.first, *chunk2);
		chunk2->close();

		chunk2 = chunk1->open_chunk(1);
		load_data(pair.second, *chunk2);
		chunk2->close();

		chunk1->close();

#ifdef DEBUG
		pair.second->name(pair.first);
#endif

		paths.push_back(pair);
	}

	chunk->close();
	m_registry.insert(paths.begin(), paths.end());
#ifdef DEBUG
	// The one-by-one insert used to catch a duplicated name; the bulk one does not, so check the sorted result
	for (const_iterator I = m_registry.begin(), E = m_registry.end(); I != E; ++I)
	{
		const_iterator J = I;
		++J;
		if (J != E)
			VERIFY3(xr_strcmp((*I).first.c_str(), (*J).first.c_str()) < 0, "Duplicated patrol path found ", *(*J).first);
	}
#endif
}

void CPatrolPathStorage::load_from_config()
{
	// Open patrol_paths.ltx
	string_path fname;
	FS.update_path(fname, "$game_config$", "patrol_paths.ltx");
	CInifile* ini_paths = xr_new<CInifile>(fname, TRUE);

	Msg("[PP] %s initialized", fname);

	// Iterate sections. Each section is a unique patrol path
	CInifile::Root& paths = ini_paths->sections();
	for (CInifile::Root::iterator i = paths.begin(), ie = paths.end(); i != ie; ++i)
	{
		// Get patrol path name
		LPCSTR patrol_name = (*i).Name.c_str();

		Msg("[PP] Reading section %s", patrol_name);

		// Assert unique
		const_iterator exists = m_registry.find(patrol_name);
		R_ASSERT3(exists == m_registry.end(), "Duplicated patrol path found", patrol_name);

		// Build CPatrolPath object
		CPatrolPath* patrol_path = &xr_new<CPatrolPath>(patrol_name)->load_from_config(ini_paths, patrol_name);

		// Insert in registry
		PATROL_REGISTRY::value_type pair = std::make_pair(patrol_name, patrol_path);
		m_registry.insert(pair);
	}

	Msg("[PP] Done reading patrol paths from configs");

	xr_delete(ini_paths);
}

void CPatrolPathStorage::save(IWriter& stream)
{
	stream.open_chunk(0);
	stream.w_u32(m_registry.size());
	stream.close_chunk();

	stream.open_chunk(1);

	PATROL_REGISTRY::iterator I = m_registry.begin();
	PATROL_REGISTRY::iterator E = m_registry.end();
	for (int i = 0; I != E; ++I, ++i)
	{
		stream.open_chunk(i);

		stream.open_chunk(0);
		save_data((*I).first, stream);
		stream.close_chunk();

		stream.open_chunk(1);
		save_data((*I).second, stream);
		stream.close_chunk();

		stream.close_chunk();
	}

	stream.close_chunk();
}

void CPatrolPathStorage::remove_path(shared_str patrol_name)
{
	m_registry.erase(patrol_name);
}

void CPatrolPathStorage::add_path(shared_str patrol_name, CPatrolPath *path)
{
	remove_path(patrol_name);
	m_registry.insert(std::make_pair(patrol_name, path));
}
