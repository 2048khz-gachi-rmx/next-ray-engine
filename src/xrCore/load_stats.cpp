#include "stdafx.h"
#include "load_stats.h"

namespace load_stats
{
u64 sect_finds = 0;
u64 sect_index_builds = 0;
u64 line_finds = 0;
u64 line_index_builds = 0;
u64 ini_ctors = 0;

u64 model_creates = 0;
u64 model_pool_hits = 0;
u64 model_loads = 0;
u64 model_dups = 0;

u64 model_load_us = 0;
u64 model_load_us_main = 0;
u64 model_loads_main = 0;
u64 model_loads_main_cov = 0;

u64 alife_onreg = 0;
u64 alife_walk_us = 0;
u64 alife_level_us = 0;
u64 alife_cleared = 0;

u64 mark_us_main = 0, mark_loads_main = 0;
u64 mark_load_us = 0, mark_loads = 0;

void mark()
{
	mark_us_main = model_load_us_main;
	mark_loads_main = model_loads_main;
	mark_load_us = model_load_us;
	mark_loads = model_loads;
}

void reset()
{
	sect_finds = sect_index_builds = line_finds = line_index_builds = ini_ctors = 0;
	model_creates = model_pool_hits = model_loads = model_dups = 0;
	model_load_us = model_load_us_main = model_loads_main = model_loads_main_cov = 0;
	alife_onreg = alife_walk_us = alife_level_us = alife_cleared = 0;
	mark();
}

void dump(LPCSTR where)
{
	Msg("* [load stats] %s", where);
	Msg("* [load stats] ini: %llu section finds, %llu section index builds, %llu line finds, %llu line index builds, %llu spawn inis",
	    sect_finds, sect_index_builds, line_finds, line_index_builds, ini_ctors);
	Msg("* [load stats] models: %llu creates, %llu from pool, %llu loads (decode) in %llu ms, %llu duplicates",
	    model_creates, model_pool_hits, model_loads, model_load_us / 1000, model_dups);
	Msg("* [load stats] models on the main thread: %llu loads in %llu ms, %llu of them the pre-pass did not know",
	    model_loads_main, model_load_us_main / 1000, model_loads_main - model_loads_main_cov);
	Msg("* [load stats] since the mark: %llu loads in %llu ms (%llu of them on the main thread, %llu ms)",
	    model_loads - mark_loads, (model_load_us - mark_load_us) / 1000, model_loads_main - mark_loads_main,
	    (model_load_us_main - mark_us_main) / 1000);
	if (alife_onreg)
		Msg("* [load stats] alife: %llu on_register, parent walk %llu ms, level check %llu ms, %llu cleared client data",
		    alife_onreg, alife_walk_us / 1000, alife_level_us / 1000, alife_cleared);
}
} // namespace load_stats
