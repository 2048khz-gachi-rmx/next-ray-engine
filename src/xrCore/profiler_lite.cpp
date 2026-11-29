#include "stdafx.h"
#include "profiler_lite.h"
#include <algorithm>
#include <intrin.h>
#include <io.h>

namespace xr_prof
{
	std::atomic<bool> g_active{ false };

	namespace
	{
		// The CPU time stamp counter: QueryPerformanceCounter costs far more per call under Wine, and with
		// ~100k scopes a frame that made the measured frame twice as long
		IC u64 ticks() { return __rdtsc(); }

		std::atomic<desc*> s_head{ nullptr };
		thread_local scope* t_current = nullptr;
		thread_local bool t_main = false;

		float s_pending_seconds = 0.f;
		u64 s_start = 0;
		u64 s_end = 0;
		u32 s_frames = 0;
		bool s_totals = false; // start_total_capture: totals, not averages per frame
		xr_string s_what;

		// Chrome trace: one complete event per closed scope, one buffer per thread, merged when the capture ends
		struct trace_ev
		{
			const char* name;
			u64 ts, dur;
			u32 tid;
		};

		struct trace_buf
		{
			xr_vector<trace_ev> v;
			trace_buf* next;
		};

		std::atomic<trace_buf*> s_trace_bufs{ nullptr };
		thread_local trace_buf* t_trace_buf = nullptr;
		std::atomic<bool> s_trace_armed{ false };
		std::atomic<bool> s_trace_on{ false };
		std::atomic<u64> s_trace_count{ 0 };
		std::atomic<u64> s_trace_dropped{ 0 };
		const u64 TRACE_MAX_EVENTS = 1500000; // a load at ~10 fps fits; a runaway capture does not fill the disk
		const unsigned TRACE_MAX_PER_SCOPE = 15000; // a per-object getter called 900k times would

		IC void trace_push(desc& d, u64 ts, u64 dur)
		{
			if (!s_trace_on.load(std::memory_order_relaxed) || d.skip_trace)
				return;
			if (d.traced.fetch_add(1, std::memory_order_relaxed) >= TRACE_MAX_PER_SCOPE)
			{
				s_trace_dropped.fetch_add(1, std::memory_order_relaxed);
				return;
			}
			if (s_trace_count.fetch_add(1, std::memory_order_relaxed) >= TRACE_MAX_EVENTS)
			{
				s_trace_dropped.fetch_add(1, std::memory_order_relaxed);
				return;
			}
			if (!t_trace_buf)
			{
				t_trace_buf = new trace_buf();
				t_trace_buf->next = s_trace_bufs.load(std::memory_order_relaxed);
				while (!s_trace_bufs.compare_exchange_weak(t_trace_buf->next, t_trace_buf, std::memory_order_release,
					std::memory_order_relaxed))
				{
				}
			}
			t_trace_buf->v.push_back(trace_ev{ d.name, ts, dur, GetCurrentThreadId() });
		}

		IC void trace_json_string(FILE* f, const char* s)
		{
			fputc('"', f);
			for (; *s; ++s)
			{
				const unsigned char c = (unsigned char)*s;
				if (c == '"' || c == '\\')
					fputc('\\', f), fputc(c, f);
				else if (c < 0x20)
					fprintf(f, "\\u%04x", c);
				else
					fputc(c, f);
			}
			fputc('"', f);
		}

		void trace_begin()
		{
			for (trace_buf* b = s_trace_bufs.load(); b; b = b->next)
				b->v.clear();
			for (desc* d = s_head.load(); d; d = d->next)
				d->traced = 0;
			s_trace_count = 0;
			s_trace_dropped = 0;
			s_trace_on = true;
		}

		void trace_write()
		{
			if (!FS.path_exist("$logs$"))
				return;
			static int s_index = 0;
			string_path name;
			xr_sprintf(name, "load_trace_%d.json", ++s_index);
			string_path fn;
			FS.update_path(fn, "$logs$", name);
			FILE* f = fopen(fn, "wb");
			if (!f)
			{
				Msg("! [CPU passes] trace: cannot write %s", fn);
				return;
			}

			fputs("{\"displayTimeUnit\":\"ms\",\"traceEvents\":[\n", f);
			fputs("{\"ph\":\"M\",\"name\":\"process_name\",\"pid\":1,\"args\":{\"name\":", f);
			trace_json_string(f, Core.ApplicationName);
			fputs("}}", f);

			const double us = 1000000.0 / double(CPU::clk_per_second);
			u64 count = 0;
			for (trace_buf* b = s_trace_bufs.load(); b; b = b->next)
			{
				for (const trace_ev& e : b->v)
				{
					fputs(",\n{\"name\":", f);
					trace_json_string(f, e.name);
					fprintf(f, ",\"ph\":\"X\",\"ts\":%.1f,\"dur\":%.1f,\"pid\":1,\"tid\":%u}", double(e.ts) * us,
						double(e.dur) * us, e.tid);
					count++;
				}
			}
			fputs("\n]}\n", f);
			const long size = ftell(f);
			fclose(f);

			Msg("* [CPU passes] trace: %s, %llu events, %.1f MB%s", fn, count, double(size) / 1048576.0,
				count >= TRACE_MAX_EVENTS ? ", the event cap was hit (the timeline stops there)" : "");
			if (const u64 dropped = s_trace_dropped.load())
				Msg("* [CPU passes] trace: %llu repeated scopes left out (over %u of the same name)", dropped,
					TRACE_MAX_PER_SCOPE);
			xrLogger::FlushLog();
		}

		struct sum
		{
			xr_string name;
			u64 main_total = 0, main_self = 0, other_total = 0;
			u64 main_calls = 0, other_calls = 0;
		};

		void reset()
		{
			for (desc* d = s_head.load(); d; d = d->next)
			{
				d->main_total = 0;
				d->main_self = 0;
				d->other_total = 0;
				d->main_calls = 0;
				d->other_calls = 0;
			}
		}

		void report(u64 elapsed)
		{
			// Scopes with the same name (several places, inlined copies) are summed
			xr_map<xr_string, sum> by_name;
			for (desc* d = s_head.load(); d; d = d->next)
			{
				if (!d->main_calls && !d->other_calls)
					continue;
				sum& s = by_name[d->name];
				s.name = d->name;
				s.main_total += d->main_total;
				s.main_self += d->main_self;
				s.other_total += d->other_total;
				s.main_calls += d->main_calls;
				s.other_calls += d->other_calls;
			}
			xr_vector<sum> sums;
			for (auto& it : by_name)
				sums.push_back(it.second);

			const u32 frames = s_totals ? 1 : _max(1u, s_frames);
			const double ms = 1000.0 / double(CPU::clk_per_second) / double(frames);
			const double per_frame = 1.0 / double(frames);
			if (s_totals)
				Msg("* [CPU passes] %s: total %.2f s, %u frames; times below are totals (ms), calls are counts",
					s_what.c_str(), double(elapsed) / double(CPU::clk_per_second), s_frames);
			else
				Msg("* [CPU passes] average per frame over %.1f s (%u frames), frame %.2f ms",
					double(elapsed) / double(CPU::clk_per_second), s_frames, double(elapsed) * ms);

			std::sort(sums.begin(), sums.end(), [](const sum& a, const sum& b) { return a.main_self > b.main_self; });
			Msg("*   main thread                                   self ms  incl ms  calls");
			u32 shown = 0;
			for (const sum& s : sums)
			{
				if (!s.main_calls || shown >= 50 || double(s.main_total) * ms < 0.05)
					continue;
				Msg("*     %-42s %8.3f %8.3f %6.1f", s.name.c_str(), double(s.main_self) * ms, double(s.main_total) * ms,
					double(s.main_calls) * per_frame);
				shown++;
			}

			std::sort(sums.begin(), sums.end(), [](const sum& a, const sum& b) { return a.main_total > b.main_total; });
			Msg("*   main thread by inclusive time                 incl ms  calls");
			shown = 0;
			for (const sum& s : sums)
			{
				if (!s.main_calls || shown >= 40 || double(s.main_total) * ms < 0.1)
					continue;
				Msg("*     %-42s %8.3f %6.1f", s.name.c_str(), double(s.main_total) * ms, double(s.main_calls) * per_frame);
				shown++;
			}

			std::sort(sums.begin(), sums.end(), [](const sum& a, const sum& b) { return a.other_total > b.other_total; });
			Msg("*   other threads                                 incl ms  calls");
			shown = 0;
			for (const sum& s : sums)
			{
				if (!s.other_calls || shown >= 50 || double(s.other_total) * ms < 0.05)
					continue;
				Msg("*     %-42s %8.3f %6.1f", s.name.c_str(), double(s.other_total) * ms, double(s.other_calls) * per_frame);
				shown++;
			}
			xrLogger::FlushLog();
		}
	}

	desc::desc(const char* function, const char* event_name) : name(event_name && *event_name ? event_name : function)
	{
		// A load makes ~1.3 M of these and they hold ~2 ms of it: they would fill the trace and hide everything else
		skip_trace = (name[0] == 'x' && 0 == strncmp(name, "xrSRWLock::", 11));
		next = s_head.load();
		while (!s_head.compare_exchange_weak(next, this))
		{
		}
	}

	void scope::begin(desc& ds)
	{
		d = &ds;
		child = 0;
		parent = t_current;
		t_current = this;
		recursive = false;
		for (scope* up = parent; up; up = up->parent)
		{
			if (up->d == d)
			{
				recursive = true;
				break;
			}
		}
		t0 = ticks();
	}

	void scope::end()
	{
		const u64 dt = ticks() - t0;
		trace_push(*d, t0, dt);
		t_current = parent;
		if (parent)
			parent->child += dt;
		if (t_main)
		{
			if (!recursive)
				d->main_total.fetch_add(dt, std::memory_order_relaxed);
			d->main_self.fetch_add(dt > child ? dt - child : 0, std::memory_order_relaxed);
			d->main_calls.fetch_add(1, std::memory_order_relaxed);
		}
		else
		{
			if (!recursive)
				d->other_total.fetch_add(dt, std::memory_order_relaxed);
			d->other_calls.fetch_add(1, std::memory_order_relaxed);
		}
	}

	void frame()
	{
		t_main = true;
		const u64 now = ticks();

		if (g_active.load(std::memory_order_relaxed))
		{
			s_frames++;
			if (now >= s_end)
			{
				g_active = false;
				report(now - s_start);
				if (s_trace_on.exchange(false))
					trace_write();
				s_totals = false;
			}
			return;
		}

		if (s_pending_seconds > 0.f)
		{
			reset();
			s_start = now;
			s_end = now + u64(double(s_pending_seconds) * double(CPU::clk_per_second));
			s_frames = 0;
			s_pending_seconds = 0.f;
			g_active = true;
		}
	}

	void start_total_capture(const char* what)
	{
#if defined(NEXTRAY_GAMING)
		Msg("~ this is a gaming build: profiling is compiled out");
		return;
#else
		if (g_active)
		{
			if (s_trace_armed)
				Msg("! [CPU passes] trace: not started, a capture is already running");
			return;
		}
		if (s_trace_armed.exchange(false))
		{
			Msg("* [CPU passes] tracing %s to logs\\load_trace.json", what);
			trace_begin();
		}
		reset();
		s_what = what;
		s_totals = true;
		s_start = ticks();
		s_end = s_start + u64(180.0 * double(CPU::clk_per_second));
		s_frames = 0;
		s_pending_seconds = 0.f;
		g_active = true;
#endif // NEXTRAY_GAMING
	}

	void stop_capture()
	{
		if (!g_active)
			return;
		g_active = false;
		report(ticks() - s_start);
		if (s_trace_on.exchange(false))
			trace_write();
		s_totals = false;
	}

	void trace_arm()
	{
#if defined(NEXTRAY_GAMING)
		Msg("~ this is a gaming build: profiling is compiled out");
#else
		s_trace_armed = true;
#endif
	}

	bool trace_marker()
	{
#if defined(NEXTRAY_GAMING)
		return false;
#else
		if (!FS.path_exist("$app_data_root$"))
			return false;
		string_path fn;
		FS.update_path(fn, "$app_data_root$", "nextray_trace_load");
		return _access(fn, 0) == 0;
#endif
	}

	bool total_capture_active()
	{
		return g_active && s_totals;
	}

	void start_capture(float seconds)
	{
#if defined(NEXTRAY_GAMING)
		Msg("~ this is a gaming build: profiling is compiled out");
#else
		Msg("* [CPU passes] measuring for %.0f s, keep the view still...", seconds);
		s_pending_seconds = seconds;
#endif
	}
}
