#include "stdafx.h"
#pragma hdrstop

using namespace std;

XRCORE_API smem_container* g_pSharedMemoryContainer = NULL;

smem_value* smem_container::dock(u32 dwCRC, u32 dwLength, void* ptr)
{
	VERIFY(dwCRC && dwLength && ptr);

	const u64 key = (u64(dwCRC) << 32) | u64(dwLength);

	// Already docked? One bucket probe instead of a binary search over every block plus a memcmp chain.
	cs.Enter();
	{
		auto range = index.equal_range(key);
		for (auto it = range.first; it != range.second; ++it)
			if (0 == memcmp(it->second->value, ptr, dwLength))
			{
				smem_value* found = it->second;
				cs.Leave();
				return found;
			}
	}
	cs.Leave();

	// Not docked yet: copy outside the lock, so decoding threads do not serialise on the copy
	// (skeleton vertex streams alone are ~100 KB each).
	smem_value* fresh = (smem_value*)Memory.mem_alloc(4 * sizeof(u32) + dwLength
#ifdef DEBUG_MEMORY_NAME
                                                        ,
                                                       "storage: smem"
#endif // DEBUG_MEMORY_NAME
	);
	fresh->dwReference.store(0, std::memory_order_relaxed);
	fresh->dwCRC = dwCRC;
	fresh->dwLength = dwLength;
	CopyMemory(fresh->value, ptr, dwLength);

	cs.Enter();
	{
		// the same block may have been docked by another thread while we were copying
		auto range = index.equal_range(key);
		for (auto it = range.first; it != range.second; ++it)
			if (0 == memcmp(it->second->value, ptr, dwLength))
			{
				smem_value* found = it->second;
				cs.Leave();
				xr_free(fresh);
				return found;
			}
		if (container.empty())
			container.reserve(1 << 16);
		container.push_back(fresh);
		index.emplace(key, fresh);
	}
	cs.Leave();

	return fresh;
}

void smem_container::clean()
{
	cs.Enter();
	u32 alive = 0;
	const u32 total = u32(container.size());
	for (u32 i = 0; i < total; ++i)
	{
		smem_value* v = container[i];
		if (0 == v->dwReference.load(std::memory_order_relaxed))
			xr_free(v);
		else
			container[alive++] = v;
	}
	container.resize(alive);

	index.clear();
	for (smem_value* v : container)
		index.emplace((u64(v->dwCRC) << 32) | u64(v->dwLength), v);
	cs.Leave();
}

void smem_container::dump()
{
	cs.Enter();
	cdb::iterator it = container.begin();
	cdb::iterator end = container.end();
	FILE* F = fopen("x:\\$smem_dump$.txt", "w");
	for (; it != end; it++)
		fprintf(F, "%4u : crc[%6x], %u bytes\n", (*it)->dwReference.load(std::memory_order_relaxed), (*it)->dwCRC, (*it)->dwLength);
	fclose(F);
	cs.Leave();
}

u32 smem_container::stat_economy()
{
	cs.Enter();
	cdb::iterator it = container.begin();
	cdb::iterator end = container.end();
	s64 counter = 0;
	counter -= sizeof(*this);
	counter -= sizeof(cdb::allocator_type);
	const int node_size = 20;
	for (; it != end; it++)
	{
		counter -= 16;
		counter -= node_size;
		counter += s64((s64((*it)->dwReference.load(std::memory_order_relaxed)) - 1) * s64((*it)->dwLength));
	}
	cs.Leave();

	return u32(s64(counter) / s64(1024));
}

smem_container::~smem_container()
{
	clean();
}
