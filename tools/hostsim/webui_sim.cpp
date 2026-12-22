/*
 * webui_sim.cpp - runs the web UI's server (src/webui/) in the simulator:
 * Circle's classes (circle_sim.h) with the PC's sockets and threads.
 *
 * This file is part of BMSpectrum, a bare metal ZX Spectrum emulator for the
 * Raspberry Pi. See LICENSE for licensing details.
 */

#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define CIRCLE_SIM_SOCKETS
#include "circle_sim.h"
#include "webui_sim.h"
#include "../../src/webui/webui.h"

static pthread_mutex_t turn = PTHREAD_MUTEX_INITIALIZER;
static int started;
static int web_port;

/* ---- For src/webui/, as src/network.cpp has them ---- */

extern "C" int circle_get_network_status(void) { return 3; }

extern "C" int circle_get_network_ip_address(char *address, unsigned int size)
{
	snprintf(address, size, "127.0.0.1");
	return 1;
}

extern "C" const char *circle_get_disk_volume(void) { return "SD"; }

/* ---- Circle's classes ---- */

void CIPAddress::Format(CString *out) const
{
	struct in_addr a;
	a.s_addr = m_ip;
	inet_ntop(AF_INET, &a, out->m_text, sizeof out->m_text);
}

CTimer *CTimer::Get() { static CTimer timer; return &timer; }

u64 CTimer::GetClockTicks64()
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (u64) t.tv_sec * CLOCKHZ + t.tv_nsec / 1000;
}

unsigned CTimer::GetUptime() const
{
	static const u64 start = GetClockTicks64();
	return (unsigned) ((GetClockTicks64() - start) / CLOCKHZ);
}

CLogger *CLogger::Get() { static CLogger logger; return &logger; }

void CLogger::Write(const char *source, TLogSeverity, const char *format, ...)
{
	char line[512];
	va_list args;
	va_start(args, format);
	vsnprintf(line, sizeof line, format, args);
	va_end(args);
	fprintf(stderr, "[%s] %s\n", source, line);
}

CScheduler *CScheduler::Get() { static CScheduler scheduler; return &scheduler; }

static void let_others_run(unsigned us)
{
	pthread_mutex_unlock(&turn);
	usleep(us);
	pthread_mutex_lock(&turn);
}

void CScheduler::Yield() { let_others_run(20); }
void CScheduler::MsSleep(unsigned ms) { let_others_run(ms * 1000); }

static void *task_thread(void *task)
{
	pthread_mutex_lock(&turn);   /* once the task is constructed */
	((CTask *) task)->Run();
	pthread_mutex_unlock(&turn);
	return NULL;
}

CTask::CTask(unsigned)
{
	pthread_t thread;
	if (pthread_create(&thread, NULL, task_thread, this) == 0)
		pthread_detach(thread);
}

CMachineInfo *CMachineInfo::Get() { static CMachineInfo info; return &info; }

CSocket::~CSocket() { if (m_fd >= 0) close(m_fd); }

int CSocket::Bind(u16)
{
	struct sockaddr_in a = {};
	int on = 1;
	m_fd = socket(AF_INET, SOCK_STREAM, 0);
	setsockopt(m_fd, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
	a.sin_family = AF_INET;
	a.sin_port = htons((uint16_t) web_port);
	a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
	return bind(m_fd, (struct sockaddr *) &a, sizeof a);
}

int CSocket::Listen(unsigned backlog) { return listen(m_fd, (int) backlog); }

CSocket *CSocket::Accept(CIPAddress *ip, u16 *port)
{
	struct sockaddr_in a = {};
	socklen_t size = sizeof a;
	pthread_mutex_unlock(&turn);
	int fd = accept(m_fd, (struct sockaddr *) &a, &size);
	pthread_mutex_lock(&turn);
	if (fd < 0)
		return NULL;
	ip->m_ip = a.sin_addr.s_addr;
	*port = ntohs(a.sin_port);
	return new CSocket(fd);
}

int CSocket::Receive(void *buffer, unsigned length, int flags)
{
	ssize_t n = recv(m_fd, buffer, length, flags & SIM_DONTWAIT ? MSG_DONTWAIT : 0);
	if (n > 0)
		return (int) n;
	return n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK) ? 0 : -1;
}

int CSocket::Send(const void *buffer, unsigned length, int)
{
	return (int) send(m_fd, buffer, length, 0);
}

/* ---- For host_sim.c ---- */

void webui_sim_start(int port, const char *pin)
{
	static CNetSubSystem network;
	signal(SIGPIPE, SIG_IGN);   /* a browser that goes away */
	web_port = port;
	CTimer::Get()->GetUptime();
	pthread_mutex_lock(&turn);
	started = 1;
	WebUiStart(&network, pin);
}

void webui_sim_yield(void)
{
	if (started)
		let_others_run(500);
}
