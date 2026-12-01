#pragma once

// Counters for one load, printed by CApplication::LoadEnd.
//
// These are the calls a load makes millions of times (every ini line read, every model create), so they cannot be
// trace scopes: 15 000 per scope is the cap and the trace would be nothing but these. They are plain u64 adds (a
// few cycles, and no lock: only the main thread reads inis, the prefetcher only the model pool, so a torn value is
// the worst case and the numbers are diagnostic anyway). The useful ratios:
//
//  line_finds / spawned objects      - how many ini lookups one object really costs
//  line_index_builds / section_finds - if this is not ~0 the index is being thrown away (the ~30 ns lookup is a
//                                       binary search over the lines instead, or worse, a full rebuild)
//  model_loads vs model_dups         - how much of the spawn burst is real decoding (parallelisable) and how much
//                                       is per-object duplication (not)
namespace load_stats
{
XRCORE_API extern u64 sect_finds;         // CInifile::FindSect
XRCORE_API extern u64 sect_index_builds;  // CInifile::BuildSectIndex
XRCORE_API extern u64 line_finds;         // CInifile::Sect::find_item
XRCORE_API extern u64 line_index_builds;  // CInifile::Sect::BuildLineIndex
XRCORE_API extern u64 ini_ctors;          // CInifile::CInifile(IReader*) - per-object spawn inis

XRCORE_API extern u64 model_creates;      // CModelPool::Create
XRCORE_API extern u64 model_pool_hits;    // ...answered from Pool (a prefetched model, already built)
XRCORE_API extern u64 model_loads;        // CModelPool::Instance_Load (decode: .ogf, geometry, shaders)
XRCORE_API extern u64 model_dups;         // CModelPool::Instance_Duplicate (per-object copy)

// Where the decoding time goes: total, and the part the load's main thread could not hand off
XRCORE_API extern u64 model_load_us;       // total time inside Instance_Load
XRCORE_API extern u64 model_load_us_main;  // ...of which on the main thread
XRCORE_API extern u64 model_loads_main;    // Instance_Load calls made by the main thread
XRCORE_API extern u64 model_loads_main_cov; // ...of those, models the pre-pass had already seen (queued)

// Where the A-Life load's per-object pass goes: CSE_ALifeDynamicObject::on_register runs for every saved object
// (~41k of them on a GAMMA save), and its own cost is the parent walk plus the level-registry check that follows
XRCORE_API extern u64 alife_onreg;      // on_register calls
XRCORE_API extern u64 alife_walk_us;    // ...walking ID_Parent up to the root object
XRCORE_API extern u64 alife_level_us;   // ...checking that root against the current level's registry
XRCORE_API extern u64 alife_cleared;    // ...of those, client data cleared (root is on another level)

XRCORE_API void reset();

// The counters are cumulative from LoadBegin. mark() remembers where they stood, so dump() can also report what
// happened since: that is how the spawn batch's share of the load is measured on its own.
XRCORE_API void mark();
XRCORE_API void dump(LPCSTR where);
} // namespace load_stats
