#include "audience_driver.h"
#include "audience_envelope_v1.hpp"
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace {
struct AudienceCache {
	std::mutex lifetime;
	std::mutex cache;
	std::condition_variable wake;
	std::thread worker;
	unsigned users = 0;
	bool stopping = false;
	synapse::AudienceEnvelopeV1 snapshot{};

	void run()
	{
		std::unique_lock<std::mutex> lock(cache);
		while (!stopping) {
			lock.unlock();
			synapse::AudienceEnvelopeV1 frame{};
			const bool ok = synapse::read_audience_v1(frame);
			lock.lock();
			if (stopping)
				break;
			snapshot = ok ? frame : synapse::AudienceEnvelopeV1{};
			wake.wait_for(lock, std::chrono::milliseconds(100), [this] { return stopping; });
		}
	}
};
AudienceCache state;
} // namespace

extern "C" bool hs_audience_acquire(void)
{
	std::lock_guard<std::mutex> lifetime(state.lifetime);
	if (state.users) {
		++state.users;
		return true;
	}
	{
		std::lock_guard<std::mutex> lock(state.cache);
		state.stopping = false;
		state.snapshot = {};
	}
	try {
		state.worker = std::thread([] { state.run(); });
	} catch (...) {
		return false;
	}
	state.users = 1;
	return true;
}

extern "C" void hs_audience_release(void)
{
	std::lock_guard<std::mutex> lifetime(state.lifetime);
	if (!state.users || --state.users)
		return;
	{
		std::lock_guard<std::mutex> lock(state.cache);
		state.stopping = true;
		state.snapshot = {};
	}
	state.wake.notify_all();
	if (state.worker.joinable())
		state.worker.join();
}

extern "C" bool hs_audience_sample(float *level)
{
	if (!level)
		return false;
	*level = 0.f;
	std::unique_lock<std::mutex> lock(state.cache, std::try_to_lock);
	if (!lock || state.stopping || !synapse::valid_audience_v1(state.snapshot, os_gettime_ns()))
		return false;
	*level = state.snapshot.level;
	return true;
}
