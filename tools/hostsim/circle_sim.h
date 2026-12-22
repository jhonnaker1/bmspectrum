/*
 * circle_sim.h - the parts of Circle that the web UI (src/webui/) uses, on a
 * PC, so that the simulator can run the web server that the Pi runs. The
 * Makefile makes a <circle/...> header for each that includes this one.
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#ifndef CIRCLE_SIM_H
#define CIRCLE_SIM_H

#include <stddef.h>
#include <stdint.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef bool boolean;
#define TRUE true
#define FALSE false

#define CLOCKHZ 1000000
#define FRAME_BUFFER_SIZE 1600   /* netdevice.h's */
#define SIM_DONTWAIT 0x40
#ifndef CIRCLE_SIM_SOCKETS   /* webui_sim.cpp has the PC's own */
#define MSG_DONTWAIT SIM_DONTWAIT
#define IPPROTO_TCP 6
#endif

class CString {
public:
	operator const char *() const { return m_text; }
	char m_text[64] = "";
};

class CIPAddress {
public:
	void Set(const CIPAddress &other) { m_ip = other.m_ip; }
	void Format(CString *out) const;
	u32 m_ip = 0;   /* in network order */
};

class CTimer {
public:
	static CTimer *Get();
	static u64 GetClockTicks64();
	unsigned GetUptime() const;
};

enum TLogSeverity { LogPanic, LogError, LogWarning, LogNotice, LogDebug };
class CLogger {
public:
	static CLogger *Get();
	void Write(const char *source, TLogSeverity severity, const char *format, ...)
		__attribute__((format(printf, 4, 5)));
};

/* Circle's tasks take turns, and switch only where they yield. Here each is
   a thread, and the one that holds a lock is the one that runs. */
class CScheduler {
public:
	static CScheduler *Get();
	void Yield();
	void MsSleep(unsigned ms);
	void Sleep(unsigned seconds) { MsSleep(seconds * 1000); }
};

class CTask {
public:
	explicit CTask(unsigned stack_size);
	virtual ~CTask() {}
	virtual void Run() = 0;
	void SetName(const char *) {}
};

class CNetSubSystem {
public:
	boolean IsRunning() const { return TRUE; }
};

class CSocket {
public:
	CSocket(CNetSubSystem *, int) {}
	explicit CSocket(int fd) : m_fd(fd) {}
	~CSocket();
	int Bind(u16 port);
	int Listen(unsigned backlog);
	CSocket *Accept(CIPAddress *ip, u16 *port);
	/* As Circle's: 0 when nothing has arrived, below 0 once it is closed. */
	int Receive(void *buffer, unsigned length, int flags);
	int Send(const void *buffer, unsigned length, int flags);
private:
	int m_fd = -1;
};

class CMachineInfo {
public:
	static CMachineInfo *Get();
	const char *GetMachineName() const { return "Simulator"; }
};

/* No firmware to ask: every question fails, as in QEMU. */
#define TEMPERATURE_ID 0
#define PROPTAG_GET_TEMPERATURE 0
#define PROPTAG_GET_THROTTLED 0
struct TPropertyTagTemperature { u32 nTemperatureId, nValue; };
struct TPropertyTagSimple { u32 nValue; };
class CBcmPropertyTags {
public:
	boolean GetTag(u32, void *, unsigned, unsigned = 0) { return FALSE; }
};

#endif
